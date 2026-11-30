package main

import (
	"context"
	"database/sql"
	"encoding/hex"
	"errors"
	"net/http"
	"strings"
)

var errUnknownRole = errors.New("unknown workspace role")

func (w *workspace) assignDeviceRoles(response http.ResponseWriter, request *http.Request) {
	var input struct {
		RoleIDs []string `json:"roleIds"`
	}
	if !readJSON(response, request, &input) {
		return
	}
	if !validRoleIDs(input.RoleIDs) {
		problem(response, http.StatusBadRequest, "Choose valid workspace roles.")
		return
	}

	updated, err := w.replaceDeviceRoles(request.Context(), request.PathValue("id"), input.RoleIDs)
	switch {
	case errors.Is(err, sql.ErrNoRows):
		problem(response, http.StatusNotFound, "This installation does not exist.")
	case errors.Is(err, errUnknownRole):
		problem(response, http.StatusBadRequest, "One or more selected roles no longer exist.")
	case err != nil:
		databaseProblem(response, err)
	default:
		jsonResponse(response, http.StatusOK, updated)
	}
}

func validRoleIDs(ids []string) bool {
	if ids == nil {
		return false
	}
	seen := make(map[string]bool, len(ids))
	for _, id := range ids {
		if id != legacyDeveloperRole {
			if _, err := hex.DecodeString(id); err != nil || len(id) != 32 || id != strings.ToLower(id) {
				return false
			}
		}
		if seen[id] {
			return false
		}
		seen[id] = true
	}

	return true
}

func (w *workspace) replaceDeviceRoles(ctx context.Context, deviceID string, ids []string) (profile, error) {
	tx, err := w.db.BeginTx(ctx, nil)
	if err != nil {
		return profile{}, err
	}
	defer tx.Rollback()

	// Serialize edits to one device with the legacy grant and username endpoint.
	var lockedID string
	if err := tx.QueryRowContext(ctx, "SELECT id FROM occupation_devices WHERE id=$1 FOR UPDATE", deviceID).Scan(&lockedID); err != nil {
		return profile{}, err
	}
	if _, err := tx.ExecContext(ctx, "DELETE FROM occupation_device_roles WHERE device_id=$1", lockedID); err != nil {
		return profile{}, err
	}
	result, err := tx.ExecContext(ctx, `INSERT INTO occupation_device_roles (device_id, role_id)
		SELECT $1,id FROM occupation_roles WHERE id=ANY($2::text[])`, lockedID, ids)
	if err != nil {
		return profile{}, err
	}
	count, err := result.RowsAffected()
	if err != nil {
		return profile{}, err
	}
	if count != int64(len(ids)) {
		return profile{}, errUnknownRole
	}

	// Keep the old column in sync with the built-in assignment for legacy server readers.
	updated, err := readProfile(tx.QueryRowContext(ctx, `UPDATE occupation_devices SET is_developer=EXISTS
		(SELECT 1 FROM occupation_device_roles WHERE device_id=$1 AND role_id=$2)
		WHERE id=$1 RETURNING `+profileWithRolesColumns, lockedID, legacyDeveloperRole))
	if err != nil {
		return profile{}, err
	}

	return updated, tx.Commit()
}

func (w *workspace) editDeviceUsername(ctx context.Context, id string, username *string, legacyGrant *bool) (profile, error) {
	const rename = "UPDATE occupation_devices SET username=COALESCE($1,username) WHERE id=$2 RETURNING "
	if legacyGrant == nil {
		return readProfile(w.db.QueryRowContext(ctx, rename+profileWithRolesColumns, username, id))
	}

	tx, err := w.db.BeginTx(ctx, nil)
	if err != nil {
		return profile{}, err
	}
	defer tx.Rollback()

	var lockedID string
	if err := tx.QueryRowContext(ctx, `UPDATE occupation_devices SET username=COALESCE($1,username),is_developer=$2
		WHERE id=$3 RETURNING id`, username, *legacyGrant, id).Scan(&lockedID); err != nil {
		return profile{}, err
	}
	if *legacyGrant {
		_, err = tx.ExecContext(ctx, `INSERT INTO occupation_device_roles (device_id, role_id)
			VALUES ($1,$2) ON CONFLICT DO NOTHING`, lockedID, legacyDeveloperRole)
	} else {
		_, err = tx.ExecContext(ctx, "DELETE FROM occupation_device_roles WHERE device_id=$1 AND role_id=$2", lockedID, legacyDeveloperRole)
	}
	if err != nil {
		return profile{}, err
	}

	updated, err := readProfile(tx.QueryRowContext(ctx, "SELECT "+profileWithRolesColumns+" FROM occupation_devices WHERE id=$1", lockedID))
	if err != nil {
		return profile{}, err
	}

	return updated, tx.Commit()
}
