package main

import (
	"context"
	"database/sql"
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"net/url"
	"os"
	"strings"
	"testing"
	"time"
)

func TestSprintAtFixedKolkataBoundary(t *testing.T) {
	cases := []struct {
		name  string
		at    time.Time
		start string
		end   string
	}{
		{"before anchor", sprintAnchor.Add(-time.Nanosecond), "2026-11-09", "2026-11-23"},
		{"anchor", sprintAnchor, "2026-11-23", "2026-12-07"},
		{"last instant", sprintAnchor.AddDate(0, 0, 14).Add(-time.Nanosecond), "2026-11-23", "2026-12-07"},
		{"next sprint UTC", time.Date(2026, time.December, 6, 18, 30, 0, 0, time.UTC), "2026-12-07", "2026-12-21"},
		{"year boundary", time.Date(2027, time.January, 1, 12, 0, 0, 0, time.UTC), "2026-12-21", "2027-01-04"},
	}
	for _, test := range cases {
		t.Run(test.name, func(t *testing.T) {
			got := sprintAt(test.at)
			want := sprint{ID: test.start, Start: test.start, End: test.end}
			if got != want {
				t.Fatalf("sprintAt(%s) = %+v, want %+v", test.at, got, want)
			}
		})
	}
}

func TestTaskDescriptionValidation(t *testing.T) {
	if !validDescription("Review changes\r\n\tCheck file") || !validDescription(strings.Repeat("漢", 8000)) {
		t.Fatal("rejected a supported description")
	}
	if validDescription("invalid\x00character") || validDescription(strings.Repeat("a", 8001)) {
		t.Fatal("accepted an unsupported description")
	}
}

func TestSprintRolloverInPostgreSQL(t *testing.T) {
	db := taskTestDatabase(t)
	now := sprintAnchor
	service := &workspace{db: db, today: func() time.Time { return now }}

	first := taskTestSnapshot(t, service)
	if first.Tasks == nil || first.Reports == nil || len(first.Tasks) != 0 || len(first.Reports) != 1 {
		t.Fatalf("initial workspace: %+v", first)
	}

	open := taskTestCreate(t, service, "Keep the review", false)
	deferred := taskTestCreate(t, service, "Defer this one", false)
	closed := taskTestCreate(t, service, "Done already", false)
	backlog := taskTestCreate(t, service, "Future work", true)
	taskTestPatch(t, service, open.ID, `{"status":"in_review","description":"Ready for a second look.\nFollow up."}`, http.StatusOK)
	taskTestPatch(t, service, open.ID, `{"title":"Ready for review"}`, http.StatusOK)
	taskTestPatch(t, service, deferred.ID, `{"status":"deferred"}`, http.StatusOK)
	taskTestPatch(t, service, closed.ID, `{"status":"closed"}`, http.StatusOK)
	taskTestPatch(t, service, backlog.ID, `{"backlog":false}`, http.StatusOK)
	taskTestPatch(t, service, backlog.ID, `{"backlog":true}`, http.StatusOK)

	now = now.AddDate(0, 0, 28)
	if err := service.rollSprints(context.Background()); err != nil {
		t.Fatal(err)
	}
	if err := service.rollSprints(context.Background()); err != nil {
		t.Fatal(err)
	}
	next := taskTestSnapshot(t, service)

	if next.CurrentSprint.Start != "2026-12-21" || len(next.Tasks) != 3 || len(next.Reports) != 3 {
		t.Fatalf("rollover snapshot: %+v", next)
	}
	for _, task := range next.Tasks {
		switch task.ID {
		case open.ID:
			if task.Title != "Ready for review" || task.Description != "Ready for a second look.\nFollow up." ||
				task.Status != "in_review" || task.SprintID == nil || *task.SprintID != next.CurrentSprint.ID {
				t.Fatalf("review task incorrectly carried: %+v", task)
			}
		case deferred.ID:
			if task.Status != "deferred" || task.SprintID == nil || *task.SprintID != next.CurrentSprint.ID {
				t.Fatalf("deferred task incorrectly carried: %+v", task)
			}
		case backlog.ID:
			if task.Status != "todo" || task.SprintID != nil {
				t.Fatalf("backlog task moved unexpectedly: %+v", task)
			}
		default:
			t.Fatalf("archived task appears on the active board: %+v", task)
		}
	}
	if next.Reports[0].Closed != 0 || next.Reports[1].Closed != 0 || next.Reports[2].Closed != 1 {
		t.Fatalf("closed counts: %+v", next.Reports)
	}
	for _, report := range next.Reports {
		if report.Deferred != 1 || report.Remaining != 1 {
			t.Fatalf("carried counts: %+v", next.Reports)
		}
	}

	taskTestPatch(t, service, closed.ID, `{"status":"todo"}`, http.StatusNotFound)
	var archivedSprint string
	if err := db.QueryRow("SELECT sprint_id FROM occupation_tasks WHERE id=$1", closed.ID).Scan(&archivedSprint); err != nil ||
		archivedSprint != first.CurrentSprint.ID {
		t.Fatalf("archived task no longer belongs to the finished sprint: %q, %v", archivedSprint, err)
	}
}

func taskTestDatabase(t *testing.T) *sql.DB {
	t.Helper()
	dsn := os.Getenv("OCCUPATION_TEST_POSTGRES")
	if dsn == "" {
		t.Skip("set OCCUPATION_TEST_POSTGRES to a disposable PostgreSQL URL")
	}
	endpoint, err := url.Parse(dsn)
	if err != nil || (endpoint.Scheme != "postgres" && endpoint.Scheme != "postgresql") {
		t.Fatal("OCCUPATION_TEST_POSTGRES must be a PostgreSQL URL")
	}
	root, err := sql.Open("pgx", dsn)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { _ = root.Close() })

	id, err := createID()
	if err != nil {
		t.Fatal(err)
	}
	namespace := "occupation_test_" + id
	ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
	defer cancel()
	if _, err := root.ExecContext(ctx, "CREATE SCHEMA "+namespace); err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() {
		ctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
		defer cancel()
		if _, err := root.ExecContext(ctx, "DROP SCHEMA "+namespace+" CASCADE"); err != nil {
			t.Error(err)
		}
	})

	options := endpoint.Query()
	options.Set("search_path", namespace)
	endpoint.RawQuery = options.Encode()
	db, err := sql.Open("pgx", endpoint.String())
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { _ = db.Close() })
	if _, err := db.ExecContext(ctx, schema); err != nil {
		t.Fatal(err)
	}

	return db
}

func taskTestSnapshot(t *testing.T, service *workspace) taskWorkspace {
	t.Helper()
	var output taskWorkspace
	taskTestRequest(t, service.listTasks, http.MethodGet, "", "", http.StatusOK, &output)

	return output
}

func taskTestCreate(t *testing.T, service *workspace, title string, backlog bool) workItem {
	t.Helper()
	input, err := json.Marshal(map[string]any{"title": title, "backlog": backlog})
	if err != nil {
		t.Fatal(err)
	}

	var output workItem
	taskTestRequest(t, service.createTask, http.MethodPost, "", string(input), http.StatusCreated, &output)

	return output
}

func taskTestPatch(t *testing.T, service *workspace, id, input string, expected int) {
	t.Helper()
	taskTestRequest(t, service.editTask, http.MethodPatch, id, input, expected, nil)
}

func taskTestRequest(t *testing.T, handle func(http.ResponseWriter, *http.Request, profile),
	method, id, input string, expected int, output any) {
	t.Helper()
	request := httptest.NewRequest(method, "/occupation/api/tasks/"+id, strings.NewReader(input))
	request.SetPathValue("id", id)
	response := httptest.NewRecorder()
	handle(response, request, profile{})
	if response.Code != expected {
		t.Fatalf("%s %s: status %d, want %d. Body: %s", method, id, response.Code, expected, response.Body)
	}
	if output != nil {
		if err := json.Unmarshal(response.Body.Bytes(), output); err != nil {
			t.Fatal(err)
		}
	}
}
