package main

import (
	"context"
	"encoding/json"
	"io"
	"net/http"
	"strconv"
	"strings"
	"time"
)

type updatePolicy struct {
	MinimumVersion string `json:"minimumVersion"`
}

func validReleaseVersion(version string) bool {
	if len(version) < 5 || len(version) > 32 {
		return false
	}

	parts := strings.Split(version, ".")
	if len(parts) != 3 {
		return false
	}

	for _, part := range parts {
		if len(part) == 0 || len(part) > 1 && part[0] == '0' {
			return false
		}
		if strings.ContainsFunc(part, func(digit rune) bool { return digit < '0' || digit > '9' }) {
			return false
		}
		if _, err := strconv.ParseUint(part, 10, 31); err != nil {
			return false
		}
	}

	return true
}

func (w *workspace) readUpdatePolicy(ctx context.Context) (updatePolicy, error) {
	var policy updatePolicy
	err := w.db.QueryRowContext(ctx,
		"SELECT minimum_version FROM occupation_update_policy WHERE singleton").Scan(&policy.MinimumVersion)

	return policy, err
}

func (w *workspace) getUpdatePolicy(response http.ResponseWriter, request *http.Request, _ profile) {
	policy, err := w.readUpdatePolicy(request.Context())
	if err != nil {
		databaseProblem(response, err)
		return
	}

	jsonResponse(response, http.StatusOK, policy)
}

func (w *workspace) updateChannel() <-chan struct{} {
	w.updateMu.Lock()
	defer w.updateMu.Unlock()

	return w.updateSignal
}

func (w *workspace) watchUpdates(response http.ResponseWriter, request *http.Request, _ profile) {
	select {
	case w.updateClients <- struct{}{}:
		defer func() { <-w.updateClients }()
	default:
		problem(response, http.StatusServiceUnavailable, "The update stream is at capacity.")
		return
	}

	ctx := request.Context()
	updates := w.updateChannel()
	policy, err := w.readUpdatePolicy(ctx)
	if err != nil {
		databaseProblem(response, err)
		return
	}

	response.Header().Set("Content-Type", "text/event-stream")
	response.Header().Set("Cache-Control", "no-store")
	response.Header().Set("X-Accel-Buffering", "no")
	response.Header().Set("X-Content-Type-Options", "nosniff")
	if !writeUpdateEvent(response, policy) {
		return
	}

	heartbeat := time.NewTicker(15 * time.Second)
	defer heartbeat.Stop()
	for {
		select {
		case <-ctx.Done():
			return
		case <-heartbeat.C:
			if !flushUpdateStream(response, ": keepalive\n\n") {
				return
			}
		case <-updates:
			updates = w.updateChannel()
			next, err := w.readUpdatePolicy(ctx)
			if err != nil {
				return
			}
			if next != policy && !writeUpdateEvent(response, next) {
				return
			}
			policy = next
		}
	}
}

func writeUpdateEvent(response http.ResponseWriter, policy updatePolicy) bool {
	payload, err := json.Marshal(policy)
	return err == nil && flushUpdateStream(response, "event: update\ndata: "+string(payload)+"\n\n")
}

func flushUpdateStream(response http.ResponseWriter, data string) bool {
	controller := http.NewResponseController(response)
	_ = controller.SetWriteDeadline(time.Now().Add(5 * time.Second))
	defer controller.SetWriteDeadline(time.Time{})
	_, err := io.WriteString(response, data)

	return err == nil && controller.Flush() == nil
}

func (w *workspace) forceUpdate(response http.ResponseWriter, request *http.Request, user profile) {
	if !user.IsAdmin {
		problem(response, http.StatusForbidden, "This action requires an administrator.")
		return
	}
	var input struct {
		Version string `json:"version"`
	}
	if !readJSON(response, request, &input) {
		return
	}
	if !validReleaseVersion(input.Version) {
		problem(response, http.StatusBadRequest, "Enter a release version in major.minor.patch format.")
		return
	}

	var policy updatePolicy
	err := w.db.QueryRowContext(request.Context(),
		"UPDATE occupation_update_policy SET minimum_version=$1, updated_at=now() WHERE singleton RETURNING minimum_version",
		input.Version).Scan(&policy.MinimumVersion)
	if err != nil {
		databaseProblem(response, err)
		return
	}

	w.updateMu.Lock()
	if w.updateSignal != nil {
		close(w.updateSignal)
	}
	w.updateSignal = make(chan struct{})
	w.updateMu.Unlock()
	jsonResponse(response, http.StatusOK, policy)
}
