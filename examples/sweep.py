"""FANAHCOM example: the overshoot of a step response against the damping.

Patch: sweep.acpatch. P2 (digital) = 2*zeta*omega/100 = 0.4*pi*zeta, the step goes to 0.4 MU;
each single run is IC 1 ms, OP 0.2 s, and S1's peak is the overshoot. Run it in the IDE's Python
window, or from a terminal while the IDE runs.
"""
import math
import os

from fanahcom import Board

HERE = os.path.dirname(os.path.abspath(__file__))
X_END = 0.4

b = Board.connect()
b.load(os.path.join(HERE, "sweep.acpatch"))
print(f"{b.machine}: zeta, x_max/x_end, theory")
zetas, measured, theory = [], [], []
for k in range(1, 16):
    zeta = 0.05 * k
    b.pot["P2"] = 0.4 * math.pi * zeta
    r = b.single(ic=0.001, op=0.2, capture=False)
    zetas.append(zeta)
    measured.append(r.peak["S1"] / X_END)
    theory.append(1 + math.exp(-math.pi * zeta / math.sqrt(1 - zeta * zeta)))
    print(f"{zeta:5.2f}  {measured[-1]:8.4f}  {theory[-1]:8.4f}")
worst = max(abs(m - t) for m, t in zip(measured, theory))
print(f"largest difference from the theory: {worst:.4f}")

if not os.environ.get("FANAHCOM_NO_PLOT"):
    try:
        import matplotlib.pyplot as plt
    except ImportError:
        plt = None
    if plt is not None:
        plt.plot(zetas, theory, "-", label="1 + exp(-πζ/√(1-ζ²))")
        plt.plot(zetas, measured, "o", label=f"FANAHCOM ({b.machine})")
        plt.xlabel("damping ζ")
        plt.ylabel("x_max / x_end")
        plt.legend()
        plt.grid(True)
        plt.show()
