# forth — the Forth side of FANAHCOM

The two HF32 Forth cores, their kernel and tools, and the Forth app that the IDE opens as its
Forth window. This folder comes from ZYNQ-DualCore-FORTH32 4.2.1 (MIT); FANAHCOM added the
analog machine's words to the kernel (manual, section 5.26), and its ARM firmware and FPGA build
are in `../hybrid`.

| Folder | What |
|---|---|
| `rtl`, `constr` | the HF32 cores, the shared I/O bus, the peripherals, the pin constraints |
| `forth` | the kernel (`kernel.fs`), the same for both cores |
| `tools` | `hf32.py` (cross-compiler and instruction set simulator), the model checks, the manual PDFs (`manual_pdf.py`), the word help (`make_word_help.py`) |
| `sim` | the RTL testbenches and their sessions: `run_regress.ps1`, `run_dual.ps1`, `run_periph.ps1` |
| `app` | the Forth app (C#, WPF, .NET 10), a library of the IDE |
| `examples` | Forth programs for the board |
| `docs` | the Forth manual, the protocol, the design, the pattern generator |

The user manual is [docs/Manual.md](docs/Manual.md); FANAHCOM's own manual is
[../docs/Manual.md](../docs/Manual.md).
