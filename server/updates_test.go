package main

import (
	"bufio"
	"context"
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
	"time"
)

func TestReleaseVersion(t *testing.T) {
	for _, value := range []string{"0.0.0", "1.2.3", "10.20.300", "2147483647.0.0"} {
		if !validReleaseVersion(value) {
			t.Errorf("rejected %q", value)
		}
	}
	for _, value := range []string{"", "1", "v1.2.3", "1.02.3", "1.2.3.4", "1.2.3-rc", " 1.2.3", "1.-2.3", "2147483648.0.0"} {
		if validReleaseVersion(value) {
			t.Errorf("accepted %q", value)
		}
	}
}

func TestForceUpdatePermissionsAndValidation(t *testing.T) {
	for _, test := range []struct {
		admin   bool
		payload string
		status  int
	}{
		{false, `{"version":"1.2.3"}`, http.StatusForbidden},
		{true, `{"version":"bogus"}`, http.StatusBadRequest},
		{true, `{"version":"1.2.3","force":true}`, http.StatusBadRequest},
	} {
		request := httptest.NewRequest(http.MethodPost, "/occupation/api/updates/force", strings.NewReader(test.payload))
		response := httptest.NewRecorder()
		(&workspace{}).forceUpdate(response, request, profile{IsAdmin: test.admin})
		if response.Code != test.status {
			t.Errorf("force update (%v, %q) returned %d, want %d", test.admin, test.payload, response.Code, test.status)
		}
	}
}

func TestUpdatePolicyPersistenceInPostgreSQL(t *testing.T) {
	service := &workspace{db: taskTestDatabase(t)}
	forced := httptest.NewRecorder()
	service.forceUpdate(forced, httptest.NewRequest(http.MethodPost, "/occupation/api/updates/force",
		strings.NewReader(`{"version":"1.3.0"}`)), profile{IsAdmin: true})
	if forced.Code != http.StatusOK {
		t.Fatalf("forced update returned %d: %s", forced.Code, forced.Body)
	}

	response := httptest.NewRecorder()
	service.getUpdatePolicy(response, httptest.NewRequest(http.MethodGet, "/occupation/api/updates", nil), profile{})
	if response.Code != http.StatusOK {
		t.Fatalf("read policy returned %d: %s", response.Code, response.Body)
	}
	var policy updatePolicy
	if err := json.Unmarshal(response.Body.Bytes(), &policy); err != nil || policy.MinimumVersion != "1.3.0" {
		t.Fatalf("persisted policy = %+v, err = %v", policy, err)
	}
}

func TestUpdatePolicyPushInPostgreSQL(t *testing.T) {
	service := &workspace{
		db: taskTestDatabase(t), updateSignal: make(chan struct{}),
		updateClients: make(chan struct{}, 1),
	}
	server := httptest.NewServer(http.HandlerFunc(func(response http.ResponseWriter, request *http.Request) {
		service.watchUpdates(response, request, profile{})
	}))
	defer server.Close()

	ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()
	request, err := http.NewRequestWithContext(ctx, http.MethodGet, server.URL, nil)
	if err != nil {
		t.Fatal(err)
	}
	response, err := server.Client().Do(request)
	if err != nil {
		t.Fatal(err)
	}
	defer response.Body.Close()
	if response.StatusCode != http.StatusOK || response.Header.Get("X-Accel-Buffering") != "no" {
		t.Fatalf("unexpected stream response: %s", response.Status)
	}
	stream := bufio.NewReader(response.Body)
	expectUpdateEvent(t, stream, "")

	rejected := httptest.NewRecorder()
	service.watchUpdates(rejected, request, profile{})
	if rejected.Code != http.StatusServiceUnavailable {
		t.Fatalf("expected capacity rejection, got %d", rejected.Code)
	}

	forced := httptest.NewRecorder()
	service.forceUpdate(forced, httptest.NewRequest(http.MethodPost, "/occupation/api/updates/force",
		strings.NewReader(`{"version":"1.3.1"}`)), profile{IsAdmin: true})
	if forced.Code != http.StatusOK {
		t.Fatalf("forced update returned %d: %s", forced.Code, forced.Body)
	}
	expectUpdateEvent(t, stream, "1.3.1")
}

func expectUpdateEvent(t *testing.T, stream *bufio.Reader, version string) {
	t.Helper()
	event, err := stream.ReadString('\n')
	if err != nil || event != "event: update\n" {
		t.Fatalf("unexpected event: %q, %v", event, err)
	}
	data, err := stream.ReadString('\n')
	if want := `data: {"minimumVersion":"` + version + "\"}\n"; err != nil || data != want {
		t.Fatalf("event data = %q, want %q, err = %v", data, want, err)
	}
	if blank, err := stream.ReadString('\n'); err != nil || blank != "\n" {
		t.Fatalf("event terminator = %q, %v", blank, err)
	}
}
