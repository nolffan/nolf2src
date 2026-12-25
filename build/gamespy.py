#!/usr/bin/env python3
"""The master server's side of NOLF2's modern build (docs/MODERN.md
M-E6): GameSpy's first, "classic" text protocol, which 333networks
(master.333networks.com) serves. Written for the tests; it has no code of
GameSpy's or 333networks'.

  gamespy.py master [--bind 127.0.0.1] [--log FILE] [--secret KEY]
      A local stand-in for the master server: UDP 27900 takes the servers'
      heartbeats, challenges each server and lists it when its answer is
      correct; TCP 28900 gives the list to a browser that answers its own
      challenge. Each event is a line on stdout (and in FILE).

  gamespy.py list [HOST] [--game nolf2] [--secret KEY] [--query]
      A browser: asks HOST (default master.333networks.com, TCP 28900) for
      the list of a game and prints each server. With --query, also asks
      each server for its status (UDP). Read only: it sends a list
      request and nothing else.
"""
import argparse
import random
import select
import socket
import struct
import sys
import time

MASTER_PORT = 27900   # UDP
LIST_PORT = 28900     # TCP
DEFAULT_MASTER = "master.333networks.com"
FINAL = b"\\final\\"
NOLF2_GAME = "nolf2"
NOLF2_SECRET = "g3Fo6x"   # CServerDir_Master.cpp

LOGFILE = None


def log(msg):
    line = "%s %s" % (time.strftime("%H:%M:%S"), msg)
    print(line, flush=True)
    if LOGFILE:
        with open(LOGFILE, "a") as f:
            f.write(line + "\n")


# --- qr2.c: the server's answer to the master's challenge ----------------

def gs_encrypt(key, data):
    state = list(range(256))
    x = y = 0
    for i in range(256):
        y = (key[x] + state[i] + y) % 256
        x = (x + 1) % len(key)
        state[i], state[y] = state[y], state[i]
    out = bytearray(data)
    x = y = 0
    for i in range(len(out)):
        x = (x + out[i] + 1) % 256
        y = (state[x] + y) % 256
        state[x], state[y] = state[y], state[x]
        out[i] ^= state[(state[x] + state[y]) % 256]
    return bytes(out)


def gs_encode(data):
    ct = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
    out = bytearray()
    for i in range(0, len(data), 3):
        t = data[i:i + 3] + b"\0" * (3 - len(data[i:i + 3]))
        out += bytes([ct[t[0] >> 2], ct[((t[0] & 3) << 4) + (t[1] >> 4)],
                      ct[((t[1] & 15) << 2) + (t[2] >> 6)], ct[t[2] & 63]])
    return bytes(out)


def challenge_response(secret, challenge):
    return gs_encode(gs_encrypt(secret.encode(), challenge.encode())).decode()


def new_challenge():
    return "".join(random.choice("ABCDEFGHIJKLMNOPQRSTUVWXYZ") for _ in range(6))


def keyvalues(data):
    """\\k\\v\\k\\v... -> dict (the first value of each key)."""
    parts = data.decode("latin-1").split("\\")[1:]
    kv = {}
    for i in range(0, len(parts) - 1, 2):
        kv.setdefault(parts[i], parts[i + 1])
    return kv


# --- the master server ----------------------------------------------------

class Master:
    def __init__(self, bind, secret):
        self.secret = secret
        self.servers = {}   # (ip, query port) -> dict
        self.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.udp.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.udp.bind((bind, MASTER_PORT))
        self.tcp = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        self.tcp.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.tcp.bind((bind, LIST_PORT))
        self.tcp.listen(8)
        log("master: UDP %s:%d, TCP %s:%d" % (bind, MASTER_PORT, bind, LIST_PORT))

    def run(self):
        while True:
            r, _, _ = select.select([self.udp, self.tcp], [], [], 1.0)
            if self.udp in r:
                data, addr = self.udp.recvfrom(4096)
                self.on_udp(data, addr)
            if self.tcp in r:
                conn, addr = self.tcp.accept()
                try:
                    self.on_list(conn, addr)
                except Exception as e:  # keep serving
                    log("list: %s:%d: error %r" % (addr[0], addr[1], e))
                finally:
                    conn.close()
            now = time.time()
            for k in [k for k, s in self.servers.items() if now - s["seen"] > 300]:
                log("server %s:%d: gone (no heartbeat for 300 s)" % k)
                del self.servers[k]

    def on_udp(self, data, addr):
        if not data.startswith(b"\\"):
            log("udp %s:%d: not the classic protocol: %r" % (addr + (data[:16],)))
            return
        kv = keyvalues(data)
        if "heartbeat" in kv:
            key = (addr[0], int(kv["heartbeat"]))
            log("heartbeat %s:%d: %s" % (key + (data.decode("latin-1"),)))
            if kv.get("gamename") != NOLF2_GAME:
                log("server %s:%d: game %r is not %s" % (key + (kv.get("gamename"), NOLF2_GAME)))
                return
            if kv.get("statechanged") == "2":
                self.servers.pop(key, None)
                log("server %s:%d: stopped (statechanged 2)" % key)
                return
            srv = self.servers.setdefault(key, {"listed": False, "keys": {}})
            srv["seen"] = time.time()
            if not srv["listed"]:
                srv["challenge"] = new_challenge()
                self.udp.sendto(b"\\secure\\" + srv["challenge"].encode(), key)
                log("challenge %s:%d: %s" % (key + (srv["challenge"],)))
            else:
                self.udp.sendto(b"\\status\\", key)
            return
        srv = self.servers.get(addr)
        if srv is None:
            log("udp %s:%d: no heartbeat came from it" % addr)
            return
        if "validate" in kv and "challenge" in srv:
            want = challenge_response(self.secret, srv.pop("challenge"))
            if kv["validate"] != want:
                log("server %s:%d: wrong challenge answer %r, want %r" % (addr + (kv["validate"], want)))
                return
            if not srv["listed"]:
                srv["listed"] = True
                log("server %s:%d: listed (the challenge answer is correct: %s)" % (addr + (want,)))
                # one more time, now with a query in the same packet
                srv["challenge"] = new_challenge()
                self.udp.sendto(b"\\secure\\" + srv["challenge"].encode() + b"\\status\\", addr)
        if "gamename" in kv:
            srv["keys"] = kv
            log("status %s:%d: %s" % (addr + (data.decode("latin-1"),)))

    def on_list(self, conn, addr):
        conn.settimeout(10)
        chal = new_challenge()
        conn.sendall(b"\\basic\\\\secure\\" + chal.encode())
        buf = b""
        while b"\\list\\" not in buf or not buf.endswith(FINAL):
            d = conn.recv(4096)
            if not d:
                return
            buf += d
        log("list %s:%d: %s" % (addr + (buf.decode("latin-1"),)))
        kv = keyvalues(buf)
        want = challenge_response(self.secret, chal)
        if kv.get("gamename") != NOLF2_GAME or kv.get("validate") != want:
            log("list %s:%d: refused (want %s)" % (addr + (want,)))
            return   # 333networks closes without \final\ too
        listed = [(k, s) for k, s in self.servers.items() if s["listed"]]
        # in two parts, one of them cut in a server: the client must join them
        body = b"".join(socket.inet_aton(k[0]) + struct.pack(">H", k[1]) for k, _ in listed) + FINAL
        conn.sendall(body[:4])
        time.sleep(0.2)
        conn.sendall(body[4:])
        log("list %s:%d: sent %d server(s): %s" % (addr + (len(listed),
            ", ".join("%s:%d %r" % (k + (s["keys"].get("hostname"),)) for k, s in listed))))


# --- a browser ------------------------------------------------------------

def get_list(host, game, secret, timeout=10):
    sock = socket.create_connection((host, LIST_PORT), timeout=timeout)
    chal = keyvalues(sock.recv(512)).get("secure", "")
    if not chal:
        raise SystemExit("%s: no \\secure\\ challenge" % host)
    sock.sendall(("\\gamename\\%s\\gamever\\0\\location\\0\\validate\\%s\\enctype\\0\\final\\"
                  "\\queryid\\1.1\\\\list\\cmp\\gamename\\%s\\final\\"
                  % (game, challenge_response(secret, chal), game)).encode())
    data = b""
    while not (len(data) % 6 == 1 and data.endswith(FINAL)):
        d = sock.recv(65536)
        if not d:
            raise SystemExit("%s: no complete list for %s (a wrong key, or the game is not known)" % (host, game))
        data += d
    sock.close()
    body = data[:-len(FINAL)]
    return [(socket.inet_ntoa(body[i:i + 4]), struct.unpack(">H", body[i + 4:i + 6])[0])
            for i in range(0, len(body), 6)]


def query_server(ip, port, timeout=3):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(timeout)
    s.sendto(b"\\status\\", (ip, port))
    try:
        data, _ = s.recvfrom(4096)
    except socket.timeout:
        return None
    return keyvalues(data)


def main():
    global LOGFILE
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    m = sub.add_parser("master")
    m.add_argument("--bind", default="127.0.0.1")
    m.add_argument("--log")
    m.add_argument("--secret", default=NOLF2_SECRET)
    l = sub.add_parser("list")
    l.add_argument("host", nargs="?", default=DEFAULT_MASTER)
    l.add_argument("--game", default=NOLF2_GAME)
    l.add_argument("--secret", default=NOLF2_SECRET)
    l.add_argument("--query", action="store_true")
    a = ap.parse_args()
    if a.cmd == "master":
        LOGFILE = a.log
        Master(a.bind, a.secret).run()
    else:
        servers = get_list(a.host, a.game, a.secret)
        print("%d server(s) for %s" % (len(servers), a.game))
        for ip, port in servers:
            line = "%s:%d" % (ip, port)
            if a.query:
                q = query_server(ip, port)
                line += " | query: %s" % (q if q is not None else "no answer")
            print(line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
