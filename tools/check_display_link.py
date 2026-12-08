#!/usr/bin/env python3
"""F-18: Prüft, dass die Display-Funktionen aus liblvgl wirklich im Programm stecken (sonst bleibt das Brain schwarz).

Aufruf nach dem Bau: python3 tools/check_display_link.py bin/stacker/monolith.elf [bin/stacker/*.o] [--nm arm-none-eabi-nm]
Mit Objektdateien zusätzlich: jede schwach verwiesene Funktion muss im Programm definiert sein (sonst Aufruf ins Leere).
Die PROS-Header deklarieren die Funktionen schwach: fehlen sie beim Binden, gibt es keinen Fehler, nur keine Anzeige.
"""
import argparse
import subprocess
import sys

SYMBOLS = ("display_initialize", "lcd_initialize", "lcd_print")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("elf")
    ap.add_argument("objects", nargs="*")
    ap.add_argument("--nm", default="arm-none-eabi-nm")
    args = ap.parse_args()
    def nm(*files):
        out = subprocess.run([args.nm, *files], capture_output=True, text=True, check=True).stdout
        return [line.split() for line in out.splitlines()]

    kinds = {parts[2]: parts[1] for parts in nm(args.elf) if len(parts) == 3}
    bad = [f"{s} ({kinds.get(s, 'fehlt')})" for s in SYMBOLS if kinds.get(s) != "T"]
    if args.objects:
        weak = {parts[1] for parts in nm(*args.objects) if len(parts) == 2 and parts[0] == "w"}
        bad += [f"{s} (Aufruf ins Leere)" for s in sorted(weak) if s not in kinds or kinds[s] == "w"]
    if bad:
        print(f"{args.elf}: Display nicht eingebunden: " + ", ".join(bad))
        return 1
    print(f"{args.elf}: Display eingebunden")
    return 0


if __name__ == "__main__":
    sys.exit(main())
