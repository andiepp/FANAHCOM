"""Tests of the package fanahcom (design 5): against the SIM always, against the board when
FANAHCOM_TEST_PORT names its serial port (the IDE must not hold it then).

    python -m unittest discover -s python/tests -v

The windowless host is the IDE's executable: FANAHCOM_IDE, else the build output beside this tree.
The patch (d0_p1_i1.acpatch, written by hybrid/tools/HybridCheck --patch): R1 -> P1 -> I1 and
D0 -> I1, I1 with time scale 100, so a single run ends at I1 = -100 (P1 + D0) OP.
"""

import os
import sys
import unittest

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))

from fanahcom import Board, FanahcomError  # noqa: E402

PATCH = os.path.join(HERE, "d0_p1_i1.acpatch")
EXE = os.environ.get("FANAHCOM_IDE") or os.path.join(
    HERE, "..", "..", "analog", "ide", "AnalogComputer.Ide", "bin", "Release", "net10.0-windows", "FANAHCOM.exe")
PORT = os.environ.get("FANAHCOM_TEST_PORT")


def expected(p1, d0, op):
    return -100 * (p1 + d0) * op


class Machine:
    """The tests of one machine; the classes below give it the SIM or the board."""

    board = None
    frames = (1e-6,)              # the SIM and the FPGA boards

    def setUp(self):
        self.b = type(self).board
        self.b.load(PATCH)

    def test_names_and_info(self):
        self.assertEqual(self.b.names, ["D0", "I1", "P1", "R1"])
        self.assertIn(self.b.frame_time, self.frames)
        self.assertEqual(self.b.mode, "ic")
        self.assertAlmostEqual(self.b.d["D0"], 0.1)

    def test_settings_keep_the_panel_limits(self):
        self.assertEqual(self.b.set("D0", 2), 1)
        self.assertEqual(self.b.set("D0", -3), -1)
        self.assertEqual(self.b.set("P1", 1.5), 1)
        self.b.d["D0"] = 0.3
        self.assertAlmostEqual(self.b.d["D0"], 0.3)

    def test_wrong_names_and_kinds_are_refused(self):
        with self.assertRaisesRegex(FanahcomError, "X9 is not on the panel"):
            self.b.set("X9", 0.1)
        with self.assertRaisesRegex(FanahcomError, "not a digital input"):
            self.b.d["P1"] = 0.1
        with self.assertRaisesRegex(FanahcomError, "no setting a script can change"):
            self.b.set("I1", 0.1)
        with self.assertRaisesRegex(FanahcomError, "no value"):
            self.b.value["X9"]

    def test_single_run_with_digital_input_and_pot(self):
        self.b.d["D0"] = 0.25
        self.b.pot["P1"] = 0.6
        r = self.b.single(ic=0.001, op=0.002)
        self.assertAlmostEqual(r["I1"], expected(0.6, 0.25, 0.002), delta=1e-6)
        self.assertAlmostEqual(self.b.state["I1"], r["I1"], delta=1e-9)
        self.assertEqual(self.b.mode, "hold")
        self.assertFalse(r.overload)
        self.assertFalse(self.b.overload)
        self.assertAlmostEqual(r.peak["I1"], abs(r["I1"]), delta=1e-6)
        # the sweep: I1 a ramp from 0 to its end, D0 constant
        c = r.capture
        self.assertEqual(sorted(c.keys()), ["D0", "I1"])
        self.assertEqual(len(c.t), len(c["I1"]))
        self.assertGreater(len(c.t), min(1000, 0.9 * 0.002 / self.b.frame_time))
        self.assertAlmostEqual(c["I1"][-1], r["I1"], delta=1e-3)
        self.assertTrue(np.all(np.diff(c["I1"]) <= 0))
        self.assertTrue(np.allclose(c["D0"], 0.25, atol=1e-6))
        slope = np.polyfit(c.t, c["I1"], 1)[0]
        self.assertAlmostEqual(slope, -100 * 0.85, delta=0.5)

    def test_a_second_run_follows_a_change(self):
        self.b.d["D0"] = 0.25
        self.b.pot["P1"] = 0.6
        self.b.single(ic=0.001, op=0.002)
        self.b.pot["P1"] = 0.2
        r = self.b.single(ic=0.001, op=0.002)
        self.assertAlmostEqual(r["I1"], expected(0.2, 0.25, 0.002), delta=1e-6)

    def test_overload(self):
        self.b.d["D0"] = 1
        self.b.pot["P1"] = 1
        r = self.b.single(ic=0.001, op=0.01)
        self.assertTrue(r.overload)
        self.assertIn("I1", r.overloads)

    def test_modes(self):
        self.b.d["D0"] = 0.5
        self.b.pot["P1"] = 0.5
        self.b.op()
        self.assertIn(self.b.mode, ("op", "hold"))
        self.b.hold()
        self.assertEqual(self.b.mode, "hold")
        self.b.ic()
        self.assertEqual(self.b.mode, "ic")
        self.assertAlmostEqual(self.b.value["I1"], 0, delta=1e-6)

    def test_scope_channels_and_window(self):
        self.b.scope(["I1"], window=0.001)
        r = self.b.single(ic=0.001, op=0.002)
        self.assertEqual(list(r.capture.keys()), ["I1"])
        self.assertAlmostEqual(r.capture.length, 0.001)
        with self.assertRaisesRegex(FanahcomError, "Q7 is not on the panel"):
            self.b.scope(["Q7"])


class TestSim(Machine, unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.board = Board.connect(sim=True, exe=EXE)
        assert cls.board.machine.startswith("SIM")

    @classmethod
    def tearDownClass(cls):
        cls.board.close()


@unittest.skipUnless(PORT, "set FANAHCOM_TEST_PORT to the board's serial port")
class TestBoard(Machine, unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.board = Board.connect(port=PORT, exe=EXE)
        assert cls.board.hybrid, "not a FANAHCOM board"
        if any(n in cls.board.machine.upper() for n in ("PICO", "TEENSY")):
            cls.frames = (2e-6, 5e-6, 1e-5, 2e-5, 5e-5, 1e-4)      # software boards: chosen from the patch's size

    @classmethod
    def tearDownClass(cls):
        cls.board.close()

    def test_board_equals_the_sim(self):
        """The same runs on the board and in the SIM (the bit-exact model): values and sweeps."""
        with Board.connect(sim=True, exe=EXE) as sim:
            sim.load(PATCH)
            for p1, d0 in ((0.6, 0.25), (0.3, -0.4), (0.9, 0.05)):
                runs = []
                for m in (self.b, sim):
                    m.d["D0"] = d0
                    m.pot["P1"] = p1
                    runs.append(m.single(ic=0.001, op=0.002))
                board, model = runs
                self.assertAlmostEqual(board["I1"], model["I1"], delta=1e-6, msg=f"P1 {p1}, D0 {d0}")
                t = board.capture.t         # a software board's frame is longer than the SIM's: compared by time
                self.assertGreater(len(t), min(1000, 0.9 * 0.002 / self.b.frame_time))
                at = np.interp(t, model.capture.t, model.capture["I1"])
                self.assertLess(np.max(np.abs(board.capture["I1"] - at)), 2e-3)


if __name__ == "__main__":
    unittest.main()
