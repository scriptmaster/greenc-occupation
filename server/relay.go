package main

import (
	"encoding/json"
	"net/http"
	"time"
	"unicode/utf8"

	"github.com/gorilla/websocket"
)

const (
	signalPath       = "/occupation/signal"
	allowedOrigin    = "https://occupation-calls.test"
	maxConnections   = 256
	maxMessageSize   = 64 * 1024
	maxMessages      = 96
	maxJSONDepth     = 12
	handshakeTimeout = 12 * time.Second
	pingInterval     = 20 * time.Second
	readTimeout      = 45 * time.Second
	writeTimeout     = 5 * time.Second
)

type relay struct {
	rooms       rooms
	connections chan struct{}
	upgrader    websocket.Upgrader
}

func newRelay() *relay {
	return &relay{
		rooms:       rooms{byCode: make(map[string][]*peer)},
		connections: make(chan struct{}, maxConnections),
		upgrader:    websocket.Upgrader{CheckOrigin: originAllowed, HandshakeTimeout: writeTimeout},
	}
}

func originAllowed(request *http.Request) bool {
	origins := request.Header.Values("Origin")
	return len(origins) == 1 && origins[0] == allowedOrigin
}

func (r *relay) ServeHTTP(response http.ResponseWriter, request *http.Request) {
	if request.Method != http.MethodGet || !websocket.IsWebSocketUpgrade(request) || !originAllowed(request) {
		http.Error(response, "WebSocket upgrade from the Occupation Calls origin required", http.StatusForbidden)
		return
	}

	select {
	case r.connections <- struct{}{}:
		defer func() { <-r.connections }()
	default:
		http.Error(response, "The relay is at capacity", http.StatusServiceUnavailable)
		return
	}

	socket, err := r.upgrader.Upgrade(response, request, nil)
	if err != nil {
		return
	}

	participant := newPeer(socket)
	writerDone := make(chan struct{})
	go func() {
		defer close(writerDone)
		participant.writeMessages()
	}()
	defer func() {
		r.rooms.leave(participant)
		participant.stop()
		<-writerDone
	}()

	r.readMessages(participant)
}

func (r *relay) readMessages(participant *peer) {
	socket := participant.socket
	socket.SetReadLimit(maxMessageSize)
	if socket.SetReadDeadline(time.Now().Add(handshakeTimeout)) != nil {
		return
	}

	joined := false
	socket.SetPongHandler(func(string) error {
		if joined {
			return socket.SetReadDeadline(time.Now().Add(readTimeout))
		}

		return nil
	})
	batchStart := time.Now()
	messages := 0

	for {
		messageType, data, err := socket.ReadMessage()
		if err != nil || messageType != websocket.TextMessage || !utf8.Valid(data) {
			return
		}

		if time.Since(batchStart) >= time.Second {
			batchStart = time.Now()
			messages = 0
		}

		messages++
		if messages > maxMessages {
			return
		}

		if r.route(participant, data) {
			joined = true
			if socket.SetReadDeadline(time.Now().Add(readTimeout)) != nil {
				return
			}
		}
	}
}

type envelope struct {
	Type        string          `json:"type"`
	Room        string          `json:"room"`
	Description json.RawMessage `json:"description"`
	Candidate   json.RawMessage `json:"candidate"`
}

// route reports whether this message just joined a room.
func (r *relay) route(participant *peer, data []byte) bool {
	var message *envelope
	if !withinJSONDepth(data) || json.Unmarshal(data, &message) != nil {
		participant.sendError("Invalid signaling JSON.")
		return false
	}

	if message == nil || message.Type == "" {
		participant.sendError("Invalid signaling message.")
		return false
	}

	switch {
	case message.Type == "join" && roomCodeValid(message.Room):
		return r.rooms.join(participant, message.Room)
	case message.Type == "description" && jsonObject(message.Description),
		message.Type == "candidate" && jsonObject(message.Candidate):
		r.rooms.forward(participant, data)
	default:
		participant.sendError("Unsupported signaling message.")
	}

	return false
}

func jsonObject(value json.RawMessage) bool {
	return len(value) > 0 && value[0] == '{'
}

func roomCodeValid(value string) bool {
	if len(value) != 32 {
		return false
	}

	for _, digit := range value {
		if (digit < '0' || digit > '9') && (digit < 'a' || digit > 'f') {
			return false
		}
	}

	return true
}

// The JSON decoder validates syntax. This pass limits nesting before decoding.
func withinJSONDepth(data []byte) bool {
	depth := 0
	quoted := false
	escaped := false
	for _, char := range data {
		if quoted {
			if escaped {
				escaped = false
			} else if char == '\\' {
				escaped = true
			} else if char == '"' {
				quoted = false
			}

			continue
		}

		switch char {
		case '"':
			quoted = true
		case '{', '[':
			depth++
			if depth > maxJSONDepth {
				return false
			}
		case '}', ']':
			depth--
		}
	}

	return true
}
