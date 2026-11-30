package main

import (
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestNativeInstallerDownload(t *testing.T) {
	releases := t.TempDir()
	const payload = "native MSI fixture"
	const release = "occupation-1.4.2.msi"
	for _, name := range []string{nativeInstaller, release, "occupation-installer.exe", "private.msi"} {
		if err := os.WriteFile(filepath.Join(releases, name), []byte(payload), 0600); err != nil {
			t.Fatal(err)
		}
	}

	mux := http.NewServeMux()
	registerSite(mux, releases)
	downloadPath := "/downloads/" + nativeInstaller

	page := httptest.NewRecorder()
	mux.ServeHTTP(page, httptest.NewRequest(http.MethodGet, "/", nil))
	if page.Code != http.StatusOK || !strings.Contains(page.Body.String(), `href="/downloads/`+release+`" download`) {
		t.Fatalf("homepage does not link to the native installer: status %d", page.Code)
	}

	for _, method := range []string{http.MethodGet, http.MethodHead} {
		response := httptest.NewRecorder()
		mux.ServeHTTP(response, httptest.NewRequest(method, downloadPath, nil))
		if response.Code != http.StatusOK ||
			response.Header().Get("Content-Disposition") != "attachment; filename="+nativeInstaller ||
			response.Header().Get("Content-Type") != "application/octet-stream" ||
			response.Header().Get("Cache-Control") != "no-cache" {
			t.Fatalf("%s installer: status %d, headers %v", method, response.Code, response.Header())
		}
		want := payload
		if method == http.MethodHead {
			want = ""
		}
		if response.Body.String() != want {
			t.Fatalf("%s installer: got body %q, want %q", method, response.Body.String(), want)
		}
	}

	versioned := httptest.NewRecorder()
	mux.ServeHTTP(versioned, httptest.NewRequest(http.MethodGet, "/downloads/"+release, nil))
	if versioned.Code != http.StatusOK || versioned.Body.String() != payload ||
		versioned.Header().Get("Content-Type") != "application/octet-stream" ||
		!strings.Contains(versioned.Header().Get("Cache-Control"), "immutable") {
		t.Fatalf("versioned installer: status %d, headers %v", versioned.Code, versioned.Header())
	}

	for path, kind := range map[string]string{"/screenshots.js": "application/javascript; charset=utf-8",
		"/screenshots/board.webp": "image/webp", "/screenshots/reports.webp": "image/webp",
		"/screenshots/journal.webp": "image/webp", "/screenshots/reminders.webp": "image/webp"} {
		response := httptest.NewRecorder()
		mux.ServeHTTP(response, httptest.NewRequest(http.MethodGet, path, nil))
		if response.Code != http.StatusOK || response.Body.Len() == 0 || response.Header().Get("Content-Type") != kind {
			t.Fatalf("gallery asset %s: status %d, headers %v", path, response.Code, response.Header())
		}
	}

	for name, want := range map[string]int{"occupation-installer.exe": http.StatusOK, "private.msi": http.StatusNotFound} {
		response := httptest.NewRecorder()
		mux.ServeHTTP(response, httptest.NewRequest(http.MethodGet, "/downloads/"+name, nil))
		if response.Code != want {
			t.Fatalf("%s: got status %d, want %d", name, response.Code, want)
		}
	}
}
