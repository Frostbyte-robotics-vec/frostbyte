#!/usr/bin/env python3
"""Vergleich Partikelfilter (MCL) an/aus in der Simulation (D-22, ADR-058).

  python3 tools/mcl_compare.py [--runs 20] [--seed 1] [--sim build-test/frostbyte_sim] [--out out/mcl]
                               [--params sim/sim_params.json] [--noise realistic,harsh]

Je Rauschprofil und GPS-Zustand (mit/ohne) laufen die Skills-Routen beider Roboter einmal ohne und einmal mit Partikelfilter
(Kopie der Parameter: lokalisierung, distanz und je nach Variante fusion/mcl an). Gemessen wird der Positionsfehler der
benutzten Pose gegen die wahre Pose (Log: x_in,y_in gegen tx_in,ty_in) am Routenende (letzte Zeile) und im Mittel über den
Lauf. Ausgabe: <out>/mcl_compare.md (Tabelle) und auf stdout. Alle Zahlen sind Simulation mit geschätzten Modellwerten
(sim/sim_params.json "schaetzung"), keine Messung am Roboter.
"""
import argparse
import csv
import glob
import json
import os
import statistics
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def make_params(src, dst, gps, mcl):
    with open(src, encoding="utf-8") as f:
        data = json.load(f)
    for robot in ("robot_a", "robot_b"):
        s = data["roboter"][robot]["sensoren"]
        s["lokalisierung"]["aktiv"] = True
        s["distanz"]["aktiv"] = True
        s["fusion"]["aktiv"] = gps
        s["mcl"]["aktiv"] = mcl
    with open(dst, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2, ensure_ascii=False)


def errors(out_dir, robot):
    """(Fehler am Ende je Lauf, mittlerer Fehler je Lauf) in Zoll für die Logs <out_dir>/run*_<robot>.csv."""
    ends, means = [], []
    for path in sorted(glob.glob(os.path.join(out_dir, f"run*_{robot}.csv"))):
        errs = []
        with open(path, encoding="utf-8") as f:
            rows = csv.DictReader(line for line in f if not line.startswith("#"))
            for r in rows:
                try:
                    errs.append(((float(r["x_in"]) - float(r["tx_in"])) ** 2 + (float(r["y_in"]) - float(r["ty_in"])) ** 2) ** 0.5)
                except (ValueError, KeyError):
                    continue
        if errs:
            ends.append(errs[-1])
            means.append(statistics.fmean(errs))
    return ends, means


def p95(v):
    v = sorted(v)
    return v[min(len(v) - 1, int(0.95 * len(v)))] if v else float("nan")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--runs", type=int, default=20)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--sim", default=os.path.join(ROOT, "build-test", "frostbyte_sim"))
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "mcl"))
    ap.add_argument("--params", default=os.path.join(ROOT, "sim", "sim_params.json"))
    ap.add_argument("--noise", default="realistic,harsh")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    lines = [f"# Partikelfilter an/aus ({a.runs} Läufe, Seed {a.seed}…)", "",
             "Positionsfehler der benutzten Pose gegen die wahre Pose in Zoll (Simulation, Schätzwerte).", "",
             "| Rauschen | GPS | MCL | Roboter | Ende Mittel | Ende P95 | Lauf-Mittel |", "|---|---|---|---|---|---|---|"]
    for noise in a.noise.split(","):
        for gps in (True, False):
            for mcl in (False, True):
                tag = f"{noise}_{'gps' if gps else 'nogps'}_{'mcl' if mcl else 'ohne'}"
                params = os.path.join(a.out, f"params_{tag}.json")
                make_params(a.params, params, gps, mcl)
                d = os.path.join(a.out, tag)
                cmd = [a.sim, "--robot-a", os.path.join(ROOT, "routes/skills_robot_a.route"), "--robot-b",
                       os.path.join(ROOT, "routes/skills_robot_b.route"), "--runs", str(a.runs), "--seed", str(a.seed),
                       "--noise", noise, "--params", params, "--out", d + "/"]
                res = subprocess.run(cmd, capture_output=True, text=True, cwd=ROOT)
                if res.returncode != 0:
                    print(f"Simulation fehlgeschlagen ({tag}): {res.stderr.strip()[:300]}", file=sys.stderr)
                    return 2
                for robot in ("robot_a", "robot_b"):
                    ends, means = errors(d, robot)
                    lines.append(f"| {noise} | {'mit' if gps else 'ohne'} | {'an' if mcl else 'aus'} | {robot} | "
                                 f"{statistics.fmean(ends):.2f} | {p95(ends):.2f} | {statistics.fmean(means):.2f} |")
    text = "\n".join(lines) + "\n"
    with open(os.path.join(a.out, "mcl_compare.md"), "w", encoding="utf-8") as f:
        f.write(text)
    print(text)
    return 0


if __name__ == "__main__":
    sys.exit(main())
