"""The examples (examples/*.py) on a SIM of their own: they run and give the results the manual shows.

    python -m unittest discover -s python/tests -v
"""
import os
import re
import subprocess
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
EXAMPLES = os.path.join(HERE, "..", "..", "examples")
EXE = os.environ.get("FANAHCOM_IDE") or os.path.join(
    HERE, "..", "..", "analog", "ide", "AnalogComputer.Ide", "bin", "Release", "net10.0-windows", "FANAHCOM.exe")


def run(script):
    env = dict(os.environ, FANAHCOM_SIM="1", FANAHCOM_NO_PLOT="1", FANAHCOM_IDE=os.path.abspath(EXE),
               PYTHONPATH=os.path.dirname(HERE) + os.pathsep + os.environ.get("PYTHONPATH", ""))
    p = subprocess.run([sys.executable, os.path.join(EXAMPLES, script)], env=env, capture_output=True,
                       text=True, timeout=300)
    assert p.returncode == 0, p.stdout + p.stderr
    return p.stdout


class TestExamples(unittest.TestCase):
    def test_sweep_follows_the_theory(self):
        out = run("sweep.py")
        worst = float(re.search(r"largest difference from the theory: ([0-9.]+)", out).group(1))
        self.assertLess(worst, 1e-3, out)

    def test_shooting_hits_the_target(self):
        out = run("shoot.py")
        m = re.search(r"V\(0\) = ([0-9.]+), X\(0.4 s\) = ([0-9.]+)", out)
        self.assertAlmostEqual(float(m.group(1)), 0.36987, delta=1e-4, msg=out)
        self.assertAlmostEqual(float(m.group(2)), 0.75, delta=1e-4, msg=out)
        diff = float(re.search(r"difference ([0-9.]+)", out).group(1))
        self.assertLess(diff, 1e-4, out)

    def test_controller_reaches_the_set_point(self):
        out = run("control.py")
        y = float(re.search(r"y = ([-0-9.]+)", out).group(1))
        self.assertAlmostEqual(y, 0.5, delta=0.01, msg=out)
        over = float(re.search(r"overshoot ([-+0-9.]+)%", out).group(1))
        self.assertTrue(5 < over < 35, out)


if __name__ == "__main__":
    unittest.main()
