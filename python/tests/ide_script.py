"""The IDE's Python test (FANAHCOM.exe --pythontest ide_script.py result.txt): the Python window runs
this script with the IDE's connection in its environment and the package from beside the IDE."""
import os

import fanahcom
from fanahcom import Board

here = os.path.dirname(os.path.abspath(__file__))
b = Board.connect()
assert b.info["host"] == "ide", b.info
print("package", os.path.dirname(fanahcom.__file__))
print("machine", b.machine)
b.load(os.path.join(here, "d0_p1_i1.acpatch"))
assert b.names == ["D0", "I1", "P1", "R1"], b.names
b.d["D0"] = 0.25
b.pot["P1"] = 0.6
r = b.single(ic=0.001, op=0.002)
print("I1", r["I1"], "samples", len(r.capture.t))
assert abs(r["I1"] + 0.17) < 1e-6, r["I1"]
assert abs(b.get("P1") - 0.6) < 1e-12
print("IDE PASS")
