package main

import (
	"context"
	"log"
	"net/http"
	"os"
	"time"
)

func main() {
	mux := http.NewServeMux()
	registerSite(mux, os.Getenv("OCCUPATION_RELEASES_DIR"))
	if dsn := os.Getenv("OCCUPATION_DATABASE_URL"); dsn != "" {
		ctx, cancel := context.WithTimeout(context.Background(), 10*time.Second)
		state, err := openWorkspace(ctx, dsn, os.Getenv("OCCUPATION_BOOTSTRAP_CODE"))
		cancel()
		if err != nil {
			log.Fatalf("Occupation could not initialize its database (%T)", err)
		}
		defer state.db.Close()
		state.requireApproval = os.Getenv("OCCUPATION_REQUIRE_APPROVAL") == "true"
		state.developer, err = readDeveloperConfig(os.Getenv("OCCUPATION_DEVOPS_FILE"))
		if err != nil {
			log.Fatal("Invalid Occupation developer resource configuration")
		}
		state.register(mux)
		mux.Handle(signalPath, state.calls)
		go scheduleSprints(state)
	} else {
		// Development/media regression mode uses the previous two-peer wire protocol.
		mux.Handle(signalPath, newRelay())
		mux.HandleFunc("GET "+apiPath+"health", func(response http.ResponseWriter, _ *http.Request) {
			problem(response, http.StatusServiceUnavailable, "Configure the workspace database.")
		})
	}
	address := os.Getenv("OCCUPATION_LISTEN")
	if address == "" {
		address = "127.0.0.1:5077"
	}
	server := &http.Server{
		Addr:              address,
		Handler:           callCORS(mux),
		ReadHeaderTimeout: 5 * time.Second,
		IdleTimeout:       time.Minute,
		MaxHeaderBytes:    16 * 1024,
	}

	log.Printf("Occupation workspace listening on %s", server.Addr)
	log.Fatal(server.ListenAndServe())
}

func scheduleSprints(state *workspace) {
	tick := time.NewTicker(time.Minute)
	defer tick.Stop()
	for {
		ctx, cancel := context.WithTimeout(context.Background(), 15*time.Second)
		if err := state.rollSprints(ctx); err != nil {
			log.Printf("Occupation sprint rotation failed (%T)", err)
		}
		cancel()
		<-tick.C
	}
}
