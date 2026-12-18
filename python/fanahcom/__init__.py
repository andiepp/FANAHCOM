"""fanahcom: Python scripts for FANAHCOM, the hybrid computer (design 5).

The analog machine as the FANAHCOM IDE shows it, SIM or board, with the same names as the
Forth words:

    from fanahcom import Board
    b = Board.connect()                 # the running IDE (else its windowless host on the board)
    b.load("oscillator.acpatch")        # a patch from the IDE, with its name table
    b.d["D0"] = 0.25                    # a digital input, in MU
    b.pot["P3"] = 0.4                   # a potentiometer
    r = b.single(ic=0.01, op=1.0)       # a single run; returns when it is in HOLD
    x = r.capture["I1"]                 # a scope channel as a numpy array
    print(b.state["I1"], b.cmp["C1"], b.overload)

Values are machine units (MU, -1 ... +1); times are seconds of machine time.
"""

import os

import numpy as np

from ._link import FanahcomError, Link, read_ide_info

__all__ = ["Board", "Run", "Capture", "FanahcomError"]
__version__ = "1.3.1"


class Capture:
    """The scope's sweep: its channels by element name (numpy arrays) and the time axis t."""

    def __init__(self, data):
        self.dt = float(data["dt"])
        self.length = float(data["length"])
        self.channels = {name: np.asarray(v, dtype=float) for name, v in data["channels"].items()}
        n = int(data["count"])
        self.t = np.arange(n) * self.dt

    def __getitem__(self, name):
        try:
            return self.channels[name]
        except KeyError:
            raise KeyError(f"{name} is not on the scope (channels: {', '.join(self.channels) or 'none'})") from None

    def __contains__(self, name):
        return name in self.channels

    def __iter__(self):
        return iter(self.channels)

    def keys(self):
        return self.channels.keys()

    def __repr__(self):
        return f"Capture({len(self.t)} samples every {self.dt:g} s: {', '.join(self.channels)})"


class Run:
    """A finished single run: the values it ended with, peaks, overloads and the scope's sweep."""

    def __init__(self, reading, capture):
        self.values = dict(reading["values"])
        self.peak = dict(reading["peak"])
        self.overloads = {n for n, o in reading["overload"].items() if o}
        self.overload = bool(reading["any_overload"])
        self.run_time = float(reading["run_time"])
        self.capture = capture

    def __getitem__(self, name):
        return self.values[name]

    def __repr__(self):
        return f"Run({self.run_time:g} s, overload={self.overload}, {len(self.values)} values)"


class _Settings:
    """b.d[...], b.pot[...], b.input[...]: settings of the panel's elements."""

    def __init__(self, board, kinds, what):
        self._board = board
        self._kinds = kinds
        self._what = what

    def _check(self, name):
        kind = self._board._kind(name)
        if kind not in self._kinds:
            raise FanahcomError(f"{name} is a {kind}, not {self._what}")

    def __getitem__(self, name):
        self._check(name)
        return self._board.get(name)

    def __setitem__(self, name, value):
        self._check(name)
        self._board.set(name, value)


class _Values:
    """b.value[...], b.state[...], b.peak[...], b.cmp[...]: read from the machine now."""

    def __init__(self, board, field, convert=float):
        self._board = board
        self._field = field
        self._convert = convert

    def __getitem__(self, name):
        return self._convert(self._board.read([name])[self._field][name])


class Board:
    """The analog machine the IDE shows (or its windowless host): SIM or the board."""

    def __init__(self, link):
        self._link = link
        self._info = None
        self.d = _Settings(self, {"digital"}, "a digital input")
        self.pot = _Settings(self, {"potentiometer"}, "a potentiometer")
        self.input = _Settings(self, {"input", "digital"}, "an input")
        self.switch = _Settings(self, {"switch"}, "a switch")
        self.value = _Values(self, "values")
        self.state = _Values(self, "values")
        self.peak = _Values(self, "peak")
        self.cmp = _Values(self, "values", lambda v: v > 0)
        self.refresh()

    # ---- connecting -------------------------------------------------------------------------

    @classmethod
    def connect(cls, port=None, sim=False, exe=None):
        """The machine for this script.

        No arguments: the IDE that started the script (its Python window), else the running IDE,
        else the IDE's windowless host on the board (port found by its USB id, or given).
        sim=True (or the environment variable FANAHCOM_SIM set): a SIM of its own (the windowless
        host), whatever the IDE shows.
        port="COMx": the board on that port through the windowless host (the IDE must not hold it).
        exe: the IDE's FANAHCOM.exe for the windowless host (default: FANAHCOM_IDE, the running IDE's,
        or the IDE this package was installed with).
        """
        if not sim and port is None and os.environ.get("FANAHCOM_SIM"):
            sim = True              # a script meant for the board, tried on a SIM of its own
        if not sim and port is None:
            server = os.environ.get("FANAHCOM_SERVER")
            token = os.environ.get("FANAHCOM_TOKEN")
            if server and token:
                host, _, p = server.rpartition(":")
                return cls(Link(host, p, token))
            ide = read_ide_info()
            if ide is not None:
                return cls(Link("127.0.0.1", ide["port"], ide["token"]))
        exe = exe or os.environ.get("FANAHCOM_IDE") or (read_ide_info() or {}).get("exe") or _beside_ide()
        if not sim and port is None:
            port = find_board()
            if port is None:
                raise FanahcomError("no running IDE, and pyserial is needed to find the board: give port=, or sim=True")
        return cls(Link.start(exe, board_port=None if sim else port))

    def close(self):
        self._link.close()

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    # ---- the patch ----------------------------------------------------------------------------

    def refresh(self):
        """Reads the machine's patch, names and settings again (after a change in the IDE)."""
        self._info = self._link.ask("info")
        self._kinds = {e["name"]: e["kind"] for e in self._info["elements"]}
        return self._info

    @property
    def info(self):
        return self._info

    @property
    def machine(self):
        """'SIM', or the board and its port."""
        return self._info["machine"]

    @property
    def hybrid(self):
        """True on a FANAHCOM board (Forth cores beside the engine)."""
        return bool(self._info["hybrid"])

    @property
    def names(self):
        return [e["name"] for e in self._info["elements"]]

    @property
    def frame_time(self):
        return self._info["frame_time"]

    def _kind(self, name):
        if name not in self._kinds:
            self.refresh()
        if name not in self._kinds:
            raise FanahcomError(f"{name} is not on the panel")
        return self._kinds[name]

    def load(self, path):
        """Shows and applies a patch file (.acpatch) in IC; returns the machine's info."""
        self._info = self._link.ask("load", path=os.path.abspath(path))
        self._kinds = {e["name"]: e["kind"] for e in self._info["elements"]}
        return self._info

    def set(self, name, value, settle=True):
        """A potentiometer, digital input, input or switch, as on the panel; returns the value set.

        settle=False returns at once, without waiting until a read shows the new value (about
        70 ms): for a controller's loop that sets a value every few tens of milliseconds.
        """
        return self._link.ask("set", name=name, value=float(value), settle=bool(settle))["value"]

    def get(self, name):
        return self._link.ask("get", name=name)["value"]

    def scope(self, channels=None, window=None):
        """The scope's channels (up to 4 element names) and time base (0: the OP time)."""
        args = {}
        if channels is not None:
            args["channels"] = list(channels)
        if window is not None:
            args["window"] = float(window)
        return self._link.ask("scope", **args)

    # ---- modes and runs -----------------------------------------------------------------------

    def ic(self):
        self._link.ask("mode", mode="ic")

    def op(self):
        self._link.ask("mode", mode="op")

    def hold(self):
        self._link.ask("mode", mode="hold")

    def single(self, ic=None, op=None, timeout=None, capture=True):
        """A single run (IC for ic seconds, OP for op seconds, then HOLD); returns the finished Run."""
        args = {"kind": "single", "wait": True}
        if ic is not None:
            args["ic_time"] = float(ic)
        if op is not None:
            args["op_time"] = float(op)
        if timeout is not None:
            args["timeout"] = float(timeout)
        seconds = (ic if ic is not None else self._info["ic_time"]) + (op if op is not None else self._info["op_time"])
        self._link.set_timeout(60 + 3 * seconds + (timeout or 0))
        try:
            reading = self._link.ask("run", **args)
        finally:
            self._link.set_timeout(30)
        self._info["ic_time"] = ic if ic is not None else self._info["ic_time"]
        self._info["op_time"] = op if op is not None else self._info["op_time"]
        return Run(reading, self.capture() if capture else None)

    def rep(self, ic=None, op=None):
        """Repetitive operation: IC and OP in turn until another mode is set."""
        args = {"kind": "rep"}
        if ic is not None:
            args["ic_time"] = float(ic)
        if op is not None:
            args["op_time"] = float(op)
        self._link.ask("run", **args)

    def wait(self, timeout=60.0):
        """Until the machine holds (a run that ended, or a halt on overload); returns the reading."""
        self._link.set_timeout(timeout + 30)
        try:
            return self._link.ask("wait", timeout=float(timeout))
        finally:
            self._link.set_timeout(30)

    # ---- reading ------------------------------------------------------------------------------

    def read(self, names=None):
        """Values, peaks and overloads now (all, or the names given), with the mode and run time."""
        return self._link.ask("read", **({} if names is None else {"names": list(names)}))

    @property
    def overload(self):
        """True when any element overloaded in this run."""
        return bool(self.read([])["any_overload"])

    @property
    def mode(self):
        return self.read([])["mode"]

    def capture(self):
        """The scope's newest sweep."""
        return Capture(self._link.ask("capture"))

    def __repr__(self):
        return f"Board({self.machine}, {self._info.get('title') or 'no title'})"


def _beside_ide():
    """The IDE's executable when this package is the copy beside it (the IDE's python folder)."""
    exe = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "FANAHCOM.exe")
    return exe if os.path.exists(exe) else None


def find_board():
    """The Arty Z7's serial port, by its USB id (FTDI 0403:6010); None when pyserial is missing."""
    try:
        from serial.tools import list_ports
    except ImportError:
        return None
    ports = sorted(p.device for p in list_ports.comports() if p.vid == 0x0403 and p.pid == 0x6010)
    if not ports:
        raise FanahcomError("no Arty Z7 found on USB: give port=, or sim=True for the SIM")
    return ports[0]
