"""FANAHCOM example: the shooting method for a boundary value problem.

Patch: shooting.acpatch. The pendulum theta'' = -(g/L) sin theta, theta = pi*X, starts at X = 0 with
V(0) = D0 (V = X'/10); which V(0) brings it to X(0.4 s) = 0.75 (135 degrees)? Bisection on D0,
each shot a single run of 0.4 s; then the same problem integrated numerically for comparison.
"""
import math
import os

import numpy as np

from fanahcom import Board

HERE = os.path.dirname(os.path.abspath(__file__))
T, TARGET = 0.4, 0.75

b = Board.connect()
b.load(os.path.join(HERE, "shooting.acpatch"))
lo, hi = 0.0, 0.38
shots = []
for _ in range(20):
    mid = (lo + hi) / 2
    b.d["D0"] = mid
    r = b.single(ic=0.001, op=T)
    shots.append((mid, r.capture))
    if r["S1"] < TARGET:
        lo = mid
    else:
        hi = mid
v0 = (lo + hi) / 2
b.d["D0"] = v0
x_end = b.single(ic=0.001, op=T, capture=False)["S1"]
print(f"{b.machine}: V(0) = {v0:.6f}, X({T} s) = {x_end:.6f}")


def pendulum(v0, t_end, n=4000):
    """theta'' = -(2 pi)^2 sin theta in X = theta/pi, X' = 10 V: fourth-order Runge-Kutta."""
    w2 = (2 * math.pi) ** 2
    f = lambda y: np.array([y[1], -w2 * math.sin(math.pi * y[0]) / math.pi])
    y, h = np.array([0.0, 10 * v0]), t_end / n
    for _ in range(n):
        k1 = f(y); k2 = f(y + h / 2 * k1); k3 = f(y + h / 2 * k2); k4 = f(y + h * k3)
        y = y + h / 6 * (k1 + 2 * k2 + 2 * k3 + k4)
    return y[0]


lo, hi = 0.0, 0.38
for _ in range(40):
    mid = (lo + hi) / 2
    lo, hi = (mid, hi) if pendulum(mid, T) < TARGET else (lo, mid)
print(f"numerical:  V(0) = {(lo + hi) / 2:.6f} (difference {abs(v0 - (lo + hi) / 2):.6f})")

if not os.environ.get("FANAHCOM_NO_PLOT"):
    try:
        import matplotlib.pyplot as plt
    except ImportError:
        plt = None
    if plt is not None:
        for mid, c in shots:
            plt.plot(c.t, c["S1"], lw=0.8)
        plt.axhline(TARGET, color="k", ls="--")
        plt.axvline(T, color="k", ls=":")
        plt.xlabel("t / s")
        plt.ylabel("X = θ/π")
        plt.title("shots of the bisection")
        plt.show()
