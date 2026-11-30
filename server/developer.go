package main

import (
	"context"
	"encoding/json"
	"errors"
	"io"
	"net/http"
	"net/url"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"strings"
	"time"

	"github.com/gorilla/websocket"
)

const defaultAzurePortal = "https://portal.azure.com/"

type shellTarget struct {
	ID    string `json:"id"`
	Label string `json:"label"`
	Alias string `json:"alias"`
}

type developerConfig struct {
	AzureURL  string        `json:"azureUrl"`
	SSHConfig string        `json:"sshConfig"`
	Shells    []shellTarget `json:"shells"`
}

var shellName = regexp.MustCompile(`^[a-zA-Z0-9][a-zA-Z0-9_-]{0,47}$`)
var shellSlots = make(chan struct{}, 12)
var shellUpgrade = websocket.Upgrader{
	CheckOrigin:      func(request *http.Request) bool { return request.Header.Get("Origin") == "" },
	HandshakeTimeout: 5 * time.Second,
}

func readDeveloperConfig(path string) (developerConfig, error) {
	result := developerConfig{AzureURL: defaultAzurePortal}
	if path == "" {
		return result, nil
	}
	file, err := os.Open(path)
	if err != nil {
		return result, err
	}
	defer file.Close()
	input := json.NewDecoder(io.LimitReader(file, 32768))
	input.DisallowUnknownFields()
	if err := input.Decode(&result); err != nil {
		return result, err
	}
	if err := input.Decode(new(any)); err != io.EOF {
		return result, errors.New("unexpected data after developer settings")
	}
	azure, err := url.Parse(result.AzureURL)
	if err != nil || azure.Scheme != "https" || azure.Hostname() != "portal.azure.com" ||
		azure.User != nil || (azure.Port() != "" && azure.Port() != "443") {
		return result, errors.New("Azure link must use portal.azure.com")
	}
	if len(result.Shells) > 24 || len(result.Shells) > 0 && !filepath.IsAbs(result.SSHConfig) {
		return result, errors.New("configure a server-side SSH config file and up to 24 targets")
	}
	seen := make(map[string]bool)
	for _, target := range result.Shells {
		if !shellName.MatchString(target.ID) || !shellName.MatchString(target.Alias) ||
			!validText(strings.TrimSpace(target.Label), 1, 80) || seen[target.ID] {
			return result, errors.New("invalid SSH target")
		}
		seen[target.ID] = true
	}
	return result, nil
}

func (w *workspace) developerResources(response http.ResponseWriter, _ *http.Request, user profile) {
	permissions := user.effectivePermissions()
	if !permissions.DevOps && !permissions.Cloud {
		problem(response, http.StatusForbidden, "DevOps or Cloud access is required.")
		return
	}

	type resource struct {
		ID    string `json:"id"`
		Label string `json:"label"`
	}
	shells := make([]resource, 0, len(w.developer.Shells))
	if permissions.DevOps {
		for _, target := range w.developer.Shells {
			shells = append(shells, resource{target.ID, target.Label})
		}
	}
	var azure string
	if permissions.Cloud {
		azure = w.developer.AzureURL
		if azure == "" {
			azure = defaultAzurePortal
		}
	}

	jsonResponse(response, http.StatusOK, struct {
		AzureURL string     `json:"azureUrl"`
		Shells   []resource `json:"shells"`
	}{azure, shells})
}

func (w *workspace) developerShell(response http.ResponseWriter, request *http.Request, user profile) {
	if !user.effectivePermissions().DevOps {
		problem(response, http.StatusForbidden, "DevOps access is required.")
		return
	}

	var match *shellTarget
	for index := range w.developer.Shells {
		if w.developer.Shells[index].ID == request.PathValue("id") {
			match = &w.developer.Shells[index]
			break
		}
	}
	if match == nil {
		problem(response, http.StatusNotFound, "This shell is unavailable.")
		return
	}
	select {
	case shellSlots <- struct{}{}:
		defer func() { <-shellSlots }()
	default:
		problem(response, http.StatusServiceUnavailable, "All shell sessions are in use.")
		return
	}

	socket, err := shellUpgrade.Upgrade(response, request, nil)
	if err != nil {
		return
	}
	defer socket.Close()
	socket.SetReadLimit(8192)
	ctx, cancel := context.WithTimeout(request.Context(), time.Hour)
	defer cancel()
	token := strings.TrimPrefix(request.Header.Get("Authorization"), "Bearer ")
	go w.monitorShellPermission(ctx, socket, token)

	command := exec.CommandContext(ctx, "ssh", "-F", w.developer.SSHConfig, "-tt",
		"-o", "BatchMode=yes", "-o", "StrictHostKeyChecking=yes", "-o", "IdentitiesOnly=yes",
		"-o", "ForwardAgent=no", "-o", "ClearAllForwardings=yes", "-o", "PermitLocalCommand=no",
		"-o", "ControlMaster=no", "-o", "ConnectTimeout=12", "-o", "ServerAliveInterval=15", "--", match.Alias)
	command.Env = []string{"PATH=/usr/bin:/bin", "TERM=xterm-256color", "LANG=C.UTF-8"}
	stdin, err := command.StdinPipe()
	if err != nil {
		shellNotice(socket)
		return
	}
	defer stdin.Close()
	command.Stdout = shellOutput{socket}
	// SSH diagnostics can disclose paths, aliases and identity filenames.
	command.Stderr = io.Discard
	if err := command.Start(); err != nil {
		shellNotice(socket)
		return
	}
	done := make(chan struct{})
	go func() {
		defer close(done)
		defer socket.Close()
		defer stdin.Close()
		defer cancel()
		for {
			kind, data, err := socket.ReadMessage()
			if err != nil || kind != websocket.TextMessage && kind != websocket.BinaryMessage {
				return
			}
			if _, err := stdin.Write(data); err != nil {
				return
			}
		}
	}()
	runErr := command.Wait()
	if runErr != nil && ctx.Err() == nil {
		shellNotice(socket)
	}
	cancel()
	_ = socket.Close()
	<-done
}

type shellOutput struct{ socket *websocket.Conn }

func (out shellOutput) Write(data []byte) (int, error) {
	if err := out.socket.SetWriteDeadline(time.Now().Add(5 * time.Second)); err != nil {
		return 0, err
	}
	if err := out.socket.WriteMessage(websocket.BinaryMessage, data); err != nil {
		return 0, err
	}
	return len(data), nil
}

func shellNotice(socket *websocket.Conn) {
	_, _ = (shellOutput{socket}).Write([]byte("\r\nThe configured SSH session could not continue.\r\n"))
}

func (w *workspace) monitorShellPermission(ctx context.Context, socket *websocket.Conn, token string) {
	ticker := time.NewTicker(15 * time.Second)
	defer ticker.Stop()
	for {
		select {
		case <-ctx.Done():
			return
		case <-ticker.C:
			check, cancel := context.WithTimeout(ctx, 3*time.Second)
			user, err := w.authenticate(check, token)
			cancel()
			if err != nil || !user.effectivePermissions().DevOps {
				_ = socket.Close()
				return
			}
		}
	}
}
