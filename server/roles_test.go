package main

import (
	"context"
	"encoding/json"
	"fmt"
	"net/http"
	"slices"
	"strings"
	"testing"
)

func TestManageWorkspaceRoles(t *testing.T) {
	api := managedRoomTestServer(t, true)
	admin := api.enroll(t, "Administrator", true)
	member := api.enroll(t, "Member", false)
	rolesPath := "devices/" + member.ID + "/roles"
	const roleDraft = `{"name":"  Documentation  ","permissions":{"editor":true}}`

	var roles []workspaceRole
	api.member(t, "GET", "roles", admin, "", http.StatusOK, &roles)
	if len(roles) != 1 || !roles[0].BuiltIn || roles[0].Permissions != (rolePermissions{true, true, true}) {
		t.Fatalf("unexpected initial role catalog: %+v", roles)
	}
	api.member(t, "GET", "roles", member, "", http.StatusForbidden, nil)
	api.member(t, "POST", "roles", member, roleDraft, http.StatusForbidden, nil)
	api.member(t, "PATCH", "roles/developer", admin, roleDraft, http.StatusForbidden, nil)
	api.member(t, "POST", "roles", admin, `{"name":"Invalid","permissions":{"admin":true}}`, http.StatusBadRequest, nil)
	api.member(t, "POST", "roles", admin, `{"name":"Missing permissions"}`, http.StatusBadRequest, nil)

	var docRole workspaceRole
	api.member(t, "POST", "roles", admin, roleDraft, http.StatusCreated, &docRole)
	if docRole.Name != "Documentation" || docRole.BuiltIn || docRole.Permissions != (rolePermissions{Editor: true}) {
		t.Fatalf("unexpected saved role: %+v", docRole)
	}
	api.member(t, "POST", "roles", admin, strings.ToLower(roleDraft), http.StatusConflict, nil)
	api.member(t, "PATCH", "roles/"+docRole.ID, member, roleDraft, http.StatusForbidden, nil)
	api.member(t, "PATCH", rolesPath, member, `{"roleIds":["developer"]}`, http.StatusForbidden, nil)
	api.member(t, "PATCH", rolesPath, admin, `{"roleIds":null}`, http.StatusBadRequest, nil)
	api.member(t, "PATCH", rolesPath, admin, `{"roleIds":["developer","developer"]}`, http.StatusBadRequest, nil)
	api.member(t, "PATCH", rolesPath, admin, `{"roleIds":["developer"],"isAdmin":true}`, http.StatusBadRequest, nil)

	var current profile
	api.member(t, "PATCH", rolesPath, admin, assignmentBody(docRole.ID), http.StatusOK, &current)
	assertRoleProfile(t, current, member, false, rolePermissions{}, docRole.ID)
	api.member(t, "GET", "dev/resources", member, "", http.StatusForbidden, nil)
	api.member(t, "POST", "devices/"+member.ID+"/approve", admin, "", http.StatusOK, &current)
	assertRoleProfile(t, current, member, true, rolePermissions{Editor: true}, docRole.ID)
	api.member(t, "PATCH", rolesPath, admin, assignmentBody(strings.Repeat("0", 32)), http.StatusBadRequest, nil)
	api.member(t, "POST", "presence", member, `{"afk":true}`, http.StatusOK, &current)
	assertRoleProfile(t, current, member, true, rolePermissions{Editor: true}, docRole.ID)

	var otherProfiles []profile
	api.member(t, "GET", "devices", admin, "", http.StatusOK, &otherProfiles)
	if len(otherProfiles) != 2 {
		t.Fatalf("missing devices: %+v", otherProfiles)
	}
	for _, device := range otherProfiles {
		if device.ID == member.ID {
			assertRoleProfile(t, device, member, true, rolePermissions{Editor: true}, docRole.ID)
		}
	}
	var directory struct{ Lobby []map[string]any }
	api.member(t, "GET", "directory", admin, "", http.StatusOK, &directory)
	for _, person := range directory.Lobby {
		if person["roleIds"] != nil || person["permissions"] != nil {
			t.Fatalf("Calls directory exposed device grants: %+v", person)
		}
	}

	api.member(t, "PATCH", "devices/"+admin.ID+"/roles", admin, assignmentBody(docRole.ID), http.StatusOK, &current)
	assertRoleProfile(t, current, admin, true, rolePermissions{Editor: true}, docRole.ID)
	api.member(t, "PATCH", "devices/"+admin.ID+"/roles", admin, assignmentBody(), http.StatusOK, &current)
	assertRoleProfile(t, current, admin, true, rolePermissions{})
	api.member(t, "GET", "roles", admin, "", http.StatusOK, &roles)
}

func TestIndependentDeveloperPermissions(t *testing.T) {
	api := managedRoomTestServer(t)
	api.service.developer = developerConfig{Shells: []shellTarget{{ID: "fixture-shell", Label: "Fixture shell", Alias: "fixture"}}}
	admin := api.enroll(t, "Administrator", true)
	member := api.enroll(t, "Member", false)
	devicePath := "devices/" + member.ID
	var cloud, shell workspaceRole
	api.member(t, "POST", "roles", admin, `{"name":"Cloud tools","permissions":{"cloud":true}}`, http.StatusCreated, &cloud)
	api.member(t, "POST", "roles", admin, `{"name":"Shell tools","permissions":{"devOps":true}}`, http.StatusCreated, &shell)

	var current profile
	resources := new(struct {
		AzureURL string
		Shells   []struct{ ID string }
	})
	api.member(t, "PATCH", devicePath+"/roles", admin, assignmentBody(cloud.ID), http.StatusOK, &current)
	assertRoleProfile(t, current, member, true, rolePermissions{Cloud: true}, cloud.ID)
	api.member(t, "GET", "dev/resources", member, "", http.StatusOK, resources)
	if resources.AzureURL != defaultAzurePortal || len(resources.Shells) != 0 {
		t.Fatalf("Cloud-only resource list is incorrect: %+v", *resources)
	}
	api.member(t, "GET", "dev/shell/fixture-shell", member, "", http.StatusForbidden, nil)

	api.member(t, "PATCH", devicePath+"/roles", admin, assignmentBody(shell.ID), http.StatusOK, &current)
	assertRoleProfile(t, current, member, true, rolePermissions{DevOps: true}, shell.ID)
	api.member(t, "GET", "dev/resources", member, "", http.StatusOK, resources)
	if resources.AzureURL != "" || len(resources.Shells) != 1 || resources.Shells[0].ID != "fixture-shell" {
		t.Fatalf("DevOps-only resource list is incorrect: %+v", *resources)
	}
	api.member(t, "GET", "dev/shell/unknown", member, "", http.StatusNotFound, nil)
	api.member(t, "PATCH", devicePath+"/roles", admin, assignmentBody(cloud.ID, shell.ID), http.StatusOK, &current)
	assertRoleProfile(t, current, member, true, rolePermissions{DevOps: true, Cloud: true}, cloud.ID, shell.ID)

	api.member(t, "PATCH", "roles/"+shell.ID, admin, `{"name":"Editor only","permissions":{"editor":true}}`, http.StatusOK, nil)
	api.member(t, "GET", "me", member, "", http.StatusOK, &current)
	assertRoleProfile(t, current, member, true, rolePermissions{Editor: true, Cloud: true}, cloud.ID, shell.ID)
	api.member(t, "GET", "dev/shell/fixture-shell", member, "", http.StatusForbidden, nil)

	api.member(t, "PATCH", devicePath, admin, `{"username":"new-member","isDeveloper":true}`, http.StatusOK, &current)
	assertRoleProfile(t, current, member, true, rolePermissions{true, true, true}, cloud.ID, shell.ID, legacyDeveloperRole)
	if current.Username != "new-member" {
		t.Fatalf("legacy username change was not saved: %s", current.Username)
	}
	api.member(t, "PATCH", devicePath, admin, `{"isDeveloper":false}`, http.StatusOK, &current)
	assertRoleProfile(t, current, member, true, rolePermissions{Editor: true, Cloud: true}, cloud.ID, shell.ID)
}

func TestLegacyDeveloperMigration(t *testing.T) {
	api := managedRoomTestServer(t)
	admin := api.enroll(t, "Administrator", true)
	member := api.enroll(t, "Legacy", false)
	db := api.service.db
	ctx := context.Background()
	if _, err := db.ExecContext(ctx, "DROP TABLE occupation_device_roles, occupation_roles"); err != nil {
		t.Fatal(err)
	}
	if _, err := db.ExecContext(ctx, "UPDATE occupation_devices SET is_developer=true WHERE id=$1", member.ID); err != nil {
		t.Fatal(err)
	}
	if _, err := db.ExecContext(ctx, schema); err != nil {
		t.Fatal(err)
	}

	var current profile
	api.member(t, "GET", "me", member, "", http.StatusOK, &current)
	assertRoleProfile(t, current, member, true, rolePermissions{true, true, true}, legacyDeveloperRole)
	api.member(t, "PATCH", "devices/"+member.ID+"/roles", admin, assignmentBody(), http.StatusOK, &current)
	assertRoleProfile(t, current, member, true, rolePermissions{})
	if _, err := db.ExecContext(ctx, "UPDATE occupation_devices SET is_developer=true WHERE id=$1", member.ID); err != nil {
		t.Fatal(err)
	}
	if _, err := db.ExecContext(ctx, schema); err != nil {
		t.Fatal(err)
	}
	api.member(t, "GET", "me", member, "", http.StatusOK, &current)
	assertRoleProfile(t, current, member, true, rolePermissions{})
}

func assignmentBody(ids ...string) string {
	encoded, _ := json.Marshal(append([]string{}, ids...))

	return fmt.Sprintf(`{"roleIds":%s}`, encoded)
}

func assertRoleProfile(t *testing.T, got profile, original managedTestUser, approved bool, permissions rolePermissions, ids ...string) {
	t.Helper()
	slices.Sort(ids)
	if got.ID != original.ID || got.IsAdmin != original.IsAdmin || got.Approved != approved ||
		got.ProfileRoleGrants == nil || got.RoleIDs == nil || !slices.Equal(got.RoleIDs, ids) || got.Permissions != permissions ||
		got.IsDeveloper != (permissions == (rolePermissions{true, true, true})) {
		t.Fatalf("profile %+v grants %+v; expected rights %+v and roles %v", got, got.ProfileRoleGrants, permissions, ids)
	}
}
