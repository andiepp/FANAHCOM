# fanahcom — Python scripts for FANAHCOM

The package `fanahcom` drives FANAHCOM's analog machine from Python: the machine the FANAHCOM IDE
shows (its SIM, or the board it is connected to), with the same names as the patch panel and the
Forth words. It needs Python 3.9 or later with numpy; pyserial only to find the board by its USB id
when no IDE runs.

```python
from fanahcom import Board

b = Board.connect()                  # the running IDE (or the board through its program without a window)
b.load("d0_p1_i1.acpatch")           # a patch file, shown and applied in IC
b.d["D0"] = 0.25                     # a digital input, MU
b.pot["P1"] = 0.6                    # a potentiometer, 0 ... 1
r = b.single(ic=0.001, op=0.002)     # a single run; returns when the machine holds
print(r["I1"], r.overload)
x = r.capture["I1"]                  # a scope channel as a numpy array; r.capture.t is the time axis
```

## How it reaches the machine

The IDE owns the board's serial port. While it runs it serves scripts on a local connection
(TCP on 127.0.0.1 only, with a token), published in the file `script-server.json` beside the IDE's
`FANAHCOM.exe` (in the user's local application data only when the IDE's folder cannot be
written). A script finds it through the package copy in the IDE's `python` folder, or through the
environment variable `FANAHCOM_IDE` (the IDE's `FANAHCOM.exe`). The IDE compiles the patch, so a script loads the same `.acpatch`
files the IDE saves.

`Board.connect()` takes, in this order:

1. the IDE that started the script (its Python window passes the connection in the environment),
2. the running IDE,
3. the IDE's program without a window (`FANAHCOM.exe --serve`), on the board's serial port, for this
   script only. It needs the IDE's executable: `exe=`, or the environment variable `FANAHCOM_IDE`.

`Board.connect(sim=True)` always starts a SIM of its own; `Board.connect(port="…")` the board on
that port (which no IDE may hold then).

## Installing

The IDE carries the package beside its executable (folder `python`), and its Python window puts it
on the script's path. For a terminal or Jupyter:

```
pip install <that folder or this one>
```

## Tests

```
python -m unittest discover -s python/tests -v
```

The tests run against a SIM of their own; with `FANAHCOM_TEST_PORT` set to the board's serial port
they also run on the board and compare its runs with the SIM's (the bit-exact model).
`tests/ide_script.py` is the IDE's own test: `FANAHCOM.exe --pythontest tests/ide_script.py result.txt`
runs it in the Python window through the IDE's connection.

The full description is in the IDE's manual, section 9.10.
