package main

import (
	"embed"
	"net/http"
	"os"
	"path/filepath"
	"regexp"
)

//go:embed site
var siteAssets embed.FS

const nativeInstaller = "occupation-installer.msi"

var versionedInstaller = regexp.MustCompile(`^occupation-[0-9]+\.[0-9]+\.[0-9]+\.msi$`)

var releaseArchive = regexp.MustCompile(`^occupation-[0-9]+\.[0-9]+\.[0-9]+\.zip$`)

func registerSite(mux *http.ServeMux, releases string) {
	mux.HandleFunc("GET /{$}", sitePage("site/index.html", "text/html; charset=utf-8"))
	mux.HandleFunc("GET /occupation.css", sitePage("site/occupation.css", "text/css; charset=utf-8"))
	mux.HandleFunc("GET /security.html", sitePage("site/security.html", "text/html; charset=utf-8"))
	for _, name := range []string{"source", "defender"} {
		path := "/badges/" + name + ".png"
		mux.HandleFunc("GET "+path, sitePage("site"+path, "image/png"))
	}
	mux.HandleFunc("GET /screenshots.js", sitePage("site/screenshots.js", "application/javascript; charset=utf-8"))
	for _, name := range []string{"board", "reports", "journal", "reminders"} {
		path := "/screenshots/" + name + ".webp"
		mux.HandleFunc("GET "+path, sitePage("site"+path, "image/webp"))
	}
	mux.HandleFunc("GET /downloads/{file}", func(response http.ResponseWriter, request *http.Request) {
		name := request.PathValue("file")
		isArchive := releaseArchive.MatchString(name)
		if releases == "" || (name != nativeInstaller && name != "release.json" && name != "occupation-installer.exe" && !isArchive && !versionedInstaller.MatchString(name)) {
			http.NotFound(response, request)
			return
		}
		local := filepath.Join(releases, name)
		info, err := os.Stat(local)
		if err != nil || !info.Mode().IsRegular() {
			http.NotFound(response, request)
			return
		}
		response.Header().Set("X-Content-Type-Options", "nosniff")
		if name == "release.json" {
			response.Header().Set("Cache-Control", "no-cache")
			response.Header().Set("Content-Type", "application/json")
		} else {
			response.Header().Set("Content-Disposition", "attachment; filename="+name)
			if name == nativeInstaller || versionedInstaller.MatchString(name) {
				response.Header().Set("Content-Type", "application/octet-stream")
			}
			if name == nativeInstaller {
				response.Header().Set("Cache-Control", "no-cache")
			} else if isArchive || versionedInstaller.MatchString(name) {
				response.Header().Set("Cache-Control", "public, max-age=31536000, immutable")
			}
		}
		http.ServeFile(response, request, local)
	})
}

func sitePage(path, kind string) http.HandlerFunc {
	body, err := siteAssets.ReadFile(path)
	if err != nil {
		panic(err) // The site assets must be embedded in the server binary.
	}
	return func(response http.ResponseWriter, _ *http.Request) {
		response.Header().Set("X-Content-Type-Options", "nosniff")
		response.Header().Set("Content-Type", kind)
		response.Header().Set("Content-Security-Policy",
			"default-src 'self'; style-src 'self' https://css.msheriff.com; img-src 'self' data:; object-src 'none'; frame-ancestors 'none'; base-uri 'none'")
		_, _ = response.Write(body)
	}
}
