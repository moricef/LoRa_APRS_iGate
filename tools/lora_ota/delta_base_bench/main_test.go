package main

import (
	"encoding/binary"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"strings"
	"syscall"
	"testing"
	"time"

	"github.com/chrissnell/graywolf/pkg/radioota"
)

const secret = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"

func arg(args []string, name string) string {
	for i := range args {
		if args[i] == name {
			return args[i+1]
		}
	}
	return ""
}

// The fake engine only ends on the pause file, after a slow restoration.
func waitingEngine(closed *bool) radioota.Runner {
	return func(args []string, out io.Writer) error {
		for {
			if _, err := os.Stat(arg(args, "--pause-file")); err == nil {
				break
			}
			time.Sleep(10 * time.Millisecond)
		}
		fmt.Fprintln(out, `{"event":"operator_paused"}`)
		time.Sleep(600 * time.Millisecond)
		*closed = true
		fmt.Fprintln(out, `{"event":"controller_service_restored"}`)
		return errors.New("paused")
	}
}

func service(t *testing.T, r radioota.Runner) (*radioota.Service, []byte) {
	t.Helper()
	s := radioota.New(t.TempDir(), r)
	p := radioota.Profile{Frequency: 433775000, Bandwidth: 125000, SF: 12, CR: 5, Power: 20}
	if err := s.Save("BALEST", radioota.Settings{TargetBoard: "ttgo-lora32-v21", Bridge: "/dev/serial/by-id/test", Normal: p, Transfer: p}); err != nil {
		t.Fatal(err)
	}
	image := make([]byte, 512)
	image[0] = 0xe9
	binary.LittleEndian.PutUint32(image[32:], 0xabcd5432)
	return s, image
}

func TestStopWaitsForRestoration(t *testing.T) {
	for _, reason := range []string{"signal", "limit"} {
		t.Run(reason, func(t *testing.T) {
			closed := false
			s, image := service(t, waitingEngine(&closed))
			stop, limit := make(chan os.Signal, 4), time.Hour
			if reason == "signal" {
				stop <- syscall.SIGTERM
				stop <- syscall.SIGINT // a second signal must not abandon the engine
			} else {
				limit = 100 * time.Millisecond
			}
			j, err := follow(s, "BALEST", "F4MLV-2", "F4MLV-16", secret, image,
				radioota.Options{PrepareRoute: true, PreflightOnly: true, ExpectedVersion: "test"}, limit, stop, t.Logf)
			if err == nil || !strings.Contains(err.Error(), "restored: true") {
				t.Fatalf("err = %v", err)
			}
			if !closed || !j.ControllerServiceRestored || s.Active() {
				t.Fatal("returned before the engine closed the bridge")
			}
		})
	}
}

func TestVerdict(t *testing.T) {
	const base = "aa"
	common := []string{"route_authenticated", "preflight_session_released", "controller_service_restored"}
	good := append([]string{"delta_base_verified", "preflight_verified"}, common...)
	cases := []struct {
		name, expect, state, sha, failure string
		events                            []string
		ok                                bool
	}{
		{"verified", "verified", "ready", base, "", good, true},
		{"bridge not closed", "verified", "ready", base, "", good[:4], false},
		{"restoration unconfirmed", "verified", "ready", base, "", append([]string{"restoration_unconfirmed"}, good...), false},
		{"other image", "verified", "ready", "bb", "", good, false},
		{"mismatch", "mismatch", "failed", "bb", "delta base mismatch: x", common, true},
		{"mismatch and failed release", "mismatch", "failed", "bb", "delta base mismatch: x\ntimeout", common, false},
		{"other failure", "mismatch", "failed", "bb", "radio response timeout", common, false},
	}
	for _, c := range cases {
		t.Run(c.name, func(t *testing.T) {
			path := filepath.Join(t.TempDir(), "transfer.jsonl")
			f, _ := os.Create(path)
			e := json.NewEncoder(f)
			for _, name := range c.events {
				e.Encode(map[string]string{"event": name})
			}
			if c.failure != "" {
				e.Encode(map[string]string{"event": "engine_failed", "error": c.failure})
			}
			f.Close()
			err := verdict(path, &radioota.Job{State: c.state, RouteProof: &radioota.BootProof{ImageSHA: c.sha}}, c.expect, base)
			if (err == nil) != c.ok {
				t.Fatalf("err = %v", err)
			}
		})
	}
}

func TestRemoveSecretsKeepsJournal(t *testing.T) {
	root := t.TempDir()
	dir := filepath.Join(root, "id")
	os.Mkdir(dir, 0700)
	for _, n := range []string{"target.key", "route.key", "firmware.bin", "transfer.jsonl", "job.json"} {
		os.WriteFile(filepath.Join(dir, n), nil, 0600)
	}
	removeSecrets(root)
	left, _ := os.ReadDir(dir)
	if len(left) != 2 || left[0].Name() != "job.json" || left[1].Name() != "transfer.jsonl" {
		t.Fatalf("left %v", left)
	}
}
