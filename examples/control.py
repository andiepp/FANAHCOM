"""FANAHCOM example: a PI controller in Python for an analog plant.

Patch: plant.acpatch. Plant 1/((s+1)(2s+1)): u = D0, y = I2; D1 shows the set point w.
kp = 2, ki = 1 cancel the slow lag (closed loop s^2 + s + 1). The script reads y and sets u about
every 50 ms through the IDE, for 10 s of OP; the scope's sweep shows y, u and w.
"""
import os
import time

from fanahcom import Board

HERE = os.path.dirname(os.path.abspath(__file__))
KP, KI, PERIOD, SECONDS, W = 2.0, 1.0, 0.05, 10.0, 0.5


def clamp(x):
    return max(-1.0, min(1.0, x))


b = Board.connect()
b.load(os.path.join(HERE, "plant.acpatch"))
b.d["D0"] = 0
b.d["D1"] = 0
b.ic()
time.sleep(0.2)
b.d["D1"] = W
b.op()
s, steps = 0.0, 0
start = last = time.monotonic()
while (now := time.monotonic()) - start < SECONDS:
    dt, last = now - last, now
    e = W - b.value["I2"]
    s = clamp(s + KI * e * dt)
    b.set("D0", clamp(KP * e + s), settle=False)
    steps += 1
    time.sleep(max(0.0, PERIOD - (time.monotonic() - now)))
b.hold()
print(f"{b.machine}: {steps} steps in {time.monotonic() - start:.1f} s, "
      f"y = {b.value['I2']:.4f}, u = {b.value['D0']:.4f}")
c = b.capture()
y = c["I2"]
print(f"overshoot {max(y) / W - 1:+.1%} (s^2 + s + 1: +16.3 %)")

if not os.environ.get("FANAHCOM_NO_PLOT"):
    try:
        import matplotlib.pyplot as plt
    except ImportError:
        plt = None
    if plt is not None:
        for name, label in (("I2", "y"), ("D0", "u"), ("D1", "w")):
            plt.plot(c.t, c[name], label=label)
        plt.xlabel("t / s")
        plt.legend()
        plt.grid(True)
        plt.show()
