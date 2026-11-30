package main

import (
	"context"
	"database/sql"
	"encoding/json"
	"errors"
	"net/http"
	"slices"
	"sync"
	"time"
	"unicode/utf8"

	"github.com/gorilla/websocket"
)

const (
	maxManagedParticipants = 8
	admissionTimeout       = 4 * time.Second
	roomReconnectWindow    = 3 * time.Minute
	roomExclusionWindow    = 30 * time.Minute
	roomHistoryLimit       = 256
)

type managedCalls struct {
	workspace   *workspace
	connections chan struct{}
	upgrader    websocket.Upgrader
	mu          sync.Mutex
	rooms       map[string]*roomActivity
	byUser      map[string]*managedParticipant
}

type roomActivity struct {
	participants map[string]*managedParticipant
	resumeUntil  map[string]time.Time
	kickedUntil  map[string]time.Time
}

type managedParticipant struct {
	transport *peer
	id        string
	room      string
}

type managedEnvelope struct {
	Type        string          `json:"type"`
	Room        string          `json:"room"`
	Token       string          `json:"token"`
	TargetID    string          `json:"targetId"`
	Description json.RawMessage `json:"description"`
	Candidate   json.RawMessage `json:"candidate"`
}

type signalNotice struct {
	Type   string `json:"type"`
	PeerID string `json:"peerId"`
}

type managedJoinNotice struct {
	Type   string   `json:"type"`
	SelfID string   `json:"selfId"`
	Peers  []string `json:"peers"`
}

type directedSignal struct {
	Type        string          `json:"type"`
	PeerID      string          `json:"peerId"`
	Description json.RawMessage `json:"description,omitempty"`
	Candidate   json.RawMessage `json:"candidate,omitempty"`
}

func newManagedCalls(workspace *workspace) *managedCalls {
	return &managedCalls{
		workspace:   workspace,
		connections: make(chan struct{}, maxConnections),
		upgrader:    websocket.Upgrader{CheckOrigin: originAllowed, HandshakeTimeout: writeTimeout},
		rooms:       make(map[string]*roomActivity),
		byUser:      make(map[string]*managedParticipant),
	}
}

func (calls *managedCalls) ServeHTTP(response http.ResponseWriter, request *http.Request) {
	if request.Method != http.MethodGet || !websocket.IsWebSocketUpgrade(request) || !originAllowed(request) {
		http.Error(response, "WebSocket upgrade from the Occupation Calls origin required", http.StatusForbidden)
		return
	}

	select {
	case calls.connections <- struct{}{}:
		defer func() { <-calls.connections }()
	default:
		http.Error(response, "The relay is at capacity", http.StatusServiceUnavailable)
		return
	}

	socket, err := calls.upgrader.Upgrade(response, request, nil)
	if err != nil {
		return
	}

	participant := &managedParticipant{transport: newPeer(socket)}
	writerDone := make(chan struct{})
	go func() {
		defer close(writerDone)
		participant.transport.writeMessages()
	}()
	defer func() {
		calls.disconnect(participant)
		participant.transport.stop()
		<-writerDone
	}()

	calls.readMessages(request.Context(), participant)
}

func (calls *managedCalls) readMessages(ctx context.Context, participant *managedParticipant) {
	socket := participant.transport.socket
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

	// Each sender has a per-second message budget across all of its peer links.
	batchStart := time.Now()
	messages := 0
	for {
		kind, data, err := socket.ReadMessage()
		if err != nil || kind != websocket.TextMessage || !utf8.Valid(data) {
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

		var message *managedEnvelope
		if !withinJSONDepth(data) || json.Unmarshal(data, &message) != nil || message == nil {
			participant.transport.sendError("Invalid signaling message.")
			continue
		}
		if !joined {
			if message.Type != "join" || !roomCodeValid(message.Room) {
				participant.transport.sendError("Choose a workspace room to join.")
				continue
			}
			joined = calls.join(ctx, participant, message.Room, message.Token)
			if joined && socket.SetReadDeadline(time.Now().Add(readTimeout)) != nil {
				return
			}
			continue
		}

		switch {
		case message.Type == "description" && jsonObject(message.Description):
			calls.forward(participant, message.TargetID, directedSignal{
				Type: "description", PeerID: participant.id, Description: message.Description,
			})
		case message.Type == "candidate" && jsonObject(message.Candidate):
			calls.forward(participant, message.TargetID, directedSignal{
				Type: "candidate", PeerID: participant.id, Candidate: message.Candidate,
			})
		default:
			participant.transport.sendError("Unsupported signaling message.")
		}
	}
}

func (calls *managedCalls) join(parent context.Context, participant *managedParticipant, roomID, token string) bool {
	ctx, cancel := context.WithTimeout(parent, admissionTimeout)
	defer cancel()
	user, err := calls.workspace.authenticate(ctx, token)
	switch {
	case errors.Is(err, sql.ErrNoRows):
		participant.transport.sendError("Sign in to join a workspace room.")
		return false
	case err != nil:
		participant.transport.sendError("The workspace could not verify this installation.")
		return false
	case !user.Approved:
		participant.transport.sendError("This device is waiting for administrator approval.")
		return false
	case user.Email == "":
		participant.transport.sendError("Set your email address in Settings before joining a room.")
		return false
	}

	// Lock and invite mutations use the same lock as admission. An authorized
	// join is visible in the room before the next mutation can take effect.
	calls.mu.Lock()
	defer calls.mu.Unlock()
	room, err := calls.workspace.roomPermissions(ctx, roomID, user)
	switch {
	case errors.Is(err, sql.ErrNoRows):
		participant.transport.sendError("That workspace room no longer exists.")
		return false
	case err != nil:
		participant.transport.sendError("The workspace could not open that room.")
		return false
	}

	return calls.admit(participant, user, room, time.Now())
}

// admit requires calls.mu. An already joined device can switch only after
// passing access and capacity checks so a denied join never removes it first.
func (calls *managedCalls) admit(participant *managedParticipant, user profile, room roomPermission, now time.Time) bool {
	calls.pruneActivity(now)
	roomID := room.ID
	activity := calls.rooms[roomID]
	prior := calls.byUser[user.ID]
	current := prior != nil && prior.room == roomID
	mayReturn := activity != nil && activity.resumeUntil[user.ID].After(now)
	blocked := activity != nil && activity.kickedUntil[user.ID].After(now)
	if !room.permitsJoin(user, current, mayReturn, blocked) {
		if blocked {
			participant.transport.sendError("A room manager removed you. Ask for a new invitation.")
		} else {
			participant.transport.sendError("This room is locked. Ask a room manager for an invitation.")
		}
		return false
	}
	if activity != nil && len(activity.participants) >= maxManagedParticipants && !current {
		participant.transport.sendError("This room has reached its eight-participant limit.")
		return false
	}

	if activity == nil {
		activity = &roomActivity{
			participants: make(map[string]*managedParticipant),
			resumeUntil:  make(map[string]time.Time),
			kickedUntil:  make(map[string]time.Time),
		}
		calls.rooms[roomID] = activity
	}
	if prior != nil {
		calls.remove(prior, now, true)
		prior.terminate("This installation joined a room from another connection.")
	}

	peers := make([]string, 0, len(activity.participants))
	for id := range activity.participants {
		peers = append(peers, id)
	}
	slices.Sort(peers)
	participant.id = user.ID
	participant.room = roomID
	activity.participants[user.ID] = participant
	delete(activity.resumeUntil, user.ID)
	calls.byUser[user.ID] = participant

	participant.send(managedJoinNotice{Type: "joined", SelfID: user.ID, Peers: peers})
	notice := signalNotice{Type: "peer-joined", PeerID: user.ID}
	for _, id := range peers {
		activity.participants[id].send(notice)
	}
	return true
}

func (calls *managedCalls) forward(sender *managedParticipant, targetID string, message directedSignal) {
	if !roomCodeValid(targetID) || targetID == sender.id {
		return
	}
	calls.mu.Lock()
	defer calls.mu.Unlock()
	if calls.byUser[sender.id] != sender {
		return
	}
	if target := calls.byUser[targetID]; target != nil && target.room == sender.room {
		target.send(message)
	}
}

func (calls *managedCalls) disconnect(participant *managedParticipant) {
	calls.mu.Lock()
	defer calls.mu.Unlock()
	now := time.Now()
	calls.remove(participant, now, true)
	calls.pruneActivity(now)
}

// remove requires calls.mu. A delayed close from a replaced connection cannot
// remove the newer connection.
func (calls *managedCalls) remove(participant *managedParticipant, now time.Time, allowResume bool) {
	if participant.id == "" || calls.byUser[participant.id] != participant {
		return
	}
	activity := calls.rooms[participant.room]
	delete(calls.byUser, participant.id)
	delete(activity.participants, participant.id)
	if allowResume {
		rememberUntil(activity.resumeUntil, participant.id, now.Add(roomReconnectWindow))
	} else {
		delete(activity.resumeUntil, participant.id)
		rememberUntil(activity.kickedUntil, participant.id, now.Add(roomExclusionWindow))
	}

	notice := signalNotice{Type: "peer-left", PeerID: participant.id}
	for _, remaining := range activity.participants {
		remaining.send(notice)
	}
}

func (calls *managedCalls) pruneActivity(now time.Time) {
	for id, room := range calls.rooms {
		for member, deadline := range room.resumeUntil {
			if !deadline.After(now) {
				delete(room.resumeUntil, member)
			}
		}
		for member, deadline := range room.kickedUntil {
			if !deadline.After(now) {
				delete(room.kickedUntil, member)
			}
		}
		if len(room.participants) == 0 && len(room.resumeUntil) == 0 && len(room.kickedUntil) == 0 {
			delete(calls.rooms, id)
		}
	}
}

func rememberUntil(history map[string]time.Time, id string, deadline time.Time) {
	if _, exists := history[id]; !exists && len(history) == roomHistoryLimit {
		var oldestID string
		var oldest time.Time
		for member, expiry := range history {
			if oldestID == "" || expiry.Before(oldest) {
				oldestID, oldest = member, expiry
			}
		}
		delete(history, oldestID)
	}
	history[id] = deadline
}

func (p *managedParticipant) send(message any) {
	wire, err := json.Marshal(message)
	if err == nil {
		p.transport.enqueue(wire)
	}
}

func (p *managedParticipant) terminate(message string) {
	p.transport.sendError(message)
	// Clients leave on the error frame. A client that ignores the notice must
	// still disconnect, without blocking lock state or another room's traffic.
	time.AfterFunc(time.Second, p.transport.stop)
}
