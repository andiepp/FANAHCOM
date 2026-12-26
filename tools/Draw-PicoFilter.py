"""Draws the schematic of the active output filter of the Pico 2 W
(manual section 11.3.5) into docs/images/pico-output-filter.png.

    python tools/Draw-PicoFilter.py
"""
import os

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib.patches import Polygon, Rectangle

BASE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'docs')
LW = 1.5
INK = '#111111'

fig, ax = plt.subplots(figsize=(7.4, 2.95))
ax.set_aspect('equal')
ax.axis('off')


def wire(*points):
    xs, ys = zip(*points)
    ax.plot(xs, ys, color=INK, lw=LW, solid_capstyle='round', solid_joinstyle='miter')


def dot(x, y):
    ax.plot([x], [y], 'o', color=INK, ms=5)


def terminal(x, y):
    ax.plot([x], [y], 'o', mfc='white', mec=INK, mew=LW, ms=7, zorder=5)


def text(x, y, s, ha='center', va='center', size=9.5, weight='normal'):
    ax.text(x, y, s, ha=ha, va=va, fontsize=size, color=INK, fontweight=weight, linespacing=1.25)


def resistor(x0, x1, y, name, value):
    """A resistor (box) in a horizontal wire from x0 to x1."""
    mid, half = (x0 + x1) / 2, 0.6
    wire((x0, y), (mid - half, y))
    wire((mid + half, y), (x1, y))
    ax.add_patch(Rectangle((mid - half, y - 0.22), 2 * half, 0.44, fc='white', ec=INK, lw=LW, zorder=3))
    text(mid, y + 0.58, f'{name}  {value}')


def cap_horizontal(x0, x1, y, name, value):
    mid, gap, plate = (x0 + x1) / 2, 0.11, 0.42
    wire((x0, y), (mid - gap, y))
    wire((mid + gap, y), (x1, y))
    wire((mid - gap, y - plate), (mid - gap, y + plate))
    wire((mid + gap, y - plate), (mid + gap, y + plate))
    text(mid, y + 0.78, f'{name}  {value}')


def cap_vertical(x, y0, y1, name, value):
    mid, gap, plate = (y0 + y1) / 2, 0.11, 0.42
    wire((x, y0), (x, mid + gap))
    wire((x, mid - gap), (x, y1))
    wire((x - plate, mid + gap), (x + plate, mid + gap))
    wire((x - plate, mid - gap), (x + plate, mid - gap))
    text(x - 0.62, mid, f'{name}\n{value}', ha='right')


SIG, RAIL = 0.0, -2.7          # the signal line and the ground rail
INV = 1.2                      # the inverting input
OUT = 0.6                      # the output of the amplifier
FB, TOP = 2.4, 3.6             # the feedback wire and the wire of C1

# input, the two resistors and the capacitor to ground
terminal(0, SIG)
text(-0.3, SIG, 'GP2\n(physical pin 4)', ha='right')
resistor(0, 3, SIG, 'R1', '10 kΩ')
resistor(3, 6, SIG, 'R2', '10 kΩ')
wire((6, SIG), (7, SIG))
dot(3, SIG)
dot(6, SIG)
cap_vertical(6, SIG, RAIL, 'C2', '4.7 nF')
dot(6, RAIL)

# the amplifier
ax.add_patch(Polygon([(7, 1.8), (7, -0.6), (9.2, OUT)], closed=True, fc='white', ec=INK, lw=LW, zorder=3))
text(7.32, INV, '−', size=12)
text(7.32, SIG, '+', size=11)
text(8.75, -0.75, '¼ MCP6024', ha='left', size=9)
wire((8, 1.25), (8, 1.85))
text(8.12, 1.95, '+5 V', ha='left', size=9)
wire((8, -0.05), (8, RAIL))
dot(8, RAIL)

# output, feedback and the capacitor to the output
wire((9.2, OUT), (10, OUT))
dot(10, OUT)
wire((10, OUT), (10, TOP))
wire((10, FB), (6.5, FB), (6.5, INV), (7, INV))
dot(10, FB)
wire((3, SIG), (3, TOP))
cap_horizontal(3, 10, TOP, 'C1', '10 nF')
resistor(10, 13, OUT, 'R3', '100 Ω')
terminal(13, OUT)
text(13.3, OUT, 'to the\noscilloscope', ha='left')

# ground
wire((0, RAIL), (13, RAIL))
terminal(0, RAIL)
terminal(13, RAIL)
text(-0.3, RAIL, 'GND\n(physical pin 3)', ha='right')
text(13.3, RAIL, 'the oscilloscope\'s\nground', ha='left')

ax.set_xlim(-3.5, 17.0)
ax.set_ylim(-3.45, 4.7)
fig.subplots_adjust(left=0, right=1, top=1, bottom=0)
fig.savefig(os.path.join(BASE, 'images', 'pico-output-filter.png'), dpi=200, facecolor='white')
