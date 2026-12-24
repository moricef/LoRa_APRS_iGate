// delta_base_bench checks, over the real radio route, that Graywolf compares
// the signed base of a delta manifest with the image the target is running.
// It is a preparation check only: no firmware block is sent.
//
// The controller bridge is always closed by Graywolf's own engine: there is no
// deadline that ends the process. SIGINT, SIGTERM, SIGHUP and -max request a
// pause, then the tool waits for the engine to restore the stations. SIGKILL
// cannot be handled: the controller then leaves bridge mode by itself after
// 5 minutes without transmission, with its USB console still at 921600 baud.
//
// Run as root: it reads the Graywolf keys and advances the signed command
// counter in the Graywolf database, without running any schema migration.
package main

import (
	"bufio"
	"context"
	"crypto/ed25519"
	"crypto/sha256"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"flag"
	"fmt"
	"os"
	"os/signal"
	"path/filepath"
	"strconv"
	"strings"
	"syscall"
	"time"

	"github.com/chrissnell/graywolf/pkg/radioota"
	"github.com/chrissnell/graywolf/pkg/remoteactions"
	"github.com/glebarez/sqlite"
	"gorm.io/gorm"
	"gorm.io/gorm/logger"
)

const signingKeyFile = "ota-signing-key.json"

func main() {
	live := flag.String("root", "/var/lib/graywolf/radio-ota", "Graywolf OTA directory (read only)")
	db := flag.String("db", "/var/lib/graywolf/graywolf.db", "Graywolf database")
	image := flag.String("image", "", "candidate application image")
	version := flag.String("version", "", "version of the candidate image")
	base := flag.String("base", "", "SHA-256 of the signed base, 64 hex digits")
	expect := flag.String("expect", "verified", "expected result: verified or mismatch")
	target := flag.String("target", "BALEST", "target, as in the Graywolf command credentials")
	source := flag.String("source", "F4MLV-2", "controller callsign")
	logs := flag.String("logs", "", "existing directory receiving one subdirectory per run")
	limit := flag.Duration("max", 20*time.Minute, "request a clean stop after this time")
	flag.Parse()
	// A closed terminal or pipe must not end the process with the bridge open.
	signal.Ignore(syscall.SIGPIPE)
	stop := make(chan os.Signal, 4)
	signal.Notify(stop, os.Interrupt, syscall.SIGTERM, syscall.SIGHUP)
	if err := run(*live, *db, *image, *version, *base, *expect, *target, *source, *logs, *limit, stop); err != nil {
		fmt.Fprintln(os.Stderr, "FAIL:", err)
		os.Exit(1)
	}
}

func run(live, db, imagePath, version, base, expect, target, source, logs string, limit time.Duration, stop <-chan os.Signal) (err error) {
	if expect != "verified" && expect != "mismatch" {
		return errors.New("-expect must be verified or mismatch")
	}
	if info, err := os.Stat(logs); err != nil || !info.IsDir() {
		return errors.New("-logs must name an existing directory")
	}
	if err := noLiveTransfer(live); err != nil {
		return err
	}
	image, err := os.ReadFile(imagePath)
	if err != nil {
		return err
	}
	creds, err := openCredentials(db)
	if err != nil {
		return err
	}
	c, err := creds.GetByTarget(context.Background(), target)
	if err != nil {
		return fmt.Errorf("control key of %s: %w", target, err)
	}

	dir, err := filepath.Abs(filepath.Join(logs, time.Now().UTC().Format("20060102-150405Z")+"-"+expect))
	if err != nil {
		return err
	}
	if err = os.Mkdir(dir, 0700); err != nil {
		return err
	}
	defer giveToSudoUser(dir)
	private, err := os.MkdirTemp("", "delta-base-")
	if err != nil {
		return err
	}
	defer os.RemoveAll(private)
	// The engine writes its journal straight into the durable directory, so it
	// survives any interruption; the operator key only exists in private.
	transfers := filepath.Join(dir, "transfers")
	if err = os.Mkdir(transfers, 0700); err != nil {
		return err
	}
	if err = os.Symlink(transfers, filepath.Join(private, "transfers")); err != nil {
		return err
	}
	defer removeSecrets(transfers)
	if err = copyRoute(live, private, target, source, c.SignedTarget); err != nil {
		return err
	}
	opts, err := signedOptions(private, image, version, base)
	if err != nil {
		return err
	}

	summary, err := os.OpenFile(filepath.Join(dir, "run.log"), os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if err != nil {
		return err
	}
	defer summary.Close()
	say := func(format string, a ...any) {
		line := time.Now().UTC().Format("2006-01-02T15:04:05Z ") + fmt.Sprintf(format, a...) + "\n"
		_, _ = summary.WriteString(line)
		_, _ = os.Stdout.WriteString(line)
	}
	sum := sha256.Sum256(image)
	say("journal %s", dir)
	say("%s -> %s, version %s, image %x, signed base %s, expect %s", source, target, version, sum, base, expect)

	s := radioota.New(private, nil)
	s.SetCommandSigner(func(rf, signed, controller, command string) (string, uint64, error) {
		k, err := creds.GetByTarget(context.Background(), rf)
		if err != nil {
			return "", 0, err
		}
		if k.SignedTarget != signed {
			return "", 0, fmt.Errorf("signed identity for %s must be %s", rf, signed)
		}
		return creds.ReserveEnvelope(context.Background(), rf, controller, command)
	})
	job, err := follow(s, target, source, c.SignedTarget, c.SecretBase64URL, image, opts, limit, stop, say)
	if err != nil {
		say("RESULT FAIL: %v", err)
		return err
	}
	if err = verdict(filepath.Join(transfers, job.ID, "transfer.jsonl"), job, expect, base); err != nil {
		say("RESULT FAIL: %v", err)
		return err
	}
	say("RESULT PASS: %s, sessions released, controller service restored", expect)
	return nil
}

// follow returns only once the engine has ended, bridge closed. A signal or
// the time limit asks the engine to stop; nothing here abandons it.
func follow(s *radioota.Service, target, source, signedTarget, secret string, image []byte, opts radioota.Options, limit time.Duration, stop <-chan os.Signal, say func(string, ...any)) (*radioota.Job, error) {
	if _, err := s.Start(target, source, signedTarget, secret, image, opts); err != nil {
		return nil, fmt.Errorf("start: %w", err)
	}
	deadline := time.After(limit)
	tick := time.NewTicker(200 * time.Millisecond)
	defer tick.Stop()
	phase, stopped := "", ""
	request := func(reason string) {
		if stopped != "" {
			say("%s: stop already requested, waiting for the stations to be restored", reason)
			return
		}
		stopped = reason
		if err := s.Pause(target); err != nil {
			say("%s: %v, waiting for the end", reason, err)
			return
		}
		say("%s: stop requested, waiting for the stations to be restored", reason)
	}
	for {
		select {
		case sig := <-stop:
			request("signal " + sig.String())
		case <-deadline:
			request("time limit " + limit.String())
		case <-tick.C:
		}
		j := s.Status(target)
		if j.Phase != phase {
			phase = j.Phase
			say("phase %s", phase)
		}
		if !s.Active() {
			j = s.Status(target)
			say("engine ended: state=%s phase=%s error=%q", j.State, j.Phase, j.Error)
			if stopped != "" {
				return j, fmt.Errorf("interrupted (%s); controller service restored: %t", stopped, j.ControllerServiceRestored)
			}
			return j, nil
		}
	}
}

// verdict relies on the journal of the engine, not on elapsed time.
func verdict(journal string, j *radioota.Job, expect, base string) error {
	f, err := os.Open(journal)
	if err != nil {
		return err
	}
	defer f.Close()
	seen, failure := map[string]bool{}, ""
	r := bufio.NewScanner(f)
	r.Buffer(nil, 1<<20)
	for r.Scan() {
		var e struct {
			Event string `json:"event"`
			Error string `json:"error"`
		}
		if err := json.Unmarshal(r.Bytes(), &e); err != nil {
			return fmt.Errorf("unreadable journal: %w", err)
		}
		seen[e.Event] = true
		if e.Event == "engine_failed" {
			failure = e.Error
		}
	}
	if err := r.Err(); err != nil {
		return err
	}
	need := []string{"route_authenticated", "preflight_session_released", "controller_service_restored"}
	if expect == "verified" {
		need = append(need, "delta_base_verified", "preflight_verified")
	}
	var missing []string
	for _, name := range need {
		if !seen[name] {
			missing = append(missing, name)
		}
	}
	if len(missing) > 0 || seen["restoration_unconfirmed"] {
		return fmt.Errorf("missing %v, restoration_unconfirmed=%t, engine error %q", missing, seen["restoration_unconfirmed"], failure)
	}
	same := j.RouteProof != nil && j.RouteProof.ImageSHA == strings.ToLower(base)
	if expect == "verified" {
		if j.State != "ready" || !same || failure != "" {
			return fmt.Errorf("state %s, running image equals base: %t, engine error %q", j.State, same, failure)
		}
		return nil
	}
	// A failed release would be joined to the mismatch on a second line.
	if j.State != "failed" || same || seen["delta_base_verified"] || !strings.HasPrefix(failure, "delta base mismatch") || strings.Contains(failure, "\n") {
		return fmt.Errorf("state %s, running image equals base: %t, engine error %q", j.State, same, failure)
	}
	return nil
}

func openCredentials(path string) (*remoteactions.CommandCredentialStore, error) {
	if _, err := os.Stat(path); err != nil {
		return nil, err
	}
	// configstore.Open would migrate the live schema to this source tree.
	g, err := gorm.Open(sqlite.Open(path), &gorm.Config{Logger: logger.Default.LogMode(logger.Silent)})
	if err != nil {
		return nil, err
	}
	sql, err := g.DB()
	if err != nil {
		return nil, err
	}
	sql.SetMaxOpenConns(1)
	if err = g.Exec("PRAGMA busy_timeout=5000").Error; err != nil {
		return nil, err
	}
	return remoteactions.NewCommandCredentialStore(g), nil
}

func noLiveTransfer(root string) error {
	paths, err := filepath.Glob(filepath.Join(root, "transfers", "*", "job.json"))
	if err != nil {
		return err
	}
	for _, p := range paths {
		b, err := os.ReadFile(p)
		if err != nil {
			return err
		}
		var j struct {
			State, Target string
		}
		if json.Unmarshal(b, &j) == nil && j.State == "running" {
			return fmt.Errorf("Graywolf has a radio update running for %s", j.Target)
		}
	}
	return nil
}

func hashName(s string) string {
	h := sha256.Sum256([]byte(s))
	return hex.EncodeToString(h[:])
}

func copyRoute(live, private, target, source, signedTarget string) error {
	counter := filepath.Join("counters", hashName(source+"\x00"+signedTarget)+".counter")
	for _, name := range []string{filepath.Join("stations", hashName(target)+".json"), counter, signingKeyFile} {
		b, err := os.ReadFile(filepath.Join(live, name))
		if name == counter && errors.Is(err, os.ErrNotExist) {
			continue
		}
		if err != nil {
			return err
		}
		if err = os.MkdirAll(filepath.Dir(filepath.Join(private, name)), 0700); err != nil {
			return err
		}
		if err = os.WriteFile(filepath.Join(private, name), b, 0600); err != nil {
			return err
		}
	}
	return nil
}

func signedOptions(private string, image []byte, version, base string) (radioota.Options, error) {
	opts := radioota.Options{PrepareRoute: true, PreflightOnly: true, ExpectedVersion: version}
	raw, err := hex.DecodeString(base)
	if err != nil || len(raw) != 32 {
		return opts, errors.New("-base must be 64 hex digits")
	}
	board, err := radioota.ImageBoard(image)
	if err != nil {
		return opts, err
	}
	b, err := os.ReadFile(filepath.Join(private, signingKeyFile))
	if err != nil {
		return opts, err
	}
	var k radioota.SigningKey
	if err = json.Unmarshal(b, &k); err != nil {
		return opts, err
	}
	seed, err := base64.RawURLEncoding.DecodeString(k.Seed)
	if err != nil || len(seed) != ed25519.SeedSize {
		return opts, errors.New("invalid operator signing key")
	}
	signed, err := radioota.SignManifest(radioota.Manifest{KeyID: k.KeyID, Board: board, Size: uint32(len(image)),
		SHA256: sha256.Sum256(image), Delta: true, BaseSHA256: [32]byte(raw), Issued: uint32(time.Now().Unix()), Version: version},
		ed25519.NewKeyFromSeed(seed))
	if err != nil {
		return opts, err
	}
	// Convert through the field's own type: its array length is not exported.
	if len(signed) != len(opts.DeltaManifest) {
		return opts, fmt.Errorf("unexpected manifest length %d", len(signed))
	}
	manifest := [168]byte(signed)
	opts.DeltaManifest = &manifest
	return opts, opts.Validate()
}

// removeSecrets leaves the journals and the job, not the keys nor the image.
func removeSecrets(transfers string) {
	for _, pattern := range []string{"*.key", "firmware.bin"} {
		paths, _ := filepath.Glob(filepath.Join(transfers, "*", pattern))
		for _, p := range paths {
			if err := os.Remove(p); err != nil {
				fmt.Fprintln(os.Stderr, "REMOVE BY HAND:", p, err)
			}
		}
	}
}

func giveToSudoUser(dir string) {
	uid, err := strconv.Atoi(os.Getenv("SUDO_UID"))
	gid, err2 := strconv.Atoi(os.Getenv("SUDO_GID"))
	if err != nil || err2 != nil {
		return
	}
	_ = filepath.WalkDir(dir, func(p string, _ os.DirEntry, err error) error {
		if err == nil {
			_ = os.Lchown(p, uid, gid)
		}
		return nil
	})
}
