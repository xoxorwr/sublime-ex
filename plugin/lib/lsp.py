"""One language server: its process and the protocol (LSP, JSON over pipes). Knows nothing about views."""
import collections
import json
import os
import queue
import subprocess
import threading
import urllib.parse
import urllib.request

import sublime


def to_uri(path):
    if os.sep == "/":
        return "file://" + urllib.parse.quote(path)  # pathname2url has slashes of its own since Python 3.14
    return "file:" + urllib.request.pathname2url(path)


def to_path(uri):
    parts = urllib.parse.urlparse(uri)
    return os.path.normpath(urllib.request.url2pathname(parts.path)) if parts.scheme == "file" else ""


def _environment(extra):
    """Ours without what loads the mod."""
    env = {k: v for k, v in os.environ.items() if not k.startswith("STMOD_")}
    loaded = [p for p in env.pop("LD_PRELOAD", "").split(":") if p and not p.endswith("stmod.so")]
    if loaded:
        env["LD_PRELOAD"] = ":".join(loaded)
    env.update({k: str(v) for k, v in extra.items()})
    return env


class Server:
    """Calls back on the main thread. asked(method, params) answers its requests, told(method, params) gets the rest,
    ended(last lines of its log) comes once, unless we stopped it."""

    def __init__(self, argv, root, env, hello, ready, asked, told, ended):
        self.can = {}  # what it is able to do
        self.ready = False
        self._root, self._asked, self._told, self._ended = root, asked, told, ended
        self._calls, self._count, self._early = {}, 0, []
        self._out = queue.Queue()
        self._log = collections.deque(maxlen=20)
        self._stopped = False
        flags = {"creationflags": 0x08000000} if os.name == "nt" else {"start_new_session": True}  # without a console
        self._process = subprocess.Popen(argv, cwd=root, env=_environment(env), stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                         stderr=subprocess.PIPE, **flags)
        for job in (self._write, self._read, self._read_log):
            threading.Thread(target=job, daemon=True).start()

        def answered(result):
            self.can = (result or {}).get("capabilities", {})
            self.ready = True
            self._post({"method": "initialized", "params": {}})
            ready()
            for message in self._early:
                self._post(message)
            self._early = []

        self._call("initialize", hello, answered, self._post)

    # To the server

    def tell(self, method, params):
        self._send({"method": method, "params": params})

    def ask(self, method, params, done):
        """done(result), None if it fails. Returns a number for `cancel`."""
        return self._call(method, params, done, self._send)

    def cancel(self, number):
        if self._calls.pop(number, None):
            self.tell("$/cancelRequest", {"id": number})

    def stop(self):
        if self._stopped:
            return
        self._stopped = True
        self._calls.clear()
        if self.ready:
            self._call("shutdown", None, lambda _: None, self._post)
            self._post({"method": "exit"})
        self._out.put(None)

        def wait():
            try:
                self._process.wait(2)
            except subprocess.TimeoutExpired:
                self._process.kill()
                self._process.wait()
        threading.Thread(target=wait, daemon=False).start()

    def _call(self, method, params, done, send):
        self._count += 1
        self._calls[self._count] = done
        message = {"id": self._count, "method": method}
        if params is not None:
            message["params"] = params
        send(message)
        return self._count

    def _send(self, message):
        if self.ready:
            self._post(message)
        else:
            self._early.append(message)

    def _post(self, message):
        self._out.put(dict(message, jsonrpc="2.0"))

    # Threads

    def _write(self):
        pipe = self._process.stdin
        try:
            for message in iter(self._out.get, None):
                body = json.dumps(message, separators=(",", ":")).encode("utf-8", "replace")
                pipe.write(b"Content-Length: %d\r\n\r\n" % len(body) + body)
                pipe.flush()
            pipe.close()
        except (OSError, ValueError):
            pass

    def _read(self):
        pipe = self._process.stdout
        try:
            while True:
                size = 0
                for line in iter(pipe.readline, b"\r\n"):
                    if not line:
                        raise EOFError
                    name, _, value = line.partition(b":")
                    if name.strip().lower() == b"content-length":
                        size = int(value)
                message = json.loads(pipe.read(size).decode("utf-8", "replace"))
                sublime.set_timeout(lambda m=message: self._receive(m))
        except (EOFError, OSError, ValueError):
            pass
        if not self._stopped:  # it said something that is not the protocol, or is gone
            try:
                self._process.wait(1)
            except subprocess.TimeoutExpired:
                self._process.kill()
                self._process.wait()
        sublime.set_timeout(self._gone)

    def _read_log(self):
        for line in self._process.stderr:
            self._log.append(line.decode("utf-8", "replace").rstrip())

    # From the server

    def _receive(self, message):
        if self._stopped:
            return
        if "method" not in message:
            done = self._calls.pop(message.get("id"), None)
            if done:
                done(message.get("result"))
        elif "id" in message:
            answer = {"id": message["id"]}
            try:
                answer["result"] = self._asked(message["method"], message.get("params") or {})
            except NotImplementedError:
                answer["error"] = {"code": -32601, "message": "not supported"}
            self._post(answer)
        else:
            self._told(message["method"], message.get("params") or {})

    def _gone(self):
        if self._stopped:
            return
        self._stopped = True
        calls, self._calls = self._calls, {}
        for done in calls.values():
            done(None)
        self._ended([l for l in self._log if l])
