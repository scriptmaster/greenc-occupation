package main

import (
	"context"
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"database/sql"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"math/big"
	"net/http"
	"net/mail"
	"strings"
	"time"
	"unicode"
	"unicode/utf8"

	"github.com/jackc/pgx/v5/pgconn"
)

const profileColumns = "id, username, display_name, email, is_admin, approved, last_seen, is_developer, afk"

const profileWithRolesColumns = profileColumns + `,
	(SELECT jsonb_build_object(
		'roleIds', COALESCE(jsonb_agg(role.id ORDER BY role.id), '[]'::jsonb),
		'permissions', jsonb_build_object(
			'editor', COALESCE(bool_or(role.editor), false),
			'devOps', COALESCE(bool_or(role.devops), false),
			'cloud', COALESCE(bool_or(role.cloud), false)))
	 FROM occupation_device_roles assignment
	 JOIN occupation_roles role ON role.id = assignment.role_id
	 WHERE assignment.device_id = occupation_devices.id)`

type profile struct {
	ID          string    `json:"id"`
	Username    string    `json:"username"`
	DisplayName string    `json:"displayName"`
	Email       string    `json:"email"`
	IsAdmin     bool      `json:"isAdmin"`
	Approved    bool      `json:"approved"`
	IsDeveloper bool      `json:"isDeveloper"`
	AFK         bool      `json:"afk"`
	LastSeen    time.Time `json:"lastSeen"`
	*ProfileRoleGrants
}

type rowScanner interface{ Scan(...any) error }

func readProfile(row rowScanner) (profile, error) {
	var user profile
	var encodedGrants []byte
	err := row.Scan(&user.ID, &user.Username, &user.DisplayName, &user.Email, &user.IsAdmin, &user.Approved,
		&user.LastSeen, &user.IsDeveloper, &user.AFK, &encodedGrants)
	if err != nil || encodedGrants == nil {
		return user, err
	}

	grants := new(ProfileRoleGrants)
	if err := json.Unmarshal(encodedGrants, grants); err != nil {
		return profile{}, err
	}
	if !user.Approved {
		grants.Permissions = rolePermissions{}
	}

	user.ProfileRoleGrants = grants
	user.IsDeveloper = grants.Permissions == (rolePermissions{Editor: true, DevOps: true, Cloud: true})

	return user, nil
}

func tokenDigest(token string) ([]byte, bool) {
	if len(token) != 43 {
		return nil, false
	}
	bytes, err := base64.RawURLEncoding.Strict().DecodeString(token)
	if err != nil || len(bytes) != 32 {
		return nil, false
	}
	digest := sha256.Sum256(bytes)
	return digest[:], true
}

func (w *workspace) authenticate(ctx context.Context, token string) (profile, error) {
	digest, valid := tokenDigest(token)
	if !valid {
		return profile{}, sql.ErrNoRows
	}
	return readProfile(w.db.QueryRowContext(ctx, "SELECT "+profileWithRolesColumns+" FROM occupation_devices WHERE token_digest=$1", digest))
}

func createID() (string, error) {
	var bytes [16]byte
	_, err := rand.Read(bytes[:])
	return hex.EncodeToString(bytes[:]), err
}

var adverbs = []string{"brightly", "calmly", "cheerfully", "closely", "eagerly", "evenly", "gently", "gladly",
	"lightly", "lively", "merrily", "neatly", "nimbly", "openly", "patiently", "quietly", "rapidly", "readily",
	"sharply", "softly", "steadily", "swiftly", "warmly", "wisely"}
var animals = []string{"alpaca", "badger", "beaver", "bison", "crane", "dingo", "dolphin", "egret", "falcon",
	"finch", "fox", "gecko", "heron", "ibis", "kestrel", "koala", "lark", "lynx", "marten", "orca", "osprey",
	"otter", "owl", "panda", "puffin", "quail", "raven", "robin", "seal", "swift", "tiger", "wren", "yak"}

func randomName() (string, error) {
	draw, err := rand.Int(rand.Reader, big.NewInt(int64(len(adverbs)*len(animals)*1000)))
	if err != nil {
		return "", err
	}
	number := int(draw.Int64())
	return fmt.Sprintf("%s-%s-%03d", adverbs[number/1000/len(animals)],
		animals[number/1000%len(animals)], number%1000), nil
}

func validText(value string, min, max int) bool {
	n := utf8.RuneCountInString(value)
	return n >= min && n <= max && !strings.ContainsFunc(value, unicode.IsControl)
}

func validUsername(name string) bool {
	return len(name) >= 3 && len(name) <= 48 && !strings.ContainsFunc(name, func(r rune) bool {
		return !(r >= 'a' && r <= 'z' || r >= '0' && r <= '9' || r == '-')
	}) && !strings.HasPrefix(name, "-") && !strings.HasSuffix(name, "-")
}

func validEmail(value string) bool {
	if value == "" {
		return true
	}
	address, err := mail.ParseAddress(value)
	return err == nil && len(value) <= 254 && validText(value, 3, 254) && address.Address == value
}

func validMAC(value string) bool {
	if value == "" {
		return true
	}
	_, err := hex.DecodeString(value)
	return len(value) == 12 && err == nil
}

func (w *workspace) enroll(response http.ResponseWriter, request *http.Request) {
	var input struct {
		Token       string `json:"token"`
		DeviceName  string `json:"deviceName"`
		WindowsUser string `json:"windowsUser"`
		MAC         string `json:"macAddress"`
	}
	if !readJSON(response, request, &input) {
		return
	}

	digest, valid := tokenDigest(input.Token)
	if !valid || !validText(input.DeviceName, 1, 128) ||
		!validText(input.WindowsUser, 1, 128) || !validMAC(input.MAC) {
		problem(response, http.StatusBadRequest, "Installation details were invalid.")
		return
	}
	ctx := request.Context()
	tx, err := w.db.BeginTx(ctx, nil)
	if err != nil {
		databaseProblem(response, err)
		return
	}
	defer tx.Rollback()
	if _, err := tx.ExecContext(ctx, "SELECT pg_advisory_xact_lock(80657102)"); err != nil {
		databaseProblem(response, err)
		return
	}

	user, err := readProfile(tx.QueryRowContext(ctx, "SELECT "+profileWithRolesColumns+" FROM occupation_devices WHERE token_digest=$1", digest))
	if err == nil {
		jsonResponse(response, http.StatusOK, user)
		return
	}
	if !errors.Is(err, sql.ErrNoRows) {
		databaseProblem(response, err)
		return
	}

	var first bool
	if err := tx.QueryRowContext(ctx, "SELECT NOT EXISTS (SELECT 1 FROM occupation_devices)").Scan(&first); err != nil {
		databaseProblem(response, err)
		return
	}
	if first && w.bootstrap != "" &&
		subtle.ConstantTimeCompare([]byte(request.Header.Get("X-Occupation-Bootstrap")), []byte(w.bootstrap)) != 1 {
		problem(response, http.StatusForbidden, "The administrator needs to enroll the first installation.")
		return
	}
	id, err := createID()
	if err != nil {
		databaseProblem(response, err)
		return
	}

	user, err = registerDevice(ctx, tx, id, digest, input.DeviceName, input.WindowsUser, strings.ToLower(input.MAC), first,
		first || !w.requireApproval)
	if err == nil {
		err = tx.Commit()
	}
	if err != nil {
		databaseProblem(response, err)
		return
	}
	jsonResponse(response, http.StatusCreated, user)
}

func registerDevice(ctx context.Context, tx *sql.Tx, id string, digest []byte, device, user, mac string,
	first, approved bool) (profile, error) {
	const add = "INSERT INTO occupation_devices (id, token_digest, username, display_name, device_name, windows_user, mac_address, is_admin, approved)" +
		" VALUES ($1,$2,$3,$3,$4,$5,$6,$7,$8) ON CONFLICT (username) DO NOTHING RETURNING " + profileWithRolesColumns
	for attempt := 0; attempt < 10; attempt++ {
		name, err := randomName()
		if err != nil {
			return profile{}, err
		}
		member, err := readProfile(tx.QueryRowContext(ctx, add, id, digest, name, device, user, mac, first, approved))
		if !errors.Is(err, sql.ErrNoRows) {
			return member, err
		}
	}
	return profile{}, errors.New("could not allocate public username")
}

func (w *workspace) getProfile(response http.ResponseWriter, _ *http.Request, user profile) {
	jsonResponse(response, http.StatusOK, user)
}

func (w *workspace) editProfile(response http.ResponseWriter, request *http.Request, user profile) {
	var input struct {
		DisplayName *string `json:"displayName"`
		Email       *string `json:"email"`
	}
	if !readJSON(response, request, &input) {
		return
	}
	if input.DisplayName != nil {
		user.DisplayName = strings.TrimSpace(*input.DisplayName)
	}
	if input.Email != nil {
		user.Email = strings.ToLower(strings.TrimSpace(*input.Email))
	}
	if !validText(user.DisplayName, 1, 64) || !validEmail(user.Email) {
		problem(response, http.StatusBadRequest, "Enter a display name up to 64 characters and an optional valid email address.")
		return
	}
	updated, err := readProfile(w.db.QueryRowContext(request.Context(),
		"UPDATE occupation_devices SET display_name=$1, email=$2 WHERE id=$3 RETURNING "+profileWithRolesColumns,
		user.DisplayName, user.Email, user.ID))
	if err != nil {
		databaseProblem(response, err)
		return
	}
	jsonResponse(response, http.StatusOK, updated)
}

func (w *workspace) listDevices(response http.ResponseWriter, request *http.Request, user profile) {
	if !user.IsAdmin {
		problem(response, http.StatusForbidden, "This action requires an administrator.")
		return
	}
	rows, err := w.db.QueryContext(request.Context(), "SELECT "+profileWithRolesColumns+" FROM occupation_devices ORDER BY approved, created_at LIMIT 1000")
	if err != nil {
		databaseProblem(response, err)
		return
	}
	users, err := collectProfiles(rows)
	if err != nil {
		databaseProblem(response, err)
		return
	}
	jsonResponse(response, http.StatusOK, users)
}

func collectProfiles(rows *sql.Rows) ([]profile, error) {
	defer rows.Close()
	users := make([]profile, 0)
	for rows.Next() {
		user, err := readProfile(rows)
		if err != nil {
			return nil, err
		}
		users = append(users, user)
	}
	return users, rows.Err()
}

func (w *workspace) renameDevice(response http.ResponseWriter, request *http.Request, user profile) {
	if !user.IsAdmin {
		problem(response, http.StatusForbidden, "This action requires an administrator.")
		return
	}
	var input struct {
		Username    *string `json:"username"`
		IsDeveloper *bool   `json:"isDeveloper"`
	}
	if !readJSON(response, request, &input) {
		return
	}
	if input.Username != nil {
		name := strings.ToLower(strings.TrimSpace(*input.Username))
		if !validUsername(name) {
			problem(response, http.StatusBadRequest, "Use 3–48 lowercase letters, numbers, or hyphens.")
			return
		}
		input.Username = &name
	}
	updated, err := w.editDeviceUsername(request.Context(), request.PathValue("id"), input.Username, input.IsDeveloper)
	var pgErr *pgconn.PgError
	switch {
	case errors.Is(err, sql.ErrNoRows):
		problem(response, http.StatusNotFound, "This installation does not exist.")
	case errors.As(err, &pgErr) && pgErr.Code == "23505":
		problem(response, http.StatusConflict, "This username is already in use.")
	case err != nil:
		databaseProblem(response, err)
	default:
		jsonResponse(response, http.StatusOK, updated)
	}
}

func (w *workspace) presence(response http.ResponseWriter, request *http.Request, user profile) {
	var input struct {
		AFK *bool `json:"afk"`
	}
	if request.ContentLength != 0 && !readJSON(response, request, &input) {
		return
	}
	user, err := readProfile(w.db.QueryRowContext(request.Context(),
		"UPDATE occupation_devices SET last_seen=now(), afk=COALESCE($1,afk) WHERE id=$2 RETURNING "+profileWithRolesColumns,
		input.AFK, user.ID))
	if err != nil {
		databaseProblem(response, err)
		return
	}
	jsonResponse(response, http.StatusOK, user)
}

func (w *workspace) approveDevice(response http.ResponseWriter, request *http.Request, user profile) {
	if !user.IsAdmin {
		problem(response, http.StatusForbidden, "Only the administrator can approve devices.")
		return
	}
	updated, err := readProfile(w.db.QueryRowContext(request.Context(),
		"UPDATE occupation_devices SET approved=true WHERE id=$1 RETURNING "+profileWithRolesColumns, request.PathValue("id")))
	if errors.Is(err, sql.ErrNoRows) {
		problem(response, http.StatusNotFound, "This installation does not exist.")
		return
	}
	if err != nil {
		databaseProblem(response, err)
		return
	}
	jsonResponse(response, http.StatusOK, updated)
}
