package main

import (
	"context"
	"database/sql"
	"errors"
	"net/http"
	"strings"
	"time"
	"unicode"
	"unicode/utf8"
)

const sprintDays = 14
const sprintSeconds = sprintDays * 24 * 60 * 60

// India has used this UTC offset throughout the supported sprint calendar.
var sprintLocation = time.FixedZone("Asia/Kolkata", 5*60*60+30*60)
var sprintAnchor = time.Date(2026, time.November, 23, 0, 0, 0, 0, sprintLocation)

type sprint struct {
	ID    string `json:"id"`
	Start string `json:"start"`
	End   string `json:"end"`
}

type workItem struct {
	ID          string    `json:"id"`
	Title       string    `json:"title"`
	Description string    `json:"description"`
	Status      string    `json:"status"`
	SprintID    *string   `json:"sprintId"`
	CreatedAt   time.Time `json:"createdAt"`
	UpdatedAt   time.Time `json:"updatedAt"`
}

type sprintReport struct {
	SprintID  string `json:"sprintId"`
	Start     string `json:"start"`
	End       string `json:"end"`
	Closed    int    `json:"closed"`
	Deferred  int    `json:"deferred"`
	Remaining int    `json:"remaining"`
}

type taskWorkspace struct {
	CurrentSprint sprint         `json:"currentSprint"`
	Tasks         []workItem     `json:"tasks"`
	Reports       []sprintReport `json:"reports"`
}

const taskColumns = "id, title, description, status, sprint_id, created_at, updated_at"

func sprintAt(instant time.Time) sprint {
	distance := instant.Unix() - sprintAnchor.Unix()
	index := distance / sprintSeconds
	if distance%sprintSeconds < 0 {
		index--
	}

	start := time.Unix(sprintAnchor.Unix()+index*sprintSeconds, 0).In(sprintLocation)
	return sprintStarting(start)
}

func sprintStarting(start time.Time) sprint {
	date := start.Format(time.DateOnly)
	return sprint{ID: date, Start: date, End: start.AddDate(0, 0, sprintDays).Format(time.DateOnly)}
}

func ensureSprint(ctx context.Context, tx *sql.Tx, dates sprint) error {
	_, err := tx.ExecContext(ctx, `
		INSERT INTO occupation_sprints (id, starts_on, ends_on)
		VALUES ($1, $2::text::date, $3::text::date)
		ON CONFLICT (id) DO NOTHING`, dates.ID, dates.Start, dates.End)

	return err
}

func advanceSprints(ctx context.Context, tx *sql.Tx, current sprint) error {
	if err := ensureSprint(ctx, tx, current); err != nil {
		return err
	}

	// Catch up one window at a time so reports retain the carried work even
	// if the service was down for more than one sprint boundary.
	for {
		var id string
		var start, end time.Time
		err := tx.QueryRowContext(ctx, `
			SELECT id, starts_on, ends_on FROM occupation_sprints
			WHERE NOT finalized AND ends_on <= $1::text::date
			ORDER BY starts_on LIMIT 1`, current.Start).Scan(&id, &start, &end)
		if errors.Is(err, sql.ErrNoRows) {
			return nil
		}
		if err != nil {
			return err
		}

		if !end.Equal(start.AddDate(0, 0, sprintDays)) {
			return errors.New("unexpected stored sprint duration")
		}

		next := sprintStarting(end)
		if err := ensureSprint(ctx, tx, next); err != nil {
			return err
		}
		if err := closeAndCarry(ctx, tx, id, next.ID); err != nil {
			return err
		}
	}
}

func closeAndCarry(ctx context.Context, tx *sql.Tx, currentID, nextID string) error {
	if _, err := tx.ExecContext(ctx, `
		UPDATE occupation_sprints SET finalized = true, closed = counts.closed,
			deferred = counts.deferred, remaining = counts.remaining
		FROM (
			SELECT count(*) FILTER (WHERE status = 'closed') AS closed,
				count(*) FILTER (WHERE status = 'deferred') AS deferred,
				count(*) FILTER (WHERE status NOT IN ('closed', 'deferred')) AS remaining
			FROM occupation_tasks WHERE sprint_id = $1
		) counts WHERE id = $1`, currentID); err != nil {
		return err
	}

	_, err := tx.ExecContext(ctx, `
		UPDATE occupation_tasks SET sprint_id = $2, updated_at = now()
		WHERE sprint_id = $1 AND status <> 'closed'`, currentID, nextID)

	return err
}

func (w *workspace) beginTaskWork(ctx context.Context) (*sql.Tx, sprint, error) {
	tx, err := w.db.BeginTx(ctx, nil)
	if err != nil {
		return nil, sprint{}, err
	}

	// Serialize user edits and scheduled rollover across service instances.
	if _, err := tx.ExecContext(ctx, "SELECT pg_advisory_xact_lock(80657103)"); err != nil {
		_ = tx.Rollback()
		return nil, sprint{}, err
	}

	current := sprintAt(w.today())
	if err := advanceSprints(ctx, tx, current); err != nil {
		_ = tx.Rollback()
		return nil, sprint{}, err
	}

	return tx, current, nil
}

func (w *workspace) rollSprints(ctx context.Context) error {
	tx, _, err := w.beginTaskWork(ctx)
	if err != nil {
		return err
	}
	defer tx.Rollback()

	return tx.Commit()
}

func readTask(row rowScanner) (workItem, error) {
	var task workItem
	err := row.Scan(&task.ID, &task.Title, &task.Description, &task.Status, &task.SprintID, &task.CreatedAt, &task.UpdatedAt)
	task.CreatedAt = task.CreatedAt.UTC()
	task.UpdatedAt = task.UpdatedAt.UTC()

	return task, err
}

func listActiveTasks(ctx context.Context, tx *sql.Tx, currentID string) ([]workItem, error) {
	rows, err := tx.QueryContext(ctx, "SELECT "+taskColumns+` FROM occupation_tasks
		WHERE sprint_id IS NULL OR sprint_id = $1 ORDER BY created_at, id`, currentID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	tasks := make([]workItem, 0)
	for rows.Next() {
		task, err := readTask(rows)
		if err != nil {
			return nil, err
		}

		tasks = append(tasks, task)
	}

	return tasks, rows.Err()
}

func listReports(ctx context.Context, tx *sql.Tx, currentID string) ([]sprintReport, error) {
	rows, err := tx.QueryContext(ctx, `
		SELECT id, starts_on, ends_on, closed, deferred, remaining
		FROM occupation_sprints WHERE finalized AND id <> $1
		UNION ALL
		SELECT id, starts_on, ends_on, counts.closed, counts.deferred, counts.remaining
		FROM occupation_sprints CROSS JOIN (
			SELECT count(*) FILTER (WHERE status = 'closed') AS closed,
				count(*) FILTER (WHERE status = 'deferred') AS deferred,
				count(*) FILTER (WHERE status NOT IN ('closed', 'deferred')) AS remaining
			FROM occupation_tasks WHERE sprint_id = $1
		) counts WHERE id = $1
		ORDER BY starts_on DESC`, currentID)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	reports := make([]sprintReport, 0)
	for rows.Next() {
		var report sprintReport
		var start, end time.Time
		if err := rows.Scan(&report.SprintID, &start, &end, &report.Closed, &report.Deferred, &report.Remaining); err != nil {
			return nil, err
		}

		report.Start = start.Format(time.DateOnly)
		report.End = end.Format(time.DateOnly)
		reports = append(reports, report)
	}

	return reports, rows.Err()
}

func (w *workspace) listTasks(response http.ResponseWriter, request *http.Request, _ profile) {
	ctx := request.Context()
	tx, current, err := w.beginTaskWork(ctx)
	if err != nil {
		databaseProblem(response, err)
		return
	}
	defer tx.Rollback()

	tasks, err := listActiveTasks(ctx, tx, current.ID)
	if err != nil {
		databaseProblem(response, err)
		return
	}
	reports, err := listReports(ctx, tx, current.ID)
	if err == nil {
		err = tx.Commit()
	}
	if err != nil {
		databaseProblem(response, err)
		return
	}

	jsonResponse(response, http.StatusOK, taskWorkspace{CurrentSprint: current, Tasks: tasks, Reports: reports})
}

func validDescription(description string) bool {
	return utf8.RuneCountInString(description) <= 8000 && !strings.ContainsFunc(description, func(r rune) bool {
		return unicode.IsControl(r) && r != '\r' && r != '\n' && r != '\t'
	})
}

func validTaskStatus(status string) bool {
	switch status {
	case "todo", "in_progress", "in_review", "closed", "deferred":
		return true
	default:
		return false
	}
}

func (w *workspace) createTask(response http.ResponseWriter, request *http.Request, _ profile) {
	var input struct {
		Title       string `json:"title"`
		Description string `json:"description"`
		Backlog     bool   `json:"backlog"`
	}
	if !readJSON(response, request, &input) {
		return
	}

	title := strings.TrimSpace(input.Title)
	if !validText(title, 1, 200) || !validDescription(input.Description) {
		problem(response, http.StatusBadRequest, "Enter a title up to 200 characters and a description up to 8,000 characters.")
		return
	}
	id, err := createID()
	if err != nil {
		databaseProblem(response, err)
		return
	}
	ctx := request.Context()
	tx, current, err := w.beginTaskWork(ctx)
	if err != nil {
		databaseProblem(response, err)
		return
	}
	defer tx.Rollback()

	var sprintID *string
	if !input.Backlog {
		sprintID = &current.ID
	}
	item, err := readTask(tx.QueryRowContext(ctx, `
		INSERT INTO occupation_tasks (id, title, description, status, sprint_id)
		VALUES ($1, $2, $3, 'todo', $4) RETURNING `+taskColumns,
		id, title, input.Description, sprintID))
	if err == nil {
		err = tx.Commit()
	}
	if err != nil {
		databaseProblem(response, err)
		return
	}

	jsonResponse(response, http.StatusCreated, item)
}

func (w *workspace) editTask(response http.ResponseWriter, request *http.Request, _ profile) {
	var input struct {
		Title       *string `json:"title"`
		Description *string `json:"description"`
		Status      *string `json:"status"`
		Backlog     *bool   `json:"backlog"`
	}
	if !readJSON(response, request, &input) {
		return
	}
	if input.Title != nil {
		title := strings.TrimSpace(*input.Title)
		input.Title = &title
	}
	if input.Title == nil && input.Description == nil && input.Status == nil && input.Backlog == nil {
		problem(response, http.StatusBadRequest, "Specify at least one task change.")
		return
	}
	if (input.Title != nil && !validText(*input.Title, 1, 200)) ||
		(input.Description != nil && !validDescription(*input.Description)) ||
		(input.Status != nil && !validTaskStatus(*input.Status)) {
		problem(response, http.StatusBadRequest, "Enter a valid title, description, or status.")
		return
	}

	ctx := request.Context()
	tx, current, err := w.beginTaskWork(ctx)
	if err != nil {
		databaseProblem(response, err)
		return
	}
	defer tx.Rollback()

	item, err := readTask(tx.QueryRowContext(ctx, `
		UPDATE occupation_tasks
		SET title = COALESCE($1, title), description = COALESCE($2, description),
			status = COALESCE($3, status), updated_at = now(),
			sprint_id = CASE WHEN $4::boolean IS NULL THEN sprint_id
				WHEN $4 THEN NULL ELSE $5 END
		WHERE id = $6 AND (sprint_id IS NULL OR sprint_id = $5)
		RETURNING `+taskColumns, input.Title, input.Description, input.Status, input.Backlog, current.ID, request.PathValue("id")))
	if errors.Is(err, sql.ErrNoRows) {
		problem(response, http.StatusNotFound, "This task is no longer in the current sprint or backlog.")
		return
	}
	if err == nil {
		err = tx.Commit()
	}
	if err != nil {
		databaseProblem(response, err)
		return
	}

	jsonResponse(response, http.StatusOK, item)
}
