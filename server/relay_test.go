package main

import (
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
	"time"

	"github.com/gorilla/websocket"
)

const (
	testRoom     = "b1e6f8360ee7456c85a18d6c87ea4441"
	secondRoom   = "1eaa1f7d5d9dff9d2e32289d1a070c7d"
	testOffer    = `{"type":"description","description":{"type":"offer","sdp":"fixture"}}`
	testICE      = `{"type":"candidate","candidate":{"candidate":"fixture"}}`
	testDeadline = 4 * time.Second
)

func TestUpgradeRequiresExactOrigin(t *testing.T) {
	address := startTestRelay(t, newRelay())
	for _, origins := range [][]string{
		nil,
		{"https://example.test"},
		{allowedOrigin + "/"},
		{allowedOrigin, "https://example.test"},
	} {
		_, response, err := dial(t, address, origins...)
		if err == nil || response == nil || response.StatusCode != http.StatusForbidden {
			t.Fatalf("allowed origin headers %q (response %v, error %v)", origins, response, err)
		}
	}
	openPeer(t, address)
}

func TestCapacityRejection(t *testing.T) {
	handler := newRelay()
	for index := 0; index < cap(handler.connections); index++ {
		handler.connections <- struct{}{}
	}
	address := startTestRelay(t, handler)
	_, response, err := dial(t, address, allowedOrigin)
	if err == nil || response == nil || response.StatusCode != http.StatusServiceUnavailable {
		t.Fatalf("overflow returned response %v, error %v", response, err)
	}
}

func TestJoinExchangeAndPeerReplacement(t *testing.T) {
	address := startTestRelay(t, newRelay())
	first := openPeer(t, address)
	second := openPeer(t, address)
	extra := openPeer(t, address)

	write(t, first, `{"type":"join","room":"guessable"}`)
	read(t, first, "error")
	write(t, first, join(testRoom))
	read(t, first, "joined")
	write(t, first, join(secondRoom))
	read(t, first, "error")
	write(t, second, join(testRoom))
	read(t, second, "joined")
	requireReady(t, first, true)
	requireReady(t, second, false)

	write(t, extra, join(testRoom))
	read(t, extra, "error")
	write(t, first, testOffer)
	if got := read(t, second, "description"); got != testOffer {
		t.Fatalf("offer changed: %s", got)
	}
	write(t, second, testICE)
	if got := read(t, first, "candidate"); got != testICE {
		t.Fatalf("ICE candidate changed: %s", got)
	}

	if err := second.Close(); err != nil {
		t.Fatal(err)
	}
	read(t, first, "peer-left")
	write(t, extra, join(testRoom))
	read(t, extra, "joined")
	requireReady(t, first, true)
	requireReady(t, extra, false)
}

func TestRoomIsolation(t *testing.T) {
	address := startTestRelay(t, newRelay())
	first := openPeer(t, address)
	second := openPeer(t, address)
	unrelated := openPeer(t, address)

	write(t, first, join(testRoom))
	read(t, first, "joined")
	write(t, second, join(testRoom))
	read(t, second, "joined")
	requireReady(t, first, true)
	requireReady(t, second, false)
	write(t, unrelated, join(secondRoom))
	read(t, unrelated, "joined")

	write(t, first, testOffer)
	read(t, second, "description")
	write(t, unrelated, `{"type":"ready"}`)
	read(t, unrelated, "error")
}

func TestMessageBoundsAndShape(t *testing.T) {
	address := startTestRelay(t, newRelay())
	first := openPeer(t, address)

	for _, malformed := range []string{
		`not JSON`,
		`null`,
		`{"type":true}`,
		`{"type":"description","description":[]}`,
		`{"type":"candidate","candidate":null}`,
		strings.Repeat("[", maxJSONDepth+1) + strings.Repeat("]", maxJSONDepth+1),
	} {
		write(t, first, malformed)
		read(t, first, "error")
	}

	write(t, first, join(testRoom))
	read(t, first, "joined")
	write(t, first, strings.Repeat("x", maxMessageSize+1))
	_, _, err := first.ReadMessage()
	if !websocket.IsCloseError(err, websocket.CloseMessageTooBig) {
		t.Fatalf("oversized message: expected size-limit close, got %v", err)
	}
}

func TestRoomCodesAndDepth(t *testing.T) {
	for _, invalid := range []string{
		"",
		testRoom[:31],
		testRoom + "0",
		strings.ToUpper(testRoom),
		"g" + testRoom[1:],
	} {
		if roomCodeValid(invalid) {
			t.Fatalf("allowed invalid code %q", invalid)
		}
	}
	if !roomCodeValid(testRoom) {
		t.Fatalf("rejected valid code %q", testRoom)
	}

	quoted := []byte(`{"data":"\" {[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[[\" \\"}`)
	if !json.Valid(quoted) || !withinJSONDepth(quoted) {
		t.Fatal("brackets and escaped quotes inside strings must not change nesting")
	}
	limit := []byte(strings.Repeat("[", maxJSONDepth) + strings.Repeat("]", maxJSONDepth))
	if !withinJSONDepth(limit) {
		t.Fatal("rejected the maximum permitted nesting")
	}
}

func startTestRelay(t *testing.T, handler *relay) string {
	t.Helper()
	mux := http.NewServeMux()
	mux.Handle(signalPath, handler)
	server := httptest.NewServer(mux)
	t.Cleanup(server.Close)
	return "ws" + strings.TrimPrefix(server.URL, "http") + signalPath
}

func dial(t *testing.T, address string, origins ...string) (*websocket.Conn, *http.Response, error) {
	t.Helper()
	headers := make(http.Header)
	for _, origin := range origins {
		headers.Add("Origin", origin)
	}

	dialer := websocket.Dialer{HandshakeTimeout: testDeadline}
	socket, response, err := dialer.Dial(address, headers)
	if socket != nil {
		t.Cleanup(func() { _ = socket.Close() })
	} else if response != nil {
		defer response.Body.Close()
	}
	return socket, response, err
}

func openPeer(t *testing.T, address string) *websocket.Conn {
	t.Helper()
	socket, _, err := dial(t, address, allowedOrigin)
	if err != nil {
		t.Fatal(err)
	}
	if err := socket.SetReadDeadline(time.Now().Add(testDeadline)); err != nil {
		t.Fatal(err)
	}
	return socket
}

func join(code string) string {
	return `{"type":"join","room":"` + code + `"}`
}

func write(t *testing.T, peer *websocket.Conn, payload string) {
	t.Helper()
	if err := peer.SetWriteDeadline(time.Now().Add(testDeadline)); err != nil {
		t.Fatal(err)
	}
	if err := peer.WriteMessage(websocket.TextMessage, []byte(payload)); err != nil {
		t.Fatal(err)
	}
}

func read(t *testing.T, peer *websocket.Conn, expectedType string) string {
	t.Helper()
	kind, payload, err := peer.ReadMessage()
	if err != nil {
		t.Fatal(err)
	}
	var message envelope
	if kind != websocket.TextMessage || json.Unmarshal(payload, &message) != nil || message.Type != expectedType {
		t.Fatalf("expected %q, received %s", expectedType, payload)
	}
	return string(payload)
}

func requireReady(t *testing.T, peer *websocket.Conn, initiator bool) {
	t.Helper()
	var ready struct {
		Initiator *bool `json:"initiator"`
	}
	raw := read(t, peer, "ready")
	if json.Unmarshal([]byte(raw), &ready) != nil || ready.Initiator == nil || *ready.Initiator != initiator {
		t.Fatalf("expected initiator %v, received %s", initiator, raw)
	}
}
