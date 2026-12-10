#!/usr/bin/env python3
"""RF bench for learned return paths on a test iGate (GENATX by default).

Frames are sent from F4MLV-2 through the TNC2 server of MLV-2. Replies are read
on that TNC2 stream and the iGate's serial log is read over USB. Opening the
serial port resets the board, so the bench waits for it to boot first.

Run with the PlatformIO Python (it provides pyserial):
  ~/.platformio/penv/bin/python tools/rf_return_route_bench.py
"""
import argparse, json, random, socket, string, threading, time
import serial

p = argparse.ArgumentParser()
p.add_argument('--serial', default='/dev/serial/by-id/usb-1a86_USB_Single_Serial_58EF073931-if00')
p.add_argument('--tnc', default='192.168.1.161:8001')
p.add_argument('--source', default='F4MLV-2')
p.add_argument('--target', default='GENATX', help='RF name of the iGate under test')
p.add_argument('--own', default='F4MLV-15', help="iGate's station callsign")
p.add_argument('--boot-wait', type=int, default=35)
p.add_argument('--log', default=None, help='JSON capture file')
a = p.parse_args()

serlog, tnc, stop = [], [], False
run = ''.join(random.choice(string.ascii_uppercase) for _ in range(2))

s = serial.Serial(); s.port = a.serial; s.baudrate = 115200; s.timeout = 0.5
s.dtr = False; s.rts = False; s.open()
def read_serial():
    buf = b''
    while not stop:
        buf += s.read(512)
        while b'\n' in buf:
            line, buf = buf.split(b'\n', 1)
            serlog.append((time.time(), line.decode('latin1').rstrip('\r')))
threading.Thread(target=read_serial, daemon=True).start()

host, port = a.tnc.split(':')
k = socket.create_connection((host, int(port))); k.settimeout(0.5)
def read_tnc():
    buf = b''
    while not stop:
        try: buf += k.recv(1024)
        except socket.timeout: continue
        while b'\n' in buf:
            line, buf = buf.split(b'\n', 1)
            tnc.append((time.time(), line.decode('latin1').rstrip('\r')))
threading.Thread(target=read_tnc, daemon=True).start()

def send(path, info):
    frame = a.source + '>APGRWO' + (',' + path if path else '') + ':' + info
    tnc.append((time.time(), 'TX ' + frame)); k.sendall((frame + '\r\n').encode('latin1'))
    print(time.strftime('%H:%M:%S'), 'TX', frame, flush=True)
    return time.time()

def query(path, n):
    num = run + str(n)
    t0 = send(path, ':%-9s:?APRSV{%s' % (a.target, num))
    end = time.time() + 45
    while time.time() < end:
        for ts, l in tnc:
            if ts >= t0 and l.startswith(a.target + '>') and 'CA2RXU_LoRa_iGate' in l:
                return l
        time.sleep(0.2)
    return None

def serial_since(t0, text):
    return [l for ts, l in serlog if ts >= t0 and text in l]

results = []
def check(name, ok, detail=''):
    results.append((name, ok)); print(('PASS ' if ok else 'FAIL ') + name + (' : ' + detail if detail else ''), flush=True)

learned = '[RETURN-PATH] Learned ' + a.source + ' via '
alternative = '[RETURN-PATH] Observed alternative for ' + a.source + ' via '
header = lambda reply: reply.split(':', 1)[0] if reply else None

print('Waiting %d s for the iGate to boot after the serial port opened...' % a.boot_wait, flush=True)
time.sleep(a.boot_wait)

# Build identity, and a known starting point: DIRECT.
reply = query('', 1)
check('build reported', bool(reply), reply.split('::', 1)[1].split(':', 1)[1].strip() if reply else 'no reply')
check('direct query answered without relay', header(reply) == a.target + '>APLRG1,RFONLY', header(reply))
time.sleep(5)

# 1. Exhausted aliases: a frame relayed only by WIDE1*,WIDE2* keeps the learned relay.
t = time.time(); reply = query('F4MLV-3*', 2)
check('named relay learned', header(reply) == a.target + '>APLRG1,F4MLV-3,RFONLY', header(reply))
time.sleep(5)
t = time.time(); reply = query('WIDE1*,WIDE2*', 3)
check('aliases only: no route learned', bool(serial_since(t, '[RETURN-PATH] Invalid RF path for ' + a.source)))
check('aliases only: relay kept for the reply', header(reply) == a.target + '>APLRG1,F4MLV-3,RFONLY', header(reply))
time.sleep(5)
reply = query('', 4)
check('direct frame: back to DIRECT', header(reply) == a.target + '>APLRG1,RFONLY', header(reply))
time.sleep(5)

# 2. Two paths: the same frame via two relays within 25 s.
send('F4MLV-7*', '>bench %s two paths' % run); time.sleep(7)
t = time.time(); send('F4MLV-9*', '>bench %s two paths' % run); time.sleep(8)
check('second relay noted as alternative', bool(serial_since(t, alternative + 'F4MLV-9')))
check('second relay not selected', not serial_since(t, learned + 'F4MLV-9'))
time.sleep(30)

# 3. Copies heard back through this iGate, within and after the 25 s window.
send('F4MLV-5*', '>bench %s reflected' % run); time.sleep(7)
t = time.time()
send(a.own + '*,F4MLV-6*', '>bench %s reflected' % run); time.sleep(7)
send(a.target + '*,F4MLV-6*', '>bench %s reflected' % run); time.sleep(30)
send(a.target + '*,F4MLV-6*', '>bench %s reflected' % run); time.sleep(8)
check('reflected copies ignored (within and after 25 s)', not serial_since(t, 'via F4MLV-6'))
t = time.time(); send('F4MLV-11*', '>bench %s reflected' % run); time.sleep(8)
check('next independent copy still learned', bool(serial_since(t, learned + 'F4MLV-11')))

stop = True
if a.log:
    json.dump(dict(run=run, results=results, serial=serlog, tnc=tnc), open(a.log, 'w'), indent=1)
failed = [n for n, ok in results if not ok]
print('\n%d/%d passed%s' % (len(results) - len(failed), len(results), '' if not failed else ' ; failed: ' + ', '.join(failed)))
