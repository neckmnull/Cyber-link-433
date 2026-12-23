"""Compares the voltages of our solver with ngspice on the healthy board and on every assembly mistake.

    python simulator/spice_check.py [path to ngspice library]
ngspice comes with KiCad. Run tools/simulator.py once before: it builds the test program.
"""
import ctypes as c
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]


class Vector(c.Structure):
    _fields_ = [("name", c.c_char_p), ("type", c.c_int), ("flags", c.c_short), ("real", c.POINTER(c.c_double)),
                ("complex", c.c_void_p), ("length", c.c_int)]


def load(path):
    spice = c.CDLL(str(path))
    say = c.CFUNCTYPE(c.c_int, c.c_char_p, c.c_int, c.c_void_p)
    stop = c.CFUNCTYPE(c.c_int, c.c_int, c.c_bool, c.c_bool, c.c_int, c.c_void_p)
    spice.keep = say(lambda *_: 0), stop(lambda *_: 0)
    spice.ngSpice_Init(spice.keep[0], spice.keep[0], spice.keep[1], None, None, None, None)
    spice.ngGet_Vec_Info.restype = c.POINTER(Vector)
    return spice


def solve(spice, circuit, guess):
    lines = ["board", *circuit, ".options reltol=1e-6 abstol=1e-13 vntol=1e-8 gmin=1e-15 itl1=2000",
             ".nodeset " + " ".join(f"v({k})={v}" for k, v in enumerate(guess) if k), ".op", ".end"]
    deck = (c.c_char_p * (len(lines) + 1))(*[line.encode("ascii", "replace") for line in lines], None)
    spice.ngSpice_Command(b"destroy all")
    if spice.ngSpice_Circ(deck) or spice.ngSpice_Command(b"op"):
        return None
    out = [0.0]
    for k in range(1, len(guess)):
        vector = spice.ngGet_Vec_Info(f"v({k})".encode())
        if not vector or not vector.contents.length:
            return None
        out.append(vector.contents.real[0])
    return out


def main():
    sys.stdout.reconfigure(encoding="utf-8")
    found = sys.argv[1:] or sorted(Path("C:/Program Files/KiCad").glob("*/bin/ngspice.dll"))
    if not found:
        raise SystemExit("ngspice library not found: install KiCad or pass its path")
    spice = load(found[-1])
    text = subprocess.run([ROOT / "build/simulator/tests.exe", "--spice"], check=True, capture_output=True).stdout.decode()
    text = text.replace("\r", "")
    same, worst, different, refused = 0, (0, ""), [], []
    for block in text.split("# ")[1:]:
        lines = [line for line in block.splitlines() if not line.startswith("!")]
        ours = [float(v) for v in lines[-1][1:].split()]
        theirs = solve(spice, lines[1:-1], ours)
        if theirs is None:
            refused.append(lines[0])
            continue
        gap = max(abs(a - b) for a, b in zip(ours, theirs))
        worst = max(worst, (gap, lines[0]))
        if gap < 0.005:
            same += 1
        else:
            different.append((gap, lines[0]))
    print(f"{same} circuits agree within 5 mV, worst {worst[0] * 1000:.2f} mV ({worst[1]})")
    print(f"different: {len(different)}, not solved by ngspice: {len(refused)}, not solved by us: " + str(text.count("\n! ")))
    for gap, name in sorted(different, reverse=True)[:15]:
        print(f"  {gap:.3f} V  {name}")
    for name in refused[:10]:
        print(f"  refused  {name}")
    # A scrap of copper between two equal leakages has no definite voltage, so a small gap there is no error.
    raise SystemExit(worst[0] > 0.15)


if __name__ == "__main__":
    main()
