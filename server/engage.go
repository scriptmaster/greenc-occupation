package main

import (
	"database/sql"
	"encoding/json"
	"errors"
	"net"
	"net/http"
	"net/url"
	"slices"
	"strings"
)

type engageChannel struct {
	ID      string   `json:"id"`
	Label   string   `json:"label"`
	URL     string   `json:"url"`
	Domains []string `json:"domains"`
	Enabled bool     `json:"enabled"`
}

const engageColumns = "id, label, url, to_json(domains)::text, enabled"

func readEngage(row rowScanner) (engageChannel, error) {
	var channel engageChannel
	var domains string
	err := row.Scan(&channel.ID, &channel.Label, &channel.URL, &domains, &channel.Enabled)
	if err == nil {
		err = json.Unmarshal([]byte(domains), &channel.Domains)
	}
	return channel, err
}

func (w *workspace) engageChannels(response http.ResponseWriter, request *http.Request, _ profile) {
	rows, err := w.db.QueryContext(request.Context(),
		"SELECT "+engageColumns+" FROM occupation_engage ORDER BY CASE id WHEN 'whatsapp' THEN 1 WHEN 'linkedin' THEN 2 ELSE 3 END")
	if err != nil {
		databaseProblem(response, err)
		return
	}
	defer rows.Close()
	channels := make([]engageChannel, 0, 3)
	for rows.Next() {
		channel, err := readEngage(rows)
		if err != nil {
			databaseProblem(response, err)
			return
		}
		channels = append(channels, channel)
	}
	if err := rows.Err(); err != nil {
		databaseProblem(response, err)
		return
	}
	jsonResponse(response, http.StatusOK, struct {
		Channels []engageChannel `json:"channels"`
	}{channels})
}

func (w *workspace) editEngage(response http.ResponseWriter, request *http.Request, actor profile) {
	if !actor.IsAdmin {
		problem(response, http.StatusForbidden, "Only the administrator can change Engage channels.")
		return
	}
	var changes struct {
		Enabled *bool     `json:"enabled"`
		Domains *[]string `json:"domains"`
		URL     *string   `json:"url"`
	}
	if !readJSON(response, request, &changes) {
		return
	}
	tx, err := w.db.BeginTx(request.Context(), nil)
	if err != nil {
		databaseProblem(response, err)
		return
	}
	defer tx.Rollback()
	id := request.PathValue("id")
	channel, err := readEngage(tx.QueryRowContext(request.Context(),
		"SELECT "+engageColumns+" FROM occupation_engage WHERE id=$1 FOR UPDATE", id))
	if err != nil {
		if errors.Is(err, sql.ErrNoRows) {
			problem(response, http.StatusNotFound, "This Engage channel does not exist.")
		} else {
			databaseProblem(response, err)
		}
		return
	}
	if changes.URL != nil {
		channel.URL = strings.TrimSpace(*changes.URL)
	}
	if changes.Enabled != nil {
		channel.Enabled = *changes.Enabled
	}
	if changes.Domains != nil {
		channel.Domains = *changes.Domains
	}
	channel.Domains = normalizeEngageDomains(channel.Domains)
	if channel.Domains == nil || !engageAddressAllowed(channel.URL, channel.Domains) {
		problem(response, http.StatusBadRequest, "Use HTTPS and list the public domains needed to open this channel.")
		return
	}

	_, err = tx.ExecContext(request.Context(),
		"UPDATE occupation_engage SET url=$1, domains=$2, enabled=$3 WHERE id=$4",
		channel.URL, channel.Domains, channel.Enabled, id)
	if err == nil {
		err = tx.Commit()
	}
	if err != nil {
		databaseProblem(response, err)
		return
	}
	jsonResponse(response, http.StatusOK, channel)
}

func normalizeEngageDomains(inputs []string) []string {
	if len(inputs) < 1 || len(inputs) > 12 {
		return nil
	}
	domains := make([]string, 0, len(inputs))
	for _, raw := range inputs {
		domain := strings.ToLower(strings.TrimSpace(raw))
		labels := strings.Split(domain, ".")
		if len(labels) < 2 || len(domain) > 253 || net.ParseIP(domain) != nil {
			return nil
		}
		for _, label := range labels {
			if !validDomainLabel(label) {
				return nil
			}
		}
		switch labels[len(labels)-1] {
		case "localhost", "local", "internal", "test", "invalid":
			return nil
		}
		if !slices.Contains(domains, domain) {
			domains = append(domains, domain)
		}
	}
	return domains
}

func validDomainLabel(label string) bool {
	return len(label) > 0 && len(label) <= 63 &&
		!strings.HasPrefix(label, "-") && !strings.HasSuffix(label, "-") &&
		!strings.ContainsFunc(label, func(r rune) bool {
			return !(r >= 'a' && r <= 'z' || r >= '0' && r <= '9' || r == '-')
		})
}

func engageAddressAllowed(value string, domains []string) bool {
	address, err := url.Parse(value)
	if err != nil || len(value) > 2048 || address.Scheme != "https" || address.User != nil ||
		(address.Port() != "" && address.Port() != "443") {
		return false
	}
	host := strings.ToLower(address.Hostname())
	for _, domain := range domains {
		if host == domain || strings.HasSuffix(host, "."+domain) {
			return true
		}
	}
	return false
}
