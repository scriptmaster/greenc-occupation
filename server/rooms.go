package main

import (
	"encoding/json"
	"sync"
	"time"

	"github.com/gorilla/websocket"
)

const (
	maxRooms      = 128
	outgoingLimit = 24
)

var (
	inviteOffer  = []byte(`{"type":"ready","initiator":true}`)
	inviteAnswer = []byte(`{"type":"ready","initiator":false}`)
	peerLeft     = []byte(`{"type":"peer-left"}`)
	joinedRoom   = []byte(`{"type":"joined"}`)
)

type peer struct {
	socket   *websocket.Conn
	outgoing chan []byte
	done     chan struct{}
	stopOnce sync.Once
	// room is accessed only while holding the rooms lock.
	room string
}

func newPeer(socket *websocket.Conn) *peer {
	return &peer{
		socket:   socket,
		outgoing: make(chan []byte, outgoingLimit),
		done:     make(chan struct{}),
	}
}

func (p *peer) stop() {
	p.stopOnce.Do(func() {
		close(p.done)
		_ = p.socket.Close()
	})
}

func (p *peer) enqueue(message []byte) {
	select {
	case <-p.done:
		return
	default:
	}

	select {
	case p.outgoing <- message:
	default:
		p.stop()
	}
}

func (p *peer) sendError(message string) {
	response, _ := json.Marshal(struct {
		Type    string `json:"type"`
		Message string `json:"message"`
	}{Type: "error", Message: message})
	p.enqueue(response)
}

func (p *peer) writeMessages() {
	defer p.stop()
	ping := time.NewTicker(pingInterval)
	defer ping.Stop()

	for {
		select {
		case <-p.done:
			return
		case message := <-p.outgoing:
			if p.socket.SetWriteDeadline(time.Now().Add(writeTimeout)) != nil ||
				p.socket.WriteMessage(websocket.TextMessage, message) != nil {
				return
			}
		case <-ping.C:
			if p.socket.WriteControl(websocket.PingMessage, nil, time.Now().Add(writeTimeout)) != nil {
				return
			}
		}
	}
}

type rooms struct {
	mu     sync.Mutex
	byCode map[string][]*peer
}

func (r *rooms) join(participant *peer, code string) bool {
	r.mu.Lock()
	defer r.mu.Unlock()

	if participant.room != "" {
		participant.sendError("This connection already joined a room.")
		return false
	}

	peers := r.byCode[code]
	if len(peers) == 0 && len(r.byCode) >= maxRooms {
		participant.sendError("The relay is at capacity.")
		return false
	}

	if len(peers) == 2 {
		participant.sendError("This room already has two people.")
		return false
	}

	participant.room = code
	peers = append(peers, participant)
	r.byCode[code] = peers
	participant.enqueue(joinedRoom)
	if len(peers) == 2 {
		peers[1].enqueue(inviteAnswer)
		peers[0].enqueue(inviteOffer)
	}

	return true
}

func (r *rooms) forward(sender *peer, message []byte) {
	r.mu.Lock()
	defer r.mu.Unlock()

	peers := r.byCode[sender.room]
	if len(peers) != 2 {
		return
	}

	if peers[0] == sender {
		peers[1].enqueue(message)
	} else {
		peers[0].enqueue(message)
	}
}

func (r *rooms) leave(participant *peer) {
	r.mu.Lock()
	defer r.mu.Unlock()

	code := participant.room
	peers := r.byCode[code]
	participant.room = ""
	switch {
	case len(peers) == 1:
		delete(r.byCode, code)
	case len(peers) == 2:
		remaining := peers[0]
		if remaining == participant {
			remaining = peers[1]
		}

		peers[0] = remaining
		peers[1] = nil
		r.byCode[code] = peers[:1]
		remaining.enqueue(peerLeft)
	}
}
