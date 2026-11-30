package main

import (
	"os"
	"path/filepath"
	"testing"
)

func TestDeveloperConfiguration(t *testing.T) {
	defaults, err := readDeveloperConfig("")
	if err != nil || defaults.AzureURL != defaultAzurePortal || len(defaults.Shells) != 0 {
		t.Fatalf("an unconfigured server must expose only the default Azure link: %+v, %v", defaults, err)
	}

	for _, fixture := range []struct {
		name  string
		input string
	}{
		{"external Azure link", `{"azureUrl":"https://portal.azure.com.example.org/"}`},
		{"Azure link with credentials", `{"azureUrl":"https://user@portal.azure.com/"}`},
		{"relative SSH configuration", `{"sshConfig":"ssh.conf","shells":[{"id":"stage","label":"Staging","alias":"stage"}]}`},
		{"trailing settings", `{} {}`},
		{"unexpected settings", `{"password":"fixture"}`},
	} {
		t.Run(fixture.name, func(t *testing.T) {
			path := filepath.Join(t.TempDir(), "developer.json")
			if err := os.WriteFile(path, []byte(fixture.input), 0600); err != nil {
				t.Fatal(err)
			}

			if _, err := readDeveloperConfig(path); err == nil {
				t.Fatal("invalid developer settings were accepted")
			}
		})
	}
}
