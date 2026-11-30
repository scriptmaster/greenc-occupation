package main

import (
	"database/sql"
	"errors"
	"net/http"
	"strings"

	"github.com/jackc/pgx/v5/pgconn"
)

const legacyDeveloperRole = "developer"
const roleColumns = "id, name, editor, devops, cloud"

type rolePermissions struct {
	Editor bool `json:"editor"`
	DevOps bool `json:"devOps"`
	Cloud  bool `json:"cloud"`
}

type ProfileRoleGrants struct {
	RoleIDs     []string        `json:"roleIds"`
	Permissions rolePermissions `json:"permissions"`
}

type workspaceRole struct {
	ID          string          `json:"id"`
	Name        string          `json:"name"`
	Permissions rolePermissions `json:"permissions"`
	BuiltIn     bool            `json:"builtIn"`
}

func (user profile) effectivePermissions() rolePermissions {
	if !user.Approved || user.ProfileRoleGrants == nil {
		return rolePermissions{}
	}

	return user.Permissions
}

func readRole(row rowScanner) (workspaceRole, error) {
	var role workspaceRole
	err := row.Scan(&role.ID, &role.Name, &role.Permissions.Editor, &role.Permissions.DevOps, &role.Permissions.Cloud)
	role.BuiltIn = role.ID == legacyDeveloperRole

	return role, err
}

func (w *workspace) listRoles(response http.ResponseWriter, request *http.Request) {
	rows, err := w.db.QueryContext(request.Context(), "SELECT "+roleColumns+" FROM occupation_roles ORDER BY lower(name), id")
	if err != nil {
		databaseProblem(response, err)
		return
	}
	defer rows.Close()

	roles := make([]workspaceRole, 0)
	for rows.Next() {
		role, err := readRole(rows)
		if err != nil {
			databaseProblem(response, err)
			return
		}

		roles = append(roles, role)
	}
	if err := rows.Err(); err != nil {
		databaseProblem(response, err)
		return
	}

	jsonResponse(response, http.StatusOK, roles)
}

func (w *workspace) saveRole(response http.ResponseWriter, request *http.Request) {
	var input struct {
		Name        string           `json:"name"`
		Permissions *rolePermissions `json:"permissions"`
	}
	if !readJSON(response, request, &input) {
		return
	}
	name := strings.TrimSpace(input.Name)
	if !validText(name, 1, 64) || input.Permissions == nil {
		problem(response, http.StatusBadRequest, "Enter a role name up to 64 characters and its permissions.")
		return
	}

	id, permissions := request.PathValue("id"), input.Permissions
	if id == legacyDeveloperRole {
		problem(response, http.StatusForbidden, "The built-in Developer role cannot be edited.")
		return
	}

	status := http.StatusOK
	statement := "UPDATE occupation_roles SET name=$2, editor=$3, devops=$4, cloud=$5 WHERE id=$1 RETURNING " + roleColumns
	if request.Method == http.MethodPost {
		var err error
		id, err = createID()
		if err != nil {
			databaseProblem(response, err)
			return
		}

		status = http.StatusCreated
		statement = "INSERT INTO occupation_roles (id, name, editor, devops, cloud) VALUES ($1,$2,$3,$4,$5) RETURNING " + roleColumns
	}

	role, err := readRole(w.db.QueryRowContext(request.Context(), statement, id, name, permissions.Editor, permissions.DevOps, permissions.Cloud))
	var duplicate *pgconn.PgError
	switch {
	case errors.Is(err, sql.ErrNoRows):
		problem(response, http.StatusNotFound, "This role no longer exists.")
	case errors.As(err, &duplicate) && duplicate.Code == "23505" && duplicate.ConstraintName == "occupation_roles_name":
		problem(response, http.StatusConflict, "This role name is already in use.")
	case err != nil:
		databaseProblem(response, err)
	default:
		jsonResponse(response, status, role)
	}
}
