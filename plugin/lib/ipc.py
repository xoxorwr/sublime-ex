"""Datagram sockets to and from the hook."""
import os
import socket
import threading

import sublime

_sock = None


def send(msg):
    path = os.environ.get("STMOD_HOOK_SOCKET")
    if not path:
        return False
    with socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM) as s:
        try:
            s.sendto(msg.encode("utf-8", "replace"), path)
            return True
        except OSError:
            return False


def _receive(sock, handler):
    while True:
        try:
            msg = sock.recv(8192).decode("utf-8", "replace")
        except OSError:
            return
        if not msg:
            return
        sublime.set_timeout(lambda m=msg: handler(m))


def start(handler):
    global _sock
    path = os.environ.get("STMOD_SOCKET")
    if not path:
        return
    if os.path.exists(path):
        os.unlink(path)
    _sock = socket.socket(socket.AF_UNIX, socket.SOCK_DGRAM)
    _sock.bind(path)
    os.chmod(path, 0o600)
    threading.Thread(target=_receive, args=(_sock, handler), daemon=True).start()


def stop():
    global _sock
    if not _sock:
        return
    try:
        _sock.shutdown(socket.SHUT_RDWR)
    except OSError:
        pass
    _sock.close()
    _sock = None
    try:
        os.unlink(os.environ["STMOD_SOCKET"])
    except OSError:
        pass
