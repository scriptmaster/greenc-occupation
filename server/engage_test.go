package main

import (
	"net/http"
	"slices"
	"testing"
)

func TestEngageChannels(t *testing.T) {
	api := managedRoomTestServer(t)
	admin := api.enroll(t, "Administrator", true)
	member := api.enroll(t, "Member", false)
	var listed struct {
		Channels []engageChannel `json:"channels"`
	}
	api.member(t, "GET", "engage", member, "", http.StatusOK, &listed)
	if len(listed.Channels) != 3 {
		t.Fatalf("expected three seeded Engage channels, got %+v", listed.Channels)
	}
	for index, id := range []string{"whatsapp", "linkedin", "instagram"} {
		channel := listed.Channels[index]
		if channel.ID != id || channel.Enabled || channel.URL == "" || len(channel.Domains) == 0 {
			t.Fatalf("expected %s to have a destination and start disabled, got %+v", id, channel)
		}
	}

	const path = "engage/whatsapp"
	api.member(t, "PATCH", path, member, `{"enabled":true}`, http.StatusForbidden, nil)
	var enabled engageChannel
	api.member(t, "PATCH", path, admin, `{
		"enabled":true,
		"url":"https://Web.Example.ORG/messages/",
		"domains":[" Example.ORG ","EXAMPLE.org","example.net"]
	}`, http.StatusOK, &enabled)
	if !enabled.Enabled || enabled.ID != "whatsapp" || enabled.URL != "https://Web.Example.ORG/messages/" ||
		!slices.Equal(enabled.Domains, []string{"example.org", "example.net"}) {
		t.Fatalf("activation and hostname normalization were not applied: %+v", enabled)
	}

	for _, rejected := range []struct {
		name string
		body string
	}{
		{"no dot boundary", `{"url":"https://NotExample.Org/messages/"}`},
		{"trailing labels", `{"url":"https://Web.Example.ORG.Example.com/messages/"}`},
		{"embedded credentials", `{"url":"https://example.net@web.example.org/messages/"}`},
		{"insecure scheme", `{"url":"http://web.example.org/messages/"}`},
		{"unexpected port", `{"url":"https://web.example.org:8443/messages/"}`},
		{"wildcard domain", `{"domains":["*.example.org"]}`},
		{"IP domain", `{"url":"https://127.0.0.1/","domains":["127.0.0.1"]}`},
		{"private domain", `{"url":"https://chat.INTERNAL/","domains":["chat.INTERNAL"]}`},
	} {
		t.Run(rejected.name, func(t *testing.T) {
			api.member(t, "PATCH", path, admin, rejected.body, http.StatusBadRequest, nil)
		})
	}

	api.member(t, "GET", "engage", member, "", http.StatusOK, &listed)
	persisted := listed.Channels[0]
	if !persisted.Enabled || persisted.URL != enabled.URL || !slices.Equal(persisted.Domains, enabled.Domains) {
		t.Fatalf("invalid updates changed the stored Engage configuration: %+v", persisted)
	}
	api.member(t, "PATCH", path, admin, `{"enabled":false}`, http.StatusOK, &persisted)
	if persisted.Enabled || persisted.URL != enabled.URL || !slices.Equal(persisted.Domains, enabled.Domains) {
		t.Fatalf("disabling the channel did not preserve its destination: %+v", persisted)
	}
}

func TestEngageDeveloperAndPresence(t *testing.T) {
	api := managedRoomTestServer(t)
	admin := api.enroll(t, "Administrator", true)
	member := api.enroll(t, "Member", false)
	device := "devices/" + member.ID
	var current profile
	api.member(t, "GET", "dev/resources", member, "", http.StatusForbidden, nil)
	api.member(t, "PATCH", device, member, `{"isDeveloper":true}`, http.StatusForbidden, nil)
	api.member(t, "PATCH", device, admin, `{"isDeveloper":true}`, http.StatusOK, &current)
	if !current.IsDeveloper || current.Username != member.Username {
		t.Fatalf("developer grant did not preserve the member's identity: %+v", current)
	}
	api.member(t, "GET", "dev/resources", member, "", http.StatusOK, nil)
	api.member(t, "PATCH", "engage/whatsapp", member, `{"enabled":true}`, http.StatusForbidden, nil)
	api.member(t, "PATCH", device, admin, `{"isDeveloper":false}`, http.StatusOK, &current)
	if current.IsDeveloper {
		t.Fatal("developer role was not revoked")
	}
	api.member(t, "GET", "dev/resources", member, "", http.StatusForbidden, nil)

	api.member(t, "POST", "presence", member, `{"afk":true}`, http.StatusOK, &current)
	if !current.AFK {
		t.Fatal("explicit AFK status was not applied")
	}
	api.member(t, "POST", "presence", member, "", http.StatusOK, &current)
	if !current.AFK {
		t.Fatal("bodyless legacy heartbeat cleared AFK status")
	}
	api.member(t, "POST", "presence", member, `{"afk":false}`, http.StatusOK, nil)
	api.member(t, "GET", "me", member, "", http.StatusOK, &current)
	if current.AFK {
		t.Fatal("explicit active status was not persisted")
	}
}
