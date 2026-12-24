// remote_config_bench sends CA2RXU iGate remote commands over LoRa through a
// TNC2 server, signed with Graywolf's own code and command counter, and
// prints each answer of the target.
//
// Lines on standard input, one per command:
//   CFG=... / KEY=... / COMMIT ...   signed command
//   ?APRSV                           unsigned query, sent as is
//   TESTKEY <slot> <id>              install a fresh Ed25519 test public key
//   OPKEY <slot>                     install Graywolf's operator public key
// Run as root: it reads the Graywolf database and the operator public key.
package main

import (
	"bufio"
	"context"
	"crypto/ed25519"
	"crypto/rand"
	"encoding/base64"
	"encoding/json"
	"flag"
	"fmt"
	"net"
	"os"
	"strings"
	"time"

	"github.com/chrissnell/graywolf/pkg/configstore"
	"github.com/chrissnell/graywolf/pkg/remoteactions"
)

func main() {
	dbPath := flag.String("db", "/var/lib/graywolf/graywolf.db", "Graywolf database")
	opKey := flag.String("opkey", "/var/lib/graywolf/radio-ota/ota-signing-key.json", "Graywolf operator key file")
	tnc := flag.String("tnc", "192.168.1.161:8001", "TNC2 server of the controller station")
	controller := flag.String("controller", "F4MLV-2", "controller callsign")
	target := flag.String("target", "GENATX", "target, as in the Graywolf command credentials")
	wait := flag.Duration("wait", 45*time.Second, "answer timeout")
	flag.Parse()

	store, err := configstore.Open(*dbPath)
	must(err)
	creds := remoteactions.NewCommandCredentialStore(store.DB())
	ctx := context.Background()

	conn, err := net.Dial("tcp", *tnc)
	must(err)
	defer conn.Close()
	lines := make(chan string, 64)
	go func() {
		r := bufio.NewScanner(conn)
		for r.Scan() {
			lines <- strings.TrimRight(r.Text(), "\r")
		}
		close(lines)
	}()

	addressee := fmt.Sprintf("%-9s", strings.ToUpper(*target))
	send := func(label, body string) {
		frame := fmt.Sprintf("%s>APGRWO,RFONLY::%s:%s\r\n", *controller, addressee, body)
		_, err := conn.Write([]byte(frame))
		must(err)
		fmt.Printf("%s TX %s\n", time.Now().UTC().Format("15:04:05"), label)
		deadline := time.After(*wait)
		prefix := ":" + fmt.Sprintf("%-9s", *controller) + ":"
		for {
			select {
			case l, ok := <-lines:
				if !ok {
					fmt.Println("TNC2 connection closed")
					os.Exit(1)
				}
				src := strings.SplitN(l, ">", 2)[0]
				if (strings.EqualFold(src, *target) || strings.HasPrefix(strings.ToUpper(src), "F4MLV-15")) && strings.Contains(l, prefix) {
					fmt.Printf("%s RX %s\n", time.Now().UTC().Format("15:04:05"), l)
					return
				}
			case <-deadline:
				fmt.Printf("%s no answer\n", time.Now().UTC().Format("15:04:05"))
				return
			}
		}
	}
	signed := func(command string) {
		env, counter, err := creds.ReserveEnvelope(ctx, *target, *controller, command)
		if err != nil {
			fmt.Printf("refused by Graywolf: %s: %v\n", command, err)
			return
		}
		label := fmt.Sprintf("%d %s", counter, command)
		if strings.HasPrefix(command, "KEY=") && strings.Count(command, ",") == 3 {
			label = fmt.Sprintf("%d %s...", counter, command[:strings.LastIndex(command, ",")])
		}
		send(label, env)
	}
	installKey := func(slot, id, public string) {
		fmt.Printf("public key fingerprint %s (slot %s, id %s)\n", remoteactions.KeyFingerprint(public), slot, id)
		signed(fmt.Sprintf("KEY=%s,%s,A,%s", slot, id, public[:22]))
		signed(fmt.Sprintf("KEY=%s,%s,B,%s", slot, id, public[22:]))
	}

	in := bufio.NewScanner(os.Stdin)
	for in.Scan() {
		line := strings.TrimSpace(in.Text())
		f := strings.Fields(line)
		switch {
		case line == "" || strings.HasPrefix(line, "#"):
		case len(f) == 3 && f[0] == "TESTKEY":
			pub, _, err := ed25519.GenerateKey(rand.Reader)
			must(err)
			installKey(f[1], f[2], base64.RawURLEncoding.EncodeToString(pub))
		case len(f) == 2 && f[0] == "OPKEY":
			raw, err := os.ReadFile(*opKey)
			must(err)
			var k struct {
				KeyID     int    `json:"key_id"`
				PublicKey string `json:"public_key"`
			}
			must(json.Unmarshal(raw, &k))
			installKey(f[1], fmt.Sprint(k.KeyID), k.PublicKey)
		case strings.HasPrefix(line, "?"):
			send("- "+line, line)
		default:
			signed(line)
		}
		time.Sleep(2 * time.Second)
	}
}

func must(err error) {
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
