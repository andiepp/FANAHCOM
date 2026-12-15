"""The local connection to a FANAHCOM IDE, or to its windowless host (design 5, D6).

One JSON object per line over TCP on 127.0.0.1: first a hello with the server's token, then
requests {"id", "op", ...}, each answered by {"id", "ok", "result"} or {"id", "ok": false, "error"}.
"""

import json
import os
import socket
import subprocess
import sys
import tempfile
import time


class FanahcomError(Exception):
    """A request the machine refused, or a connection that failed."""


def info_files():
    """Where a running IDE publishes its connection: its data folder beside FANAHCOM.exe. The IDE
    named by FANAHCOM_IDE first, then the IDE this package is the copy of (its python folder), then
    the user's local application data (an IDE whose own folder cannot be written)."""
    folders = []
    ide = os.environ.get("FANAHCOM_IDE")
    if ide:
        folders.append(os.path.dirname(os.path.abspath(ide)))
    folders.append(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
    local = os.environ.get("LOCALAPPDATA")
    if local:
        folders.append(os.path.join(local, "FANAHCOM"))
    return [os.path.join(f, "script-server.json") for f in folders]


def _alive(pid):
    if not pid:
        return False
    if sys.platform == "win32":
        import ctypes
        handle = ctypes.windll.kernel32.OpenProcess(0x1000, False, int(pid))  # PROCESS_QUERY_LIMITED_INFORMATION
        if not handle:
            return False
        code = ctypes.c_ulong()
        ok = ctypes.windll.kernel32.GetExitCodeProcess(handle, ctypes.byref(code))
        ctypes.windll.kernel32.CloseHandle(handle)
        return bool(ok) and code.value == 259  # STILL_ACTIVE
    try:
        os.kill(int(pid), 0)
        return True
    except OSError:
        return False


def read_ide_info():
    """The running IDE's connection, or None."""
    for name in info_files():
        try:
            with open(name, encoding="utf-8") as f:
                info = json.load(f)
        except (OSError, ValueError):
            continue
        if _alive(info.get("pid")):
            return info
    return None


class Link:
    def __init__(self, host, port, token, process=None, timeout=30.0):
        self._process = process
        self._id = 0
        try:
            self._sock = socket.create_connection((host, int(port)), timeout=timeout)
        except OSError as e:
            raise FanahcomError(f"no FANAHCOM server on {host}:{port}: {e}") from None
        self._sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self._file = self._sock.makefile("rwb")
        self.hello = self._ask({"op": "hello", "token": token})

    @classmethod
    def start(cls, exe, board_port=None, timeout=30.0):
        """Starts the IDE's executable without a window (--serve) for this script and connects."""
        if not exe or not os.path.exists(exe):
            raise FanahcomError(
                "no FANAHCOM IDE to start: give exe=, or set FANAHCOM_IDE to the IDE's FANAHCOM.exe"
                + (f" (not found: {exe})" if exe else ""))
        fd, info = tempfile.mkstemp(prefix="fanahcom-", suffix=".json")
        os.close(fd)
        os.remove(info)
        args = [exe, "--serve", "--info", info]
        if board_port:
            args += ["--board", board_port]
        flags = getattr(subprocess, "CREATE_NO_WINDOW", 0)
        process = subprocess.Popen(args, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                   stderr=subprocess.DEVNULL, creationflags=flags)
        end = time.monotonic() + timeout
        while not os.path.exists(info):
            if process.poll() is not None:
                raise FanahcomError(f"the FANAHCOM host ended at once (exit code {process.returncode})")
            if time.monotonic() > end:
                process.kill()
                raise FanahcomError("the FANAHCOM host did not start")
            time.sleep(0.05)
        with open(info, encoding="utf-8") as f:
            data = json.load(f)
        os.remove(info)
        if "error" in data:
            process.wait(5)
            raise FanahcomError(data["error"])
        return cls("127.0.0.1", data["port"], data["token"], process=process)

    def _ask(self, request):
        self._id += 1
        request = dict(request, id=self._id)
        try:
            self._file.write((json.dumps(request) + "\n").encode("utf-8"))
            self._file.flush()
            line = self._file.readline()
        except OSError as e:
            raise FanahcomError(f"the connection to FANAHCOM failed: {e}") from None
        if not line:
            raise FanahcomError("FANAHCOM closed the connection")
        answer = json.loads(line)
        if not answer.get("ok"):
            raise FanahcomError(answer.get("error", "refused"))
        return answer.get("result")

    def ask(self, request, **args):
        """A request by name, its arguments by keyword."""
        if "op" in args:
            raise ValueError("'op' names the request; the OP time is op_time")
        return self._ask(dict(args, op=request))

    def set_timeout(self, seconds):
        self._sock.settimeout(seconds)

    def close(self):
        try:
            self._file.close()
            self._sock.close()
        except OSError:
            pass
        if self._process is not None:
            try:
                self._process.wait(10)
            except subprocess.TimeoutExpired:
                self._process.kill()
            self._process = None
