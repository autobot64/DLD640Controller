#!/usr/bin/env python3
"""Client for the camera's built-in `upgrade` service (TCP 19999, started by `upgrade -b` in /etc/init.d/S90app).

Protocol decoded from /bin/upgrade (static analysis only, NOT yet tested against a real camera):

  frame  = magic(4) type(4, big endian) length(4, big endian) reserved(4) payload
  magic  = 55 AA AA 55

  login request   type 0x80, length 0x24, payload = user[16] + password[20], NUL padded, one send()
  login reply     type 0x81, length 4,    payload = u32 BE: 0 = accepted, 1 = rejected (server closes)
  put file        type 0, length = 128 + N, payload = path[128] NUL padded + N bytes   (fopen "wb")
  run command     type 1, length = len(cmd) (max 1024), payload = command line
                  split on spaces and passed to execvp(): NO shell, no quoting, no pipes
  output          type 2, length = n, payload = stdout+stderr of the command
  status          type 3, payload = u32 BE: 0 = ok / exit code, 0xFFFFFFFF = failed

usage:
  upgrade_client.py HOST put LOCAL REMOTE
  upgrade_client.py HOST run "command args"
common options: -p PORT (19999)  -u USER (root)  -P PASSWORD
"""
import argparse
import socket
import struct
import sys

MAGIC = b"\x55\xaa\xaa\x55"
T_PUT, T_RUN, T_OUT, T_STATUS, T_LOGIN, T_LOGIN_REPLY = 0, 1, 2, 3, 0x80, 0x81


def frame(ftype, payload=b"", length=None):
    if length is None:
        length = len(payload)
    return MAGIC + struct.pack(">II", ftype, length) + b"\0\0\0\0" + payload


def recv_exact(sock, n):
    buf = b""
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            raise ConnectionError("connection closed")
        buf += chunk
    return buf


def read_frame(sock):
    hdr = recv_exact(sock, 16)
    if hdr[:4] != MAGIC:
        raise ValueError("bad magic %s" % hdr[:4].hex())
    ftype, length = struct.unpack(">II", hdr[4:12])
    # the daemon's status frames carry length 0x14 (header included) with a 4 byte payload,
    # data frames carry the payload length, so decide by type
    if ftype == T_OUT:
        payload = recv_exact(sock, length)
    elif ftype in (T_STATUS, T_LOGIN_REPLY):
        payload = recv_exact(sock, 4)
    else:
        payload = b""
    return ftype, payload


def login(sock, user, password):
    if len(user) > 15 or len(password) > 19:
        raise ValueError("user max 15 chars, password max 19 chars")
    payload = user.encode().ljust(16, b"\0") + password.encode().ljust(20, b"\0")
    sock.sendall(frame(T_LOGIN, payload, 0x24))  # must go out in one segment: the server does one recv()
    ftype, payload = read_frame(sock)
    if ftype != T_LOGIN_REPLY:
        raise ValueError("unexpected frame type 0x%x" % ftype)
    if struct.unpack(">I", payload)[0] != 0:
        raise PermissionError("login rejected")


def put(sock, local, remote):
    data = open(local, "rb").read()
    name = remote.encode()
    if len(name) > 127:
        raise ValueError("remote path too long")
    sock.sendall(frame(T_PUT, name.ljust(128, b"\0") + data))
    ftype, payload = read_frame(sock)
    status = struct.unpack(">I", payload)[0]
    return ftype == T_STATUS and status == 0


def run(sock, cmd, out=sys.stdout.buffer):
    if len(cmd) > 1023:
        raise ValueError("command too long")
    sock.sendall(frame(T_RUN, cmd.encode()))
    while True:
        ftype, payload = read_frame(sock)
        if ftype == T_OUT:
            out.write(payload)
            out.flush()
        elif ftype == T_STATUS:
            return struct.unpack(">I", payload)[0]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("host")
    ap.add_argument("action", choices=["put", "run"])
    ap.add_argument("args", nargs="+")
    ap.add_argument("-p", "--port", type=int, default=19999)
    ap.add_argument("-u", "--user", default="root")
    ap.add_argument("-P", "--password", required=True)
    a = ap.parse_args()
    with socket.create_connection((a.host, a.port), timeout=10) as s:
        login(s, a.user, a.password)
        if a.action == "put":
            ok = put(s, a.args[0], a.args[1])
            print("ok" if ok else "failed")
            return 0 if ok else 1
        status = run(s, " ".join(a.args))
        print("\n[exit status %d]" % status, file=sys.stderr)
        return 0 if status == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
