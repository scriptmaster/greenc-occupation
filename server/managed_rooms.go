package main

import (
	"context"
	"database/sql"
	"encoding/json"
	"errors"
	"net/http"
	"slices"
	"time"
)

const invitationLifetimeMinutes = 30

type roomPermission struct {
	ID       string
	Name     string
	OwnerID  string
	Locked   bool
	managers []string
	invited  bool
}

type directoryRoom struct {
	ID                string    `json:"id"`
	Name              string    `json:"name"`
	Locked            bool      `json:"locked"`
	OwnerID           string    `json:"ownerId"`
	CanManage         bool      `json:"canManage"`
	CanAssignManagers bool      `json:"canAssignManagers"`
	CanJoin           bool      `json:"canJoin"`
	Full              bool      `json:"full"`
	Removed           bool      `json:"removed"`
	Managers          []string  `json:"managers"`
	Participants      []profile `json:"participants"`
}

type callDirectory struct {
	Rooms       []directoryRoom `json:"rooms"`
	Lobby       []profile       `json:"lobby"`
	Invitations []directoryRoom `json:"invitations"`
}

type roomPresence struct {
	joined  bool
	resume  bool
	blocked bool
	count   int
}

const roomPermissionSelect = `
	SELECT r.id, r.name, r.owner_id, r.locked,
	       COALESCE((SELECT json_agg(m.device_id ORDER BY m.device_id)
	                 FROM occupation_room_managers m WHERE m.room_id = r.id), '[]'::json),
	       EXISTS (SELECT 1 FROM occupation_invitations i
	               WHERE i.room_id = r.id AND i.device_id = $1 AND i.expires_at > now())
	FROM occupation_rooms r`

func scanRoomPermission(row rowScanner) (roomPermission, error) {
	var room roomPermission
	var managers []byte
	if err := row.Scan(&room.ID, &room.Name, &room.OwnerID, &room.Locked, &managers, &room.invited); err != nil {
		return roomPermission{}, err
	}
	err := json.Unmarshal(managers, &room.managers)
	return room, err
}

func (w *workspace) roomPermissions(ctx context.Context, id string, user profile) (roomPermission, error) {
	return scanRoomPermission(w.db.QueryRowContext(ctx, roomPermissionSelect+" WHERE r.id=$2", user.ID, id))
}

func (r roomPermission) canManage(user profile) bool {
	return r.canAssignManagers(user) || slices.Contains(r.managers, user.ID)
}

func (r roomPermission) canAssignManagers(user profile) bool {
	return user.IsAdmin || r.OwnerID == user.ID
}

func (r roomPermission) permitsJoin(user profile, joined, resume, blocked bool) bool {
	return user.Email != "" && !blocked &&
		(!r.Locked || r.canManage(user) || r.invited || joined || resume)
}

func (r roomPermission) view(user profile, presence roomPresence) directoryRoom {
	full := presence.count >= maxManagedParticipants && !presence.joined
	return directoryRoom{
		ID: r.ID, Name: r.Name, Locked: r.Locked, OwnerID: r.OwnerID,
		CanManage: r.canManage(user), CanAssignManagers: r.canAssignManagers(user),
		CanJoin: !full && r.permitsJoin(user, presence.joined, presence.resume, presence.blocked),
		Full:    full, Removed: presence.blocked, Managers: append([]string{}, r.managers...), Participants: []profile{},
	}
}

func (w *workspace) directory(response http.ResponseWriter, request *http.Request, user profile) {
	ctx, cancel := context.WithTimeout(request.Context(), admissionTimeout)
	defer cancel()
	permissions, err := w.listRoomPermissions(ctx, user.ID)
	if err != nil {
		databaseProblem(response, err)
		return
	}

	joined, presence := w.calls.directorySnapshot(user.ID)
	roster, err := w.directoryProfiles(ctx, joined)
	if err != nil {
		databaseProblem(response, err)
		return
	}
	byRoom := make(map[string][]profile)
	directory := callDirectory{
		Rooms: make([]directoryRoom, 0, len(permissions)), Lobby: []profile{}, Invitations: []directoryRoom{},
	}
	for _, member := range roster {
		if room, inCall := joined[member.ID]; inCall {
			byRoom[room] = append(byRoom[room], member)
		} else {
			directory.Lobby = append(directory.Lobby, member)
		}
	}
	for _, room := range permissions {
		state := presence[room.ID]
		entry := room.view(user, state)
		if participants := byRoom[room.ID]; participants != nil {
			entry.Participants = participants
		}
		directory.Rooms = append(directory.Rooms, entry)
		if room.invited && !state.joined {
			directory.Invitations = append(directory.Invitations, entry)
		}
	}
	jsonResponse(response, http.StatusOK, directory)
}

func (w *workspace) listRoomPermissions(ctx context.Context, userID string) ([]roomPermission, error) {
	rows, err := w.db.QueryContext(ctx, roomPermissionSelect+" ORDER BY r.name, r.id", userID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	rooms := make([]roomPermission, 0)
	for rows.Next() {
		room, err := scanRoomPermission(rows)
		if err != nil {
			return nil, err
		}
		rooms = append(rooms, room)
	}
	return rooms, rows.Err()
}

func (calls *managedCalls) directorySnapshot(userID string) (map[string]string, map[string]roomPresence) {
	calls.mu.Lock()
	defer calls.mu.Unlock()
	now := time.Now()
	calls.pruneActivity(now)
	joined := make(map[string]string, len(calls.byUser))
	for id, participant := range calls.byUser {
		joined[id] = participant.room
	}
	presence := make(map[string]roomPresence, len(calls.rooms))
	for id, room := range calls.rooms {
		presence[id] = roomPresence{
			joined: room.participants[userID] != nil, count: len(room.participants),
			resume: room.resumeUntil[userID].After(now), blocked: room.kickedUntil[userID].After(now),
		}
	}
	return joined, presence
}

func (w *workspace) directoryProfiles(ctx context.Context, joined map[string]string) ([]profile, error) {
	participants := make([]string, 0, len(joined))
	for id := range joined {
		participants = append(participants, id)
	}
	rows, err := w.db.QueryContext(ctx, "SELECT "+profileColumns+`, NULL::jsonb
		FROM occupation_devices
		WHERE approved AND (id = ANY($1::text[]) OR (email <> '' AND last_seen >= now() - interval '45 seconds'))
		ORDER BY (id = ANY($1::text[])) DESC, lower(display_name), username, id
		LIMIT 1000`, participants)
	if err != nil {
		return nil, err
	}
	return collectProfiles(rows)
}

func (w *workspace) createRoom(response http.ResponseWriter, request *http.Request, user profile) {
	if !user.IsAdmin {
		problem(response, http.StatusForbidden, "Only a workspace administrator may create a room.")
		return
	}
	var input struct {
		// Older clients sent a name. The server now generates each name.
		Name string `json:"name"`
	}
	if !readJSON(response, request, &input) {
		return
	}

	ctx, cancel := context.WithTimeout(request.Context(), admissionTimeout)
	defer cancel()
	w.calls.mu.Lock()
	defer w.calls.mu.Unlock()
	var count int
	if err := w.db.QueryRowContext(ctx, "SELECT count(*) FROM occupation_rooms").Scan(&count); err != nil {
		databaseProblem(response, err)
		return
	}
	if count >= maxRooms {
		problem(response, http.StatusConflict, "This workspace has reached its room limit.")
		return
	}
	room, err := w.insertRoom(ctx, user.ID)
	if err != nil {
		databaseProblem(response, err)
		return
	}
	jsonResponse(response, http.StatusCreated, room.view(user, roomPresence{}))
}

func (w *workspace) insertRoom(ctx context.Context, owner string) (roomPermission, error) {
	id, err := createID()
	if err != nil {
		return roomPermission{}, err
	}
	for attempt := 0; attempt < 10; attempt++ {
		name, err := randomName()
		if err != nil {
			return roomPermission{}, err
		}
		room := roomPermission{ID: id, Name: name, OwnerID: owner}
		err = w.db.QueryRowContext(ctx, `
			INSERT INTO occupation_rooms (id, name, owner_id) VALUES ($1, $2, $3)
			ON CONFLICT (name) DO NOTHING RETURNING locked`, id, name, owner).Scan(&room.Locked)
		if !errors.Is(err, sql.ErrNoRows) {
			return room, err
		}
	}
	return roomPermission{}, errors.New("could not allocate a room name")
}

func (w *workspace) editRoom(response http.ResponseWriter, request *http.Request, user profile) {
	var input struct {
		Locked *bool `json:"locked"`
	}
	if !readJSON(response, request, &input) {
		return
	}
	if input.Locked == nil {
		problem(response, http.StatusBadRequest, "Choose whether to lock the room.")
		return
	}

	ctx, cancel := context.WithTimeout(request.Context(), admissionTimeout)
	defer cancel()
	w.calls.mu.Lock()
	defer w.calls.mu.Unlock()
	room, ok := w.roomForModeration(ctx, response, request, user)
	if !ok {
		return
	}
	if _, err := w.db.ExecContext(ctx, "UPDATE occupation_rooms SET locked=$1 WHERE id=$2", *input.Locked, room.ID); err != nil {
		databaseProblem(response, err)
		return
	}
	room.Locked = *input.Locked
	state := roomPresence{}
	if activity := w.calls.rooms[room.ID]; activity != nil {
		now := time.Now()
		state = roomPresence{
			joined: activity.participants[user.ID] != nil, count: len(activity.participants),
			resume: activity.resumeUntil[user.ID].After(now), blocked: activity.kickedUntil[user.ID].After(now),
		}
	}
	jsonResponse(response, http.StatusOK, room.view(user, state))
}

func (w *workspace) inviteToRoom(response http.ResponseWriter, request *http.Request, user profile) {
	target, ok := readRoomTarget(response, request)
	if !ok {
		return
	}

	ctx, cancel := context.WithTimeout(request.Context(), admissionTimeout)
	defer cancel()
	w.calls.mu.Lock()
	defer w.calls.mu.Unlock()
	room, ok := w.roomForModeration(ctx, response, request, user)
	if !ok {
		return
	}
	var invited string
	err := w.db.QueryRowContext(ctx, `
		INSERT INTO occupation_invitations (room_id, device_id, expires_at)
		SELECT $1, id, now() + make_interval(mins => $3) FROM occupation_devices
		WHERE id=$2 AND approved AND email <> ''
		ON CONFLICT (room_id, device_id) DO UPDATE SET expires_at=EXCLUDED.expires_at
		RETURNING device_id`, room.ID, target, invitationLifetimeMinutes).Scan(&invited)
	if errors.Is(err, sql.ErrNoRows) {
		problem(response, http.StatusNotFound, "That installation has no configured email or does not exist.")
		return
	}
	if err != nil {
		databaseProblem(response, err)
		return
	}
	if activity := w.calls.rooms[room.ID]; activity != nil {
		delete(activity.kickedUntil, target)
	}
	jsonResponse(response, http.StatusOK, map[string]bool{"ok": true})
}

func (w *workspace) kickFromRoom(response http.ResponseWriter, request *http.Request, user profile) {
	target, ok := readRoomTarget(response, request)
	if !ok {
		return
	}

	ctx, cancel := context.WithTimeout(request.Context(), admissionTimeout)
	defer cancel()
	w.calls.mu.Lock()
	defer w.calls.mu.Unlock()
	room, ok := w.roomForModeration(ctx, response, request, user)
	if !ok {
		return
	}
	participant := w.calls.byUser[target]
	if participant == nil || participant.room != room.ID {
		problem(response, http.StatusNotFound, "That participant has already left the room.")
		return
	}
	if target == user.ID {
		problem(response, http.StatusBadRequest, "Use Leave to leave your own call.")
		return
	}
	if !user.IsAdmin {
		var administrator bool
		if err := w.db.QueryRowContext(ctx, "SELECT is_admin FROM occupation_devices WHERE id=$1", target).Scan(&administrator); err != nil {
			databaseProblem(response, err)
			return
		}
		if administrator || target == room.OwnerID {
			problem(response, http.StatusForbidden, "Only a workspace administrator may remove that participant.")
			return
		}
	}
	if _, err := w.db.ExecContext(ctx, "DELETE FROM occupation_invitations WHERE room_id=$1 AND device_id=$2", room.ID, target); err != nil {
		databaseProblem(response, err)
		return
	}

	w.calls.remove(participant, time.Now(), false)
	participant.terminate("A room manager removed you from the call.")
	jsonResponse(response, http.StatusOK, map[string]bool{"ok": true})
}

func (w *workspace) grantRoomManager(response http.ResponseWriter, request *http.Request, user profile) {
	target, ok := readRoomTarget(response, request)
	if !ok {
		return
	}

	ctx, cancel := context.WithTimeout(request.Context(), admissionTimeout)
	defer cancel()
	w.calls.mu.Lock()
	defer w.calls.mu.Unlock()
	room, ok := w.roomForModeration(ctx, response, request, user)
	if !ok {
		return
	}
	if !room.canAssignManagers(user) {
		problem(response, http.StatusForbidden, "Only a workspace administrator or room owner may assign room managers.")
		return
	}
	var assigned string
	err := w.db.QueryRowContext(ctx, `
		INSERT INTO occupation_room_managers (room_id, device_id)
		SELECT $1, id FROM occupation_devices WHERE id=$2 AND approved AND email <> ''
		ON CONFLICT (room_id, device_id) DO UPDATE SET device_id=EXCLUDED.device_id
		RETURNING device_id`, room.ID, target).Scan(&assigned)
	if errors.Is(err, sql.ErrNoRows) {
		problem(response, http.StatusNotFound, "That installation has no configured email or does not exist.")
		return
	}
	if err != nil {
		databaseProblem(response, err)
		return
	}
	jsonResponse(response, http.StatusOK, map[string]bool{"ok": true})
}

func readRoomTarget(response http.ResponseWriter, request *http.Request) (string, bool) {
	var target struct {
		UserID string `json:"userId"`
	}
	if !readJSON(response, request, &target) {
		return "", false
	}
	if !roomCodeValid(target.UserID) {
		problem(response, http.StatusBadRequest, "Select a valid workspace participant.")
		return "", false
	}
	return target.UserID, true
}

func (w *workspace) roomForModeration(ctx context.Context, response http.ResponseWriter, request *http.Request, user profile) (roomPermission, bool) {
	id := request.PathValue("id")
	if !roomCodeValid(id) {
		problem(response, http.StatusBadRequest, "Select a valid workspace room.")
		return roomPermission{}, false
	}
	room, err := w.roomPermissions(ctx, id, user)
	switch {
	case errors.Is(err, sql.ErrNoRows):
		problem(response, http.StatusNotFound, "That workspace room no longer exists.")
	case err != nil:
		databaseProblem(response, err)
	case !room.canManage(user):
		problem(response, http.StatusForbidden, "This action requires a room manager.")
	default:
		return room, true
	}
	return roomPermission{}, false
}
