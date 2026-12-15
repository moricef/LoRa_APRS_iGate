// consolecmd sends one line to a board's USB console without asserting RTS
// or DTR, so an ESP32 behind a CH9102/CP2102 bridge is not reset, and prints
// the first answer line starting with the given prefix (exit 1 otherwise).
//
//	go run . /dev/serial/by-id/<port> 'OTASIGN?' 'OTASIGN policy'
package main

import (
	"bufio"
	"fmt"
	"os"
	"strings"
	"time"

	"go.bug.st/serial"
)

func main() {
	if len(os.Args) != 4 {
		fmt.Fprintln(os.Stderr, "usage: consolecmd <port> <command> <answer prefix>")
		os.Exit(2)
	}
	port, cmd, prefix := os.Args[1], os.Args[2], os.Args[3]
	p, err := serial.Open(port, &serial.Mode{BaudRate: 115200, InitialStatusBits: &serial.ModemOutputBits{RTS: false, DTR: false}})
	if err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	defer p.Close()
	lines := make(chan string, 256)
	go func() {
		r := bufio.NewReader(p)
		for {
			l, err := r.ReadString('\n')
			if l != "" {
				lines <- strings.TrimRight(l, "\r\n")
			}
			if err != nil {
				return
			}
		}
	}()
	time.Sleep(500 * time.Millisecond)
	if _, err := p.Write([]byte(cmd + "\n")); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
	deadline := time.After(5 * time.Second)
	for {
		select {
		case l := <-lines:
			if strings.Contains(l, "rst:") {
				fmt.Println("reset line seen:", l)
			}
			if strings.HasPrefix(l, prefix) {
				fmt.Println(l)
				return
			}
		case <-deadline:
			fmt.Println("no answer")
			os.Exit(1)
		}
	}
}
