# analog — the analog machine and the IDE

The analog machine of FANAHCOM and the IDE, from FANACOM 1.3.1 (with the MAX1000 accelerometer of FANACOM 1.4): the engine library and its tests
(`engine`), the IDE and its panel library and tests (`ide`), the FPGA engine and its testbenches
(`fpga`; FANAHCOM builds it with `../hybrid/build_hw.tcl`), the IDE's manual (`docs`, built by
`tools/Build-Manual.py`).

FANAHCOM's additions here: digital inputs and digital potentiometers, the Forth window and the
Python window, the script server (`--serve`), the FANAHCOM examples. The IDE builds as
`FANAHCOM.exe`; it still drives a MAX1000 entry board that runs FANACOM.

FANAHCOM's own manual is [../docs/Manual.md](../docs/Manual.md).
