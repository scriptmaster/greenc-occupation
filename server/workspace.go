package main

import (
	"context"
	"database/sql"
	_ "embed"
	"encoding/json"
	"errors"
	"io"
	"log"
	"net/http"
	"strings"
	"sync"
	"time"

	_ "github.com/jackc/pgx/v5/stdlib"
)

//go:embed schema.sql
var schema string

const apiPath = "/occupation/api/"

type workspace struct {
	db              *sql.DB
	bootstrap       string
	today           func() time.Time
	calls           *managedCalls
	updateMu        sync.Mutex
	updateSignal    chan struct{}
	updateClients   chan struct{}
	requireApproval bool
	developer       developerConfig
}

func openWorkspace(ctx context.Context, dsn, bootstrap string) (*workspace, error) {
	db, err := sql.Open("pgx", dsn)
	if err != nil {
		return nil, err
	}
	db.SetMaxOpenConns(12)
	db.SetMaxIdleConns(4)
	db.SetConnMaxIdleTime(5 * time.Minute)
	tx, err := db.BeginTx(ctx, nil)
	if err == nil {
		_, err = tx.ExecContext(ctx, "SELECT pg_advisory_xact_lock(80657101)")
		if err == nil {
			_, err = tx.ExecContext(ctx, schema)
		}
		if err == nil {
			err = tx.Commit()
		}
		_ = tx.Rollback()
	}
	if err != nil {
		_ = db.Close()
		return nil, err
	}

	service := &workspace{db: db, bootstrap: bootstrap, today: time.Now,
		updateSignal: make(chan struct{}), updateClients: make(chan struct{}, 256)}
	service.calls = newManagedCalls(service)
	return service, nil
}

func (w *workspace) register(mux *http.ServeMux) {
	mux.HandleFunc("GET "+apiPath+"health", w.health)
	mux.HandleFunc("POST "+apiPath+"enroll", w.enroll)
	mux.HandleFunc("GET "+apiPath+"me", w.member(w.getProfile))
	mux.HandleFunc("PATCH "+apiPath+"me", w.member(w.editProfile))
	mux.HandleFunc("GET "+apiPath+"devices", w.member(w.listDevices))
	mux.HandleFunc("PATCH "+apiPath+"devices/{id}", w.member(w.renameDevice))
	mux.HandleFunc("POST "+apiPath+"devices/{id}/approve", w.member(w.approveDevice))
	mux.HandleFunc("PATCH "+apiPath+"devices/{id}/roles", w.admin(w.assignDeviceRoles))
	mux.HandleFunc("GET "+apiPath+"roles", w.admin(w.listRoles))
	mux.HandleFunc("POST "+apiPath+"roles", w.admin(w.saveRole))
	mux.HandleFunc("PATCH "+apiPath+"roles/{id}", w.admin(w.saveRole))
	mux.HandleFunc("POST "+apiPath+"presence", w.member(w.presence))
	mux.HandleFunc("GET "+apiPath+"engage", w.member(w.engageChannels))
	mux.HandleFunc("PATCH "+apiPath+"engage/{id}", w.member(w.editEngage))
	mux.HandleFunc("GET "+apiPath+"dev/resources", w.member(w.developerResources))
	mux.HandleFunc("GET "+apiPath+"dev/shell/{id}", w.member(w.developerShell))
	mux.HandleFunc("GET "+apiPath+"directory", w.member(w.directory))
	mux.HandleFunc("POST "+apiPath+"rooms", w.member(w.createRoom))
	mux.HandleFunc("PATCH "+apiPath+"rooms/{id}", w.member(w.editRoom))
	mux.HandleFunc("POST "+apiPath+"rooms/{id}/invite", w.member(w.inviteToRoom))
	mux.HandleFunc("POST "+apiPath+"rooms/{id}/kick", w.member(w.kickFromRoom))
	mux.HandleFunc("POST "+apiPath+"rooms/{id}/manager", w.member(w.grantRoomManager))
	mux.HandleFunc("GET "+apiPath+"tasks", w.member(w.listTasks))
	mux.HandleFunc("POST "+apiPath+"tasks", w.member(w.createTask))
	mux.HandleFunc("PATCH "+apiPath+"tasks/{id}", w.member(w.editTask))
	mux.HandleFunc("GET "+apiPath+"updates", w.member(w.getUpdatePolicy))
	mux.HandleFunc("GET "+apiPath+"updates/watch", w.member(w.watchUpdates))
	mux.HandleFunc("POST "+apiPath+"updates/force", w.member(w.forceUpdate))
}

func (w *workspace) health(response http.ResponseWriter, request *http.Request) {
	ctx, cancel := context.WithTimeout(request.Context(), 2*time.Second)
	defer cancel()
	if w.db.PingContext(ctx) != nil {
		problem(response, http.StatusServiceUnavailable, "The workspace database is unavailable.")
		return
	}
	jsonResponse(response, http.StatusOK, map[string]bool{"online": true})
}

func (w *workspace) member(handle func(http.ResponseWriter, *http.Request, profile)) http.HandlerFunc {
	return func(response http.ResponseWriter, request *http.Request) {
		authorization := request.Header.Get("Authorization")
		user, err := w.authenticate(request.Context(), strings.TrimPrefix(authorization, "Bearer "))
		if !strings.HasPrefix(authorization, "Bearer ") || errors.Is(err, sql.ErrNoRows) {
			problem(response, http.StatusUnauthorized, "This installation is not enrolled.")
			return
		}
		if err != nil {
			databaseProblem(response, err)
			return
		}
		if !user.Approved && !pendingAccess(request.URL.Path) {
			problem(response, http.StatusForbidden, "This device is waiting for administrator approval.")
			return
		}
		handle(response, request, user)
	}
}

func pendingAccess(path string) bool {
	switch path {
	case apiPath + "me", apiPath + "presence", apiPath + "updates", apiPath + "updates/watch":
		return true
	}
	return false
}

func (w *workspace) admin(handle http.HandlerFunc) http.HandlerFunc {
	return w.member(func(response http.ResponseWriter, request *http.Request, user profile) {
		if !user.IsAdmin {
			problem(response, http.StatusForbidden, "This action requires an administrator.")
			return
		}

		handle(response, request)
	})
}

func callCORS(next http.Handler) http.Handler {
	return http.HandlerFunc(func(response http.ResponseWriter, request *http.Request) {
		if strings.HasPrefix(request.URL.Path, apiPath) && request.Header.Get("Origin") == allowedOrigin {
			response.Header().Set("Access-Control-Allow-Origin", allowedOrigin)
			response.Header().Set("Access-Control-Allow-Methods", "GET, POST, PATCH, OPTIONS")
			response.Header().Set("Access-Control-Allow-Headers", "Authorization, Content-Type")
			response.Header().Add("Vary", "Origin")
			if request.Method == http.MethodOptions {
				response.WriteHeader(http.StatusNoContent)
				return
			}
		}
		next.ServeHTTP(response, request)
	})
}

func readJSON(response http.ResponseWriter, request *http.Request, output any) bool {
	request.Body = http.MaxBytesReader(response, request.Body, 128*1024)
	decoder := json.NewDecoder(request.Body)
	decoder.DisallowUnknownFields()
	if decoder.Decode(output) != nil || decoder.Decode(new(any)) != io.EOF {
		problem(response, http.StatusBadRequest, "Enter a valid JSON request.")
		return false
	}
	return true
}

func jsonResponse(response http.ResponseWriter, status int, body any) {
	response.Header().Set("Content-Type", "application/json")
	response.Header().Set("Cache-Control", "no-store")
	response.Header().Set("X-Content-Type-Options", "nosniff")
	response.WriteHeader(status)
	_ = json.NewEncoder(response).Encode(body)
}

func problem(response http.ResponseWriter, status int, message string) {
	jsonResponse(response, status, struct {
		Error string `json:"error"`
	}{message})
}

func databaseProblem(response http.ResponseWriter, err error) {
	// PostgreSQL diagnostics may include attempted values, including addresses.
	log.Printf("Occupation database operation failed (%T)", err)
	problem(response, http.StatusServiceUnavailable, "The workspace could not complete that operation.")
}
