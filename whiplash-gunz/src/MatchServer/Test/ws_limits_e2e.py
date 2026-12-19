#!/usr/bin/env python3
"""End-to-end checks for the WebSocket resource limits of the native MatchServer.

Covers the message size limit, the unauthenticated connection cap and timeout, and
that all limits are off by default. It starts the server binary itself with a
temporary server.ini, so it needs a working directory that already holds the server
data files (the XML files and anything else the server loads at startup).

    pip install websocket-client
    python3 ws_limits_e2e.py --server build-matchserver-release/bin/MatchServer \
        --workdir /path/to/server/run/dir

Only plain WebSocket connections are used; no game protocol is spoken, so login
related behaviour (a login releasing its slot, failed login blocking) is covered by
the unit tests and has to be checked against a real client.
"""

import argparse
import os
import shutil
import subprocess
import sys
import time

import websocket

PORT = 6032
URL = "ws://127.0.0.1:%d/" % PORT

failures = 0


def check(name, condition, detail=""):
    global failures
    print(("PASS  " if condition else "FAIL  ") + name + (("  (" + detail + ")") if detail else ""))
    if not condition:
        failures += 1


class Server:
    def __init__(self, binary, workdir, security_lines):
        self.binary = os.path.abspath(binary)
        self.workdir = workdir
        self.security_lines = security_lines
        self.proc = None

    def __enter__(self):
        ini_path = os.path.join(self.workdir, "server.ini")
        with open(ini_path) as f:
            text = f.read()
        marker = "[SECURITY]"
        if marker not in text:
            text += "\n[SECURITY]\n"
        text = text.replace(marker, marker + "\n" + "\n".join(self.security_lines), 1)
        with open(ini_path, "w") as f:
            f.write(text)
        self.log = open(os.path.join(self.workdir, "e2e_server.log"), "w")
        self.proc = subprocess.Popen([self.binary], cwd=self.workdir, stdout=self.log,
                                     stderr=subprocess.STDOUT)
        for _ in range(100):
            time.sleep(0.2)
            try:
                websocket.create_connection(URL, timeout=1).close()
                return self
            except Exception:
                pass
        raise RuntimeError("server did not start; see e2e_server.log")

    def __exit__(self, *args):
        self.proc.terminate()
        self.proc.wait(timeout=10)
        self.log.close()


def is_closed(ws, wait=1.0):
    """True if the server has closed the connection, False if it is still open."""
    ws.settimeout(wait)
    try:
        # recv() returns an empty value when the server sent a close frame.
        return ws.recv() in ("", b"", None)
    except websocket.WebSocketTimeoutException:
        return False
    except Exception:
        return True


def close_code(ws, wait=2.0):
    """Returns the close code the server sent, or None."""
    ws.settimeout(wait)
    try:
        while True:
            frame = ws.recv_frame()
            if frame.opcode == websocket.ABNF.OPCODE_CLOSE:
                data = frame.data
                return int.from_bytes(data[:2], "big") if len(data) >= 2 else None
    except Exception:
        return None


def send_binary(ws, size):
    try:
        ws.send_binary(b"\x01" + b"\x00" * (size - 1))
    except Exception:
        pass


def test_defaults(binary, workdir):
    print("== defaults (all limits 0)")
    with Server(binary, workdir, []):
        conns = [websocket.create_connection(URL, timeout=3) for _ in range(60)]
        time.sleep(5)
        check("60 idle connections are all kept for 5 s", not any(is_closed(c, 0.1) for c in conns))
        big = websocket.create_connection(URL, timeout=3)
        send_binary(big, 1024 * 1024)
        check("a 1 MiB message is not refused as too big", close_code(big) != 1009)
        for c in conns:
            c.close()


def test_message_size(binary, workdir):
    print("== WSMaxMessageBytes=65536")
    with Server(binary, workdir, ["WSMaxMessageBytes=65536"]):
        over = websocket.create_connection(URL, timeout=3)
        send_binary(over, 65536 + 1024)
        check("a message over the limit is closed with 'message too big'", close_code(over) == 1009)

        under = websocket.create_connection(URL, timeout=3)
        send_binary(under, 60000)
        check("a message under the limit is not refused as too big", close_code(under) != 1009)

        ok = websocket.create_connection(URL, timeout=3)
        check("the server still accepts new connections", not is_closed(ok, 0.5))
        ok.close()


def test_unauthenticated_cap(binary, workdir):
    print("== MaxUnauthenticatedConnections=3")
    with Server(binary, workdir, ["MaxUnauthenticatedConnections=3"]):
        held = [websocket.create_connection(URL, timeout=3) for _ in range(3)]
        time.sleep(0.5)
        check("three connections are accepted", not any(is_closed(c, 0.2) for c in held))

        extra = websocket.create_connection(URL, timeout=3)
        check("a fourth connection is closed", is_closed(extra, 2.0))

        held[0].close()
        time.sleep(1.0)
        again = websocket.create_connection(URL, timeout=3)
        check("closing a connection frees a slot", not is_closed(again, 1.0))
        again.close()

        # A burst well over the limit never lets the count exceed it.
        burst = []
        for _ in range(20):
            try:
                burst.append(websocket.create_connection(URL, timeout=3))
            except Exception:
                pass
        time.sleep(1.0)
        open_count = sum(1 for c in burst + held[1:] if not is_closed(c, 0.1))
        check("at most 3 connections stay open during a burst", open_count <= 3,
              "open=%d" % open_count)
        for c in burst + held:
            try:
                c.close()
            except Exception:
                pass


def test_timeout(binary, workdir):
    print("== UnauthenticatedTimeoutSeconds=3")
    with Server(binary, workdir, ["UnauthenticatedTimeoutSeconds=3"]):
        conn = websocket.create_connection(URL, timeout=3)
        start = time.time()
        check("the connection is open at first", not is_closed(conn, 1.0))
        closed_after = None
        while time.time() - start < 10:
            if is_closed(conn, 0.5):
                closed_after = time.time() - start
                break
        check("an idle connection is disconnected after the timeout",
              closed_after is not None and 2.5 <= closed_after <= 6.0,
              "closed after %s s" % (None if closed_after is None else round(closed_after, 1)))


def test_timeout_and_cap_release(binary, workdir):
    print("== cap 2 with timeout 3: timed out connections free their slots")
    with Server(binary, workdir, ["MaxUnauthenticatedConnections=2", "UnauthenticatedTimeoutSeconds=3"]):
        a = websocket.create_connection(URL, timeout=3)
        b = websocket.create_connection(URL, timeout=3)
        time.sleep(0.5)
        c = websocket.create_connection(URL, timeout=3)
        check("a third connection is refused while two are waiting", is_closed(c, 1.5))
        time.sleep(5)
        d = websocket.create_connection(URL, timeout=3)
        check("after the timeout the slots are free again", not is_closed(d, 1.0))
        for x in (a, b, d):
            try:
                x.close()
            except Exception:
                pass


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", required=True, help="path to the MatchServer binary")
    parser.add_argument("--workdir", required=True, help="directory with the server data files")
    args = parser.parse_args()

    original = os.path.join(args.workdir, "server.ini")
    backup = original + ".e2e-backup"
    shutil.copyfile(original, backup)
    try:
        for test in (test_defaults, test_message_size, test_unauthenticated_cap,
                     test_timeout, test_timeout_and_cap_release):
            shutil.copyfile(backup, original)
            test(args.server, args.workdir)
    finally:
        shutil.move(backup, original)

    print("\n%s" % ("all checks passed" if failures == 0 else "%d check(s) failed" % failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
