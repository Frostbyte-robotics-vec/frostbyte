#!/usr/bin/env python3
"""F-18: Prüft, dass die Display-Funktionen aus liblvgl wirklich im Programm stecken (sonst bleibt das Brain schwarz).

Aufruf nach dem Bau: python3 tools/check_display_link.py bin/stacker/monolith.elf [--nm arm-none-eabi-nm]
Die PROS-Header deklarieren die Funktionen schwach: fehlen sie beim Binden, gibt es keinen Fehler, nur keine Anzeige.
"""
import argparse
import subprocess
import sys

SYMBOLS = ("display_initialize", "lcd_initialize", "lcd_print")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("elf")
    ap.add_argument("--nm", default="arm-none-eabi-nm")
    args = ap.parse_args()
    out = subprocess.run([args.nm, args.elf], capture_output=True, text=True, check=True).stdout
    kinds = {parts[2]: parts[1] for parts in (line.split() for line in out.splitlines()) if len(parts) == 3}
    bad = [f"{s} ({kinds.get(s, 'fehlt')})" for s in SYMBOLS if kinds.get(s) != "T"]
    if bad:
        print(f"{args.elf}: Display nicht eingebunden: " + ", ".join(bad))
        return 1
    print(f"{args.elf}: Display eingebunden")
    return 0


if __name__ == "__main__":
    sys.exit(main())
