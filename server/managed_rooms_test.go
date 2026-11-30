package main

import (
	"bytes"
	"context"
	"crypto/rand"
	"database/sql"
	"encoding/base64"
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"net/url"
	"os"
	"regexp"
	"slices"
	"strings"
	"testing"
	"time"

	"github.com/gorilla/websocket"
)

func TestManagedRoomPermissionRules(t *testing.T) {
	owner := profile{ID: "owner", Email: "owner@example.test"}
	admin := profile{ID: "admin", Email: "admin@example.test", IsAdmin: true}
	manager := profile{ID: "manager", Email: "manager@example.test"}
	member := profile{ID: "member", Email: "member@example.test"}
	waiting := profile{ID: "waiting"}
	lock := roomPermission{ID: testRoom, OwnerID: owner.ID, Locked: true, managers: []string{manager.ID}}
	if !lock.canAssignManagers(owner) || !lock.canAssignManagers(admin) || lock.canAssignManagers(manager) {
		t.Fatal("room manager delegation must stay with the room owner and workspace administrator")
	}
	for _, allowed := range []profile{owner, admin, manager} {
		if !lock.canManage(allowed) || !lock.permitsJoin(allowed, false, false, false) {
			t.Fatalf("manager %q must be able to moderate and enter a locked room", allowed.ID)
		}
	}
	if lock.permitsJoin(member, false, false, false) || lock.permitsJoin(waiting, false, true, false) {
		t.Fatal("locked room admitted someone without access")
	}
	if !lock.permitsJoin(member, true, false, false) || !lock.permitsJoin(member, false, true, false) ||
		lock.permitsJoin(member, false, true, true) {
		t.Fatal("current members and recent disconnects should rejoin unless removed")
	}
	invited := lock
	invited.invited = true
	if !invited.permitsJoin(member, false, false, false) || invited.permitsJoin(member, false, false, true) {
		t.Fatal("an invitation should otherwise grant access to the locked room")
	}
	open := lock
	open.Locked = false
	if !open.permitsJoin(member, false, false, false) || open.permitsJoin(waiting, false, false, false) {
		t.Fatal("open rooms require a configured workspace identity")
	}
	full := open.view(member, roomPresence{count: maxManagedParticipants})
	existing := open.view(member, roomPresence{count: maxManagedParticipants, joined: true})
	if !full.Full || full.CanJoin || existing.Full || !existing.CanJoin {
		t.Fatal("the participant cap must preserve a current connection's replacement")
	}
}

func TestManagedDirectoryModerationAndSignaling(t *testing.T) {
	api := managedRoomTestServer(t)
	admin := api.enroll(t, "Administrator", true)
	alice := api.enroll(t, "Alice", false)
	bob := api.enroll(t, "Bob", false)
	carol := api.enroll(t, "Carol", false)
	api.member(t, "POST", "rooms", alice, "{}", http.StatusForbidden, nil)

	var room directoryRoom
	api.member(t, "POST", "rooms", admin, `{"name":"A client-supplied room name"}`, http.StatusCreated, &room)
	if validName := regexp.MustCompile(`^[a-z]+-[a-z]+-[0-9]{3}$`); !validName.MatchString(room.Name) || room.Locked {
		t.Fatalf("new room must be unlocked with a generated name, got %+v", room)
	}
	path := "rooms/" + room.ID
	base := api.snapshot(t, carol)
	requireLobby(t, base, admin, alice, bob, carol)

	unauthenticated := api.socket(t)
	write(t, unauthenticated, socketJoin(room.ID, "invalid"))
	managedRead(t, unauthenticated, "error")

	host := api.socket(t)
	joinManaged(t, host, room.ID, admin)
	a := api.socket(t)
	joinManaged(t, a, room.ID, alice, admin.ID)
	noticeFrom(t, host, "peer-joined", alice.ID)

	b := api.socket(t)
	joinManaged(t, b, room.ID, bob, admin.ID, alice.ID)
	noticeFrom(t, host, "peer-joined", bob.ID)
	noticeFrom(t, a, "peer-joined", bob.ID)

	write(t, b, fmt.Sprintf(`{"type":"description","peerId":"spoofed","targetId":%q,"description":{"type":"offer","sdp":"fixture"}}`, alice.ID))
	var offer directedSignal
	if err := json.Unmarshal([]byte(managedRead(t, a, "description")), &offer); err != nil ||
		offer.PeerID != bob.ID || string(offer.Description) != `{"type":"offer","sdp":"fixture"}` {
		t.Fatalf("the directed offer did not carry the authenticated sender: %v, %+v", err, offer)
	}
	write(t, a, fmt.Sprintf(`{"type":"candidate","targetId":%q,"candidate":{"candidate":"fixture"}}`, bob.ID))
	noticeFrom(t, b, "candidate", alice.ID)

	api.member(t, "PATCH", path, alice, `{"locked":true}`, http.StatusForbidden, nil)
	api.member(t, "PATCH", path, admin, `{"locked":true}`, http.StatusOK, nil)
	locked := api.snapshot(t, carol)
	requireLobby(t, locked, carol)
	lockedRoom := findRoom(t, locked, room.ID)
	if !lockedRoom.Locked || lockedRoom.CanJoin || len(lockedRoom.Participants) != 3 {
		t.Fatalf("a locked room must still list its participants: %+v", lockedRoom)
	}
	c := api.socket(t)
	write(t, c, socketJoin(room.ID, carol.Token))
	managedRead(t, c, "error")

	api.member(t, "POST", path+"/manager", admin, target(alice), http.StatusOK, nil)
	delegated := findRoom(t, api.snapshot(t, alice), room.ID)
	if !delegated.CanManage || delegated.CanAssignManagers || !slices.Contains(delegated.Managers, alice.ID) {
		t.Fatalf("room manager was not delegated: %+v", delegated)
	}
	api.member(t, "POST", path+"/kick", alice, target(admin), http.StatusForbidden, nil)
	api.member(t, "POST", path+"/invite", alice, target(carol), http.StatusOK, nil)
	invited := api.snapshot(t, carol)
	if len(invited.Invitations) != 1 || invited.Invitations[0].ID != room.ID || !invited.Invitations[0].CanJoin {
		t.Fatalf("locked room invitation missing: %+v", invited.Invitations)
	}
	joinManaged(t, c, room.ID, carol, admin.ID, alice.ID, bob.ID)
	for _, peer := range []*websocket.Conn{host, a, b} {
		noticeFrom(t, peer, "peer-joined", carol.ID)
	}
	requireLobby(t, api.snapshot(t, carol))

	if err := b.Close(); err != nil {
		t.Fatal(err)
	}
	for _, peer := range []*websocket.Conn{host, a, c} {
		noticeFrom(t, peer, "peer-left", bob.ID)
	}
	if !findRoom(t, api.snapshot(t, bob), room.ID).CanJoin {
		t.Fatal("an ongoing locked meeting must allow a participant to reconnect")
	}
	b = api.socket(t)
	joinManaged(t, b, room.ID, bob, admin.ID, alice.ID, carol.ID)
	for _, peer := range []*websocket.Conn{host, a, c} {
		noticeFrom(t, peer, "peer-joined", bob.ID)
	}

	api.member(t, "POST", path+"/kick", alice, target(bob), http.StatusOK, nil)
	managedRead(t, b, "error")
	for _, peer := range []*websocket.Conn{host, a, c} {
		noticeFrom(t, peer, "peer-left", bob.ID)
	}
	api.member(t, "PATCH", path, admin, `{"locked":false}`, http.StatusOK, nil)
	kicked := api.snapshot(t, bob)
	requireLobby(t, kicked, bob)
	rejected := findRoom(t, kicked, room.ID)
	if !rejected.Removed || rejected.CanJoin {
		t.Fatalf("opening the room must not readmit a removed participant: %+v", rejected)
	}
	newBob := api.socket(t)
	write(t, newBob, socketJoin(room.ID, bob.Token))
	managedRead(t, newBob, "error")
	api.member(t, "POST", path+"/invite", alice, target(bob), http.StatusOK, nil)
	joinManaged(t, newBob, room.ID, bob, admin.ID, alice.ID, carol.ID)
	for _, peer := range []*websocket.Conn{host, a, c} {
		noticeFrom(t, peer, "peer-joined", bob.ID)
	}

	replacement := api.socket(t)
	joinManaged(t, replacement, room.ID, alice, admin.ID, bob.ID, carol.ID)
	managedRead(t, a, "error")
	for _, peer := range []*websocket.Conn{host, newBob, c} {
		noticeFrom(t, peer, "peer-left", alice.ID)
		noticeFrom(t, peer, "peer-joined", alice.ID)
	}
	if err := a.Close(); err != nil {
		t.Fatal(err)
	}
	write(t, replacement, fmt.Sprintf(`{"type":"candidate","targetId":%q,"candidate":{"candidate":"after-replacement"}}`, bob.ID))
	noticeFrom(t, newBob, "candidate", alice.ID)
}

func TestPublicEnrollmentRequiresApprovalForSharedData(t *testing.T) {
	api := managedRoomTestServer(t, true)
	admin := api.enroll(t, "Administrator", true)
	member := api.enroll(t, "Pending", false)
	if !admin.Approved || member.Approved {
		t.Fatalf("unexpected first-device approval: admin=%v member=%v", admin.Approved, member.Approved)
	}
	api.member(t, "GET", "me", member, "", http.StatusOK, nil)
	api.member(t, "GET", "directory", member, "", http.StatusForbidden, nil)
	api.member(t, "GET", "tasks", member, "", http.StatusForbidden, nil)
	path := "devices/" + member.ID + "/approve"
	api.member(t, "POST", path, member, "", http.StatusForbidden, nil)
	directory := api.snapshot(t, admin)
	for _, person := range directory.Lobby {
		if person.ID == member.ID {
			t.Fatal("a pending device was exposed in the lobby")
		}
	}
	api.member(t, "POST", path, admin, "", http.StatusOK, &member.profile)
	if !member.Approved {
		t.Fatal("administrator approval was not stored")
	}
	api.member(t, "GET", "tasks", member, "", http.StatusOK, nil)
}

type managedTestClient struct {
	URL     string
	service *workspace
}

type managedTestUser struct {
	profile
	Token string
}

func managedRoomTestServer(t *testing.T, requireApproval ...bool) managedTestClient {
	t.Helper()
	dsn := os.Getenv("OCCUPATION_TEST_POSTGRES")
	if dsn == "" {
		t.Skip("set OCCUPATION_TEST_POSTGRES to run the isolated PostgreSQL call test")
	}
	base, err := url.Parse(dsn)
	if err != nil || base.Scheme != "postgres" && base.Scheme != "postgresql" {
		t.Fatal("use a PostgreSQL test connection URL")
	}
	db, err := sql.Open("pgx", dsn)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { _ = db.Close() })
	id, err := createID()
	if err != nil {
		t.Fatal(err)
	}
	schemaName := "occupation_rooms_test_" + id
	ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
	defer cancel()
	if _, err := db.ExecContext(ctx, "CREATE SCHEMA "+schemaName); err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() {
		ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
		defer cancel()
		if _, err := db.ExecContext(ctx, "DROP SCHEMA "+schemaName+" CASCADE"); err != nil {
			t.Error(err)
		}
	})
	query := base.Query()
	query.Set("search_path", schemaName)
	base.RawQuery = query.Encode()
	service, err := openWorkspace(ctx, base.String(), "managed-room-fixture")
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { _ = service.db.Close() })
	service.requireApproval = len(requireApproval) != 0 && requireApproval[0]

	mux := http.NewServeMux()
	service.register(mux)
	mux.Handle(signalPath, service.calls)
	server := httptest.NewServer(callCORS(mux))
	t.Cleanup(server.Close)
	return managedTestClient{URL: server.URL, service: service}
}

func (api managedTestClient) enroll(t *testing.T, name string, admin bool) managedTestUser {
	t.Helper()
	var random [32]byte
	if _, err := rand.Read(random[:]); err != nil {
		t.Fatal(err)
	}
	token := base64.RawURLEncoding.EncodeToString(random[:])
	body := fmt.Sprintf(`{"token":%q,"deviceName":"fixture","windowsUser":"fixture","macAddress":""}`, token)
	request, err := http.NewRequest("POST", api.URL+apiPath+"enroll", strings.NewReader(body))
	if err != nil {
		t.Fatal(err)
	}
	request.Header.Set("X-Occupation-Bootstrap", "managed-room-fixture")
	var user profile
	performManagedRequest(t, request, http.StatusCreated, &user)
	if user.IsAdmin != admin {
		t.Fatalf("unexpected administrator profile: %+v", user)
	}
	account := managedTestUser{profile: user, Token: token}
	details := fmt.Sprintf(`{"displayName":%q,"email":%q}`, name, strings.ToLower(name)+"@example.test")
	api.member(t, "PATCH", "me", account, details, http.StatusOK, &account.profile)
	return account
}

func (api managedTestClient) member(t *testing.T, method, path string, user managedTestUser, body string, status int, decode any) {
	t.Helper()
	request, err := http.NewRequest(method, api.URL+apiPath+path, strings.NewReader(body))
	if err != nil {
		t.Fatal(err)
	}
	request.Header.Set("Authorization", "Bearer "+user.Token)
	performManagedRequest(t, request, status, decode)
}

func performManagedRequest(t *testing.T, request *http.Request, status int, decode any) {
	t.Helper()
	client := &http.Client{Timeout: testDeadline}
	response, err := client.Do(request)
	if err != nil {
		t.Fatal(err)
	}
	defer response.Body.Close()
	var body bytes.Buffer
	if _, err := body.ReadFrom(response.Body); err != nil {
		t.Fatal(err)
	}
	if response.StatusCode != status {
		t.Fatalf("%s %s expected %d got %d: %s", request.Method, request.URL.Path, status, response.StatusCode, &body)
	}
	if decode != nil && json.Unmarshal(body.Bytes(), decode) != nil {
		t.Fatalf("invalid response: %s", &body)
	}
}

func (api managedTestClient) snapshot(t *testing.T, user managedTestUser) callDirectory {
	t.Helper()
	var directory callDirectory
	api.member(t, "GET", "directory", user, "", http.StatusOK, &directory)
	return directory
}

func (api managedTestClient) socket(t *testing.T) *websocket.Conn {
	t.Helper()
	return openPeer(t, "ws"+strings.TrimPrefix(api.URL, "http")+signalPath)
}

func requireLobby(t *testing.T, directory callDirectory, users ...managedTestUser) {
	t.Helper()
	if len(directory.Lobby) != len(users) {
		t.Fatalf("unexpected lobby membership: %+v", directory.Lobby)
	}
	for _, user := range users {
		if !slices.ContainsFunc(directory.Lobby, func(member profile) bool { return member.ID == user.ID }) {
			t.Fatalf("lobby is missing %q", user.ID)
		}
	}
}

func findRoom(t *testing.T, directory callDirectory, id string) directoryRoom {
	t.Helper()
	for _, room := range directory.Rooms {
		if room.ID == id {
			return room
		}
	}
	t.Fatalf("room %q missing from directory", id)
	return directoryRoom{}
}

func target(user managedTestUser) string {
	return fmt.Sprintf(`{"userId":%q}`, user.ID)
}

func socketJoin(roomID, token string) string {
	return fmt.Sprintf(`{"type":"join","room":%q,"token":%q}`, roomID, token)
}

func joinManaged(t *testing.T, socket *websocket.Conn, roomID string, user managedTestUser, peers ...string) {
	t.Helper()
	write(t, socket, socketJoin(roomID, user.Token))
	var joined managedJoinNotice
	message := managedRead(t, socket, "joined")
	slices.Sort(peers)
	if err := json.Unmarshal([]byte(message), &joined); err != nil || joined.SelfID != user.ID || joined.Peers == nil ||
		!slices.Equal(joined.Peers, peers) {
		t.Fatalf("unexpected joined message: %s", message)
	}
}

func noticeFrom(t *testing.T, socket *websocket.Conn, kind, id string) {
	t.Helper()
	var notice signalNotice
	message := managedRead(t, socket, kind)
	if err := json.Unmarshal([]byte(message), &notice); err != nil || notice.PeerID != id {
		t.Fatalf("expected %s notice for %s, got %s", kind, id, message)
	}
}

func managedRead(t *testing.T, socket *websocket.Conn, kind string) string {
	t.Helper()
	if err := socket.SetReadDeadline(time.Now().Add(testDeadline)); err != nil {
		t.Fatal(err)
	}
	return read(t, socket, kind)
}
