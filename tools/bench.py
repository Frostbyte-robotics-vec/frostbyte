#!/usr/bin/env python3
"""Regler-Prüfstand (SIM-49, ADR-052): Standard-Manöver × Seeds in der Simulation, Fehler getrennt ausgewiesen.

  python3 tools/bench.py [--robot stacker|runner|both] [--runs 20] [--seed 1] [--noise realistic]
                         [--params sim/sim_params.json] [--scenarios straight_24,turn_90] [--out out/bench]
                         [--sim build-test/frostbyte_sim] [--limit-cm 2.0] [--limit-deg 2.0]

Je Szenario: eigene Route (start pose + goto pose bzw. turn + end hold) und leeres Feld (nur Startposen, keine Goals
oder Objekte); der andere Roboter parkt mit test/fixtures/empty.route in einer Ecke. Gemessen wird am Ende der
Bewegung (erste Logzeile, in der route_step den Bewegungsschritt verlässt), nicht bei Matchende.

Fehler (ADR-052):  gesamt = wahr − Ziel · Regelung = geschätzt − Ziel · Schätzung = wahr − geschätzt.
Zusätzlich „in Ruhe“: wahre Pose 0,5 s nach dem Ende (der Controller gibt 0 V, der Roboter rollt aus).
Bestanden = kein Timeout/Blocked und Fehler in Ruhe ≤ Grenze (Standard wie D-07: 2 cm bzw. 2°) – das zählt am Feld.
Der Prüfstand reiht Regler; absolute Zahlen gelten erst, wenn die Fahrwerte gemessen sind (SIM-08).

Ausgabe: <out>/bench.csv (eine Zeile je Lauf), <out>/bench.md (Tabelle), Zusammenfassung auf stdout.
Ausgang: 0 ok (auch wenn Läufe nicht bestehen), 2 Eingabe- oder Simulationsfehler.
"""
import argparse
import csv
import json
import math
import os
import subprocess
import sys
from dataclasses import dataclass
from typing import Optional, Tuple

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CM_PER_IN = 2.54
BAD_EVENTS = ("TIMEOUT:", "BLOCKED")
# Parkposen des jeweils anderen Roboters: Ecke, weit weg von allen Szenarien (Feld ±72 in).
PARK = {"stacker": (-58.0, 58.0, 0.0), "runner": (58.0, 58.0, 180.0)}


class BenchError(Exception):
    pass


@dataclass(frozen=True)
class Scenario:
    name: str
    kind: str  # "move" (goto pose), "turn" oder "chain" (Folge von goto pose, misst Drift über viele Bewegungen)
    start: Tuple[float, float, float]  # x_in, y_in, h_deg
    target_xy: Optional[Tuple[float, float]] = None
    target_h: Optional[float] = None
    timeout_s: float = 0.0  # 0 = aus Länge/Winkel abgeleitet
    steps: Tuple[Tuple[float, float], ...] = ()  # chain: Ziele einer Runde
    repeat: int = 1  # chain: Runden


# Standard-Manöver. Start nahe Feldmitte, damit keine Wand im Weg ist. 78,74 in = 2 m (D-07).
SCENARIOS = [
    Scenario("straight_12", "move", (-6.0, 0.0, 0.0), target_xy=(6.0, 0.0)),
    Scenario("straight_24", "move", (-12.0, 0.0, 0.0), target_xy=(12.0, 0.0)),
    Scenario("straight_48", "move", (-24.0, 0.0, 0.0), target_xy=(24.0, 0.0)),
    Scenario("straight_79", "move", (-39.37, 0.0, 0.0), target_xy=(39.37, 0.0)),
    Scenario("diag_34", "move", (-12.0, -12.0, 0.0), target_xy=(12.0, 12.0)),  # erst drehen (45°), dann fahren
    Scenario("offset_24x3", "move", (-12.0, 0.0, 0.0), target_xy=(12.0, 3.0)),  # kleiner Querversatz (SIM-48)
    Scenario("turn_45", "turn", (0.0, 0.0, 0.0), target_h=45.0),
    Scenario("turn_90", "turn", (0.0, 0.0, 0.0), target_h=90.0),
    Scenario("turn_180", "turn", (0.0, 0.0, 0.0), target_h=179.0),  # 179: Drehrichtung eindeutig
    # Viele Bewegungen hintereinander (wie ein Match): zeigt, wie Odometrie-/IMU-Fehler von Ecke zu Ecke wachsen.
    Scenario("square_48x5", "chain", (-24.0, -24.0, 0.0),
             steps=((24.0, -24.0), (24.0, 24.0), (-24.0, 24.0), (-24.0, -24.0)), repeat=5, timeout_s=5.0),
]
REST_S = 0.5  # „in Ruhe“: so lange nach dem Ende der Bewegung (MotionController gibt dann 0 V, der Roboter rollt aus)


def _fmt(v):
    return f"{v:g}"


def wrap_deg(a):
    """Winkel nach (-180, 180]."""
    a = math.fmod(a, 360.0)
    if a <= -180.0:
        a += 360.0
    elif a > 180.0:
        a -= 360.0
    return a


def default_timeout(sc):
    if sc.timeout_s > 0:
        return sc.timeout_s
    if sc.kind == "chain":
        return 5.0
    if sc.kind == "move":
        d = math.dist(sc.start[:2], sc.target_xy)
        return round(3.0 + d / 12.0, 1)  # großzügig: 12 in/s im Mittel plus Anfahren/Drehen
    return 3.0


def scenario_route(sc, timeout_s=None):
    to = default_timeout(sc) if timeout_s is None else timeout_s
    x, y, h = sc.start
    lines = [f"# Prüfstand (SIM-49, ADR-052): {sc.name}", f"start pose x={_fmt(x)} y={_fmt(y)} h={_fmt(h)}"]
    if sc.kind == "move":
        tx, ty = sc.target_xy
        lines.append(f"goto pose x={_fmt(tx)} y={_fmt(ty)} h=0 timeout={_fmt(to)}")
    elif sc.kind == "turn":
        lines.append(f"turn {_fmt(sc.target_h)} timeout={_fmt(to)}")
    elif sc.kind == "chain":
        lines.append(f"repeat {sc.repeat} {{")
        lines += [f"    goto pose x={_fmt(x_)} y={_fmt(y_)} h=0 timeout={_fmt(to)}" for x_, y_ in sc.steps]
        lines.append("}")
    else:
        raise BenchError(f"unbekannte Szenario-Art: {sc.kind}")
    lines.append("end hold")
    return "\n".join(lines) + "\n"


def bench_field(robot, sc):
    """Leeres Feld wie test/fixtures/field_drive.json: der geprüfte Roboter am Start, der andere geparkt."""
    other = "runner" if robot == "stacker" else "stacker"
    x, y, h = sc.start
    px, py, ph = PARK[other]
    return {
        "_hinweis": f"Erzeugt von tools/bench.py (SIM-49) für {robot}/{sc.name}. Nicht von Hand ändern.",
        "version": 1,
        "feld_in": 144,
        "goals": [],
        "loader": [],
        "toggles": [],
        "posen": [
            {"id": f"START_{robot.upper()}", "x_in": x, "y_in": y, "h_deg": h},
            {"id": f"START_{other.upper()}", "x_in": px, "y_in": py, "h_deg": ph},
        ],
    }


def read_log(path):
    try:
        with open(path, encoding="utf-8") as f:
            lines = f.read().splitlines()
    except OSError as e:
        raise BenchError(f"Log nicht lesbar: {path}: {e}")
    if len(lines) < 2 or not lines[0].startswith("# frostbyte-log v1"):
        raise BenchError(f"kein Log v1: {path}")
    rows = []
    for r in csv.DictReader(lines[1:]):
        try:
            rows.append({
                "t": float(r["t_s"]),
                "est": (float(r["x_in"]), float(r["y_in"]), float(r["h_deg"])),
                "true": (float(r["tx_in"]), float(r["ty_in"]), float(r["th_deg"])),
                "step": r["route_step"],
                "event": r["event"],
            })
        except (KeyError, ValueError):
            raise BenchError(f"Log ohne geschätzte oder wahre Pose (nur Simulation): {path}")
    return rows


def _motion_rows(rows, sc):
    label = "goto_pose" if sc.kind == "move" else "turn"
    first = next((i for i, r in enumerate(rows) if r["step"].endswith(":" + label)), None)
    if first is None:
        raise BenchError(f"Bewegungsschritt '{label}' nicht im Log ({sc.name})")
    step = rows[first]["step"]
    end = next((i for i in range(first, len(rows)) if rows[i]["step"] != step), None)
    timeout = end is None
    last = len(rows) - 1 if end is None else end
    seg = rows[first:last + 1]
    if any(any(b in r["event"] for b in BAD_EVENTS) for r in seg):
        timeout = True
    return seg, timeout


def _rest_row(rows, t_end):
    """Erste Zeile REST_S nach dem Ende der Bewegung, sonst die letzte."""
    return next((r for r in rows if r["t"] >= t_end + REST_S - 1e-9), rows[-1])


def _measure_chain(rows, sc):
    targets = [sc.steps[i % len(sc.steps)] for i in range(len(sc.steps) * sc.repeat)]
    blocks, i = [], 0
    while i < len(rows):
        if rows[i]["step"].endswith(":goto_pose"):
            j = i
            while j < len(rows) and rows[j]["step"] == rows[i]["step"]:
                j += 1
            blocks.append((i, min(j, len(rows) - 1)))
            i = j
        else:
            i += 1
    if not blocks:
        raise BenchError(f"Bewegungsschritt 'goto_pose' nicht im Log ({sc.name})")
    timeout = len(blocks) < len(targets) or blocks[-1][1] == len(rows) - 1 and rows[-1]["step"].endswith(":goto_pose")
    timeout = timeout or any(any(b in r["event"] for b in BAD_EVENTS) for r in rows[blocks[0][0]:blocks[-1][1] + 1])
    est_errs, tot_errs = [], []
    for (_, end), tgt in zip(blocks, targets):
        r = rows[end]
        est_errs.append(math.dist(r["true"][:2], r["est"][:2]))
        tot_errs.append(math.dist(r["true"][:2], tgt))
    last = rows[blocks[-1][1]]
    tgt = targets[min(len(blocks), len(targets)) - 1]
    rest = _rest_row(rows, last["t"])
    return {
        "timeout": timeout,
        "moves": len(blocks),
        "duration_s": round(last["t"] - rows[blocks[0][0]]["t"], 6),
        "err_total_in": tot_errs[-1],
        "err_ctrl_in": math.dist(last["est"][:2], tgt),
        "err_est_in": est_errs[-1],
        "err_rest_in": math.dist(rest["true"][:2], tgt),
        "err_total_max_in": max(tot_errs),
        "err_est_max_in": max(est_errs),
    }


def measure(rows, sc):
    """Kennzahlen eines Laufs am Ende der Bewegung (ADR-052)."""
    if sc.kind == "chain":
        return _measure_chain(rows, sc)
    seg, timeout = _motion_rows(rows, sc)
    rest = _rest_row(rows, seg[-1]["t"])
    t0, t1 = seg[0]["t"], seg[-1]["t"]
    est, true = seg[-1]["est"], seg[-1]["true"]
    m = {"timeout": timeout, "duration_s": round(t1 - t0, 6)}
    if sc.kind == "move":
        sx, sy = sc.start[:2]
        tx, ty = sc.target_xy
        length = math.dist((sx, sy), (tx, ty))
        ux, uy = ((tx - sx) / length, (ty - sy) / length) if length > 0 else (1.0, 0.0)
        along = [(r["true"][0] - sx) * ux + (r["true"][1] - sy) * uy for r in seg]
        cross = [abs(-(r["true"][0] - sx) * uy + (r["true"][1] - sy) * ux) for r in seg]
        bearing = math.degrees(math.atan2(uy, ux))
        m.update({
            "err_total_in": math.dist(true[:2], (tx, ty)),
            "err_ctrl_in": math.dist(est[:2], (tx, ty)),
            "err_est_in": math.dist(true[:2], est[:2]),
            "err_rest_in": math.dist(rest["true"][:2], (tx, ty)),
            "overshoot_in": max(0.0, max(along) - length),
            "cross_max_in": max(cross),
            "heading_err_deg": abs(wrap_deg(true[2] - bearing)),
        })
    else:
        h0 = sc.start[2]
        want = wrap_deg(sc.target_h - h0)
        sign = 1.0 if want >= 0 else -1.0
        # Wahre Richtung relativ zum Start entrollen, damit Überschwingen über ±180 hinweg stimmt.
        rel, prev = [], 0.0
        for r in seg:
            prev = prev + wrap_deg(wrap_deg(r["true"][2] - h0) - prev)
            rel.append(prev)
        m.update({
            "err_total_deg": abs(wrap_deg(true[2] - sc.target_h)),
            "err_ctrl_deg": abs(wrap_deg(est[2] - sc.target_h)),
            "err_est_deg": abs(wrap_deg(true[2] - est[2])),
            "err_rest_deg": abs(wrap_deg(rest["true"][2] - sc.target_h)),
            "overshoot_deg": max(0.0, max(sign * a for a in rel) - abs(want)),
            "pos_drift_in": math.dist(true[:2], seg[0]["true"][:2]),
        })
    return m


def p95(values):
    """Nearest-Rank-P95 (wie sim_report.py: ohne Interpolation, reproduzierbar)."""
    v = sorted(values)
    if not v:
        return float("nan")
    return v[max(0, math.ceil(0.95 * len(v)) - 1)]


def _stats(values):
    return {"mean": sum(values) / len(values), "p95": p95(values), "max": max(values)}


def summarize(results, limit_in, limit_deg):
    groups = {}
    for r in results:
        groups.setdefault((r["robot"], r["scenario"]), []).append(r)
    out = {}
    for key, rs in groups.items():
        unit = "deg" if rs[0]["kind"] == "turn" else "in"
        limit = limit_in if unit == "in" else limit_deg
        passed = [r for r in rs if not r["timeout"] and r[f"err_rest_{unit}"] <= limit]
        out[key] = {
            "n": len(rs),
            "unit": unit,
            "pass_rate": len(passed) / len(rs),
            "timeouts": sum(1 for r in rs if r["timeout"]),
            "err_total": _stats([r[f"err_total_{unit}"] for r in rs]),
            "err_ctrl": _stats([r[f"err_ctrl_{unit}"] for r in rs]),
            "err_est": _stats([r[f"err_est_{unit}"] for r in rs]),
            "err_rest": _stats([r[f"err_rest_{unit}"] for r in rs]),
            "duration": _stats([r["duration_s"] for r in rs]),
        }
    return out


def run_scenario(sim, params, noise, robot, sc, runs, seed, out_dir):
    d = os.path.join(out_dir, robot, sc.name)
    os.makedirs(d, exist_ok=True)
    route, field = os.path.join(d, "scenario.route"), os.path.join(d, "field.json")
    with open(route, "w", encoding="utf-8") as f:
        f.write(scenario_route(sc))
    with open(field, "w", encoding="utf-8") as f:
        json.dump(bench_field(robot, sc), f, indent=2)
    empty = os.path.join(ROOT, "test", "fixtures", "empty.route")
    routes = {"stacker": empty, "runner": empty, robot: route}
    cmd = [sim, "--stacker", routes["stacker"], "--runner", routes["runner"], "--runs", str(runs), "--seed",
           str(seed), "--out", d, "--params", params, "--field", field, "--noise", noise]
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode != 0:
        raise BenchError(f"Simulation fehlgeschlagen ({robot}/{sc.name}): {p.stderr.strip()}")
    results = []
    for i in range(runs):
        m = measure(read_log(os.path.join(d, f"run{i:03d}_{robot}.csv")), sc)
        m.update({"robot": robot, "scenario": sc.name, "kind": sc.kind, "seed": seed + i})
        results.append(m)
    return results


CSV_COLS = ["robot", "scenario", "kind", "seed", "timeout", "duration_s", "err_total_in", "err_ctrl_in", "err_est_in",
            "err_rest_in", "overshoot_in", "cross_max_in", "heading_err_deg", "err_total_deg", "err_ctrl_deg",
            "err_est_deg", "err_rest_deg", "overshoot_deg", "pos_drift_in", "moves", "err_total_max_in",
            "err_est_max_in"]


def write_csv(path, results):
    with open(path, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=CSV_COLS, lineterminator="\n")
        w.writeheader()
        for r in results:
            w.writerow({k: (f"{r[k]:.4f}" if isinstance(r.get(k), float) else r.get(k, "")) for k in CSV_COLS})


def render_md(summary, args):
    def val(s, unit):  # Positionsfehler in cm (Grenze der Antriebs-Prüfung D-07), Winkel in Grad
        f = CM_PER_IN if unit == "in" else 1.0
        return f"{s['mean'] * f:.2f} / {s['p95'] * f:.2f} / {s['max'] * f:.2f}"

    lines = [
        "# Regler-Prüfstand (SIM-49)",
        "",
        f"Läufe je Szenario: {args.runs} (Seed {args.seed}–{args.seed + args.runs - 1}) · Rauschen: {args.noise} · "
        f"Parameter: `{os.path.relpath(args.params, ROOT)}` · Grenze: {args.limit_cm} cm / {args.limit_deg}°",
        "",
        "Fehler als Mittel / P95 / Max; Fahrten in **cm**, Drehungen in **Grad**. "
        "gesamt = wahr − Ziel beim Ende der Bewegung, in Ruhe = dasselbe 0,5 s später (ausgerollt), "
        "Regelung = geschätzt − Ziel, Schätzung = wahr − geschätzt (ADR-052). "
        "Ketten (square_*): Werte an der letzten Ecke; Dauer = ganze Kette.",
        "",
        "| Roboter | Szenario | bestanden | Timeouts | gesamt | in Ruhe | Regelung | Schätzung | Dauer s (Mittel/Max) |",
        "| --- | --- | --- | --- | --- | --- | --- | --- | --- |",
    ]
    for (robot, name), s in summary.items():
        u = s["unit"]
        lines.append(f"| {robot} | {name} | {s['pass_rate'] * 100:.0f} % | {s['timeouts']} | {val(s['err_total'], u)} | "
                     f"{val(s['err_rest'], u)} | "
                     f"{val(s['err_ctrl'], u)} | {val(s['err_est'], u)} | "
                     f"{s['duration']['mean']:.2f} / {s['duration']['max']:.2f} |")
    lines += ["", "Hinweis: Fahrwerte in sim_params.json sind Schätzungen (SIM-08) – die Tabelle reiht Regler, sie sagt "
              "keine absoluten Fehler am echten Roboter voraus."]
    return "\n".join(lines) + "\n"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--robot", choices=["stacker", "runner", "both"], default="both")
    ap.add_argument("--runs", type=int, default=20)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--noise", default="realistic")
    ap.add_argument("--params", default=os.path.join(ROOT, "sim", "sim_params.json"))
    ap.add_argument("--scenarios", default="", help="Komma-Liste; leer = alle")
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "bench"))
    ap.add_argument("--sim", default=os.path.join(ROOT, "build-test", "frostbyte_sim"))
    ap.add_argument("--limit-cm", type=float, default=2.0)
    ap.add_argument("--limit-deg", type=float, default=2.0)
    args = ap.parse_args(argv)
    try:
        if args.runs < 1 or args.seed < 0:
            raise BenchError("--runs muss ≥ 1 und --seed ≥ 0 sein")
        if not os.path.isfile(args.sim):
            raise BenchError(f"{args.sim} fehlt – zuerst bauen: cmake --build build-test")
        by_name = {s.name: s for s in SCENARIOS}
        names = [n for n in args.scenarios.split(",") if n] or list(by_name)
        unknown = [n for n in names if n not in by_name]
        if unknown:
            raise BenchError(f"unbekannte Szenarien: {', '.join(unknown)} (bekannt: {', '.join(by_name)})")
        robots = ["stacker", "runner"] if args.robot == "both" else [args.robot]
        args.params = os.path.abspath(args.params)
        results = []
        for robot in robots:
            for n in names:
                results += run_scenario(args.sim, args.params, args.noise, robot, by_name[n], args.runs, args.seed,
                                        args.out)
        summary = summarize(results, args.limit_cm / CM_PER_IN, args.limit_deg)
        write_csv(os.path.join(args.out, "bench.csv"), results)
        md = render_md(summary, args)
        with open(os.path.join(args.out, "bench.md"), "w", encoding="utf-8") as f:
            f.write(md)
        print(md, end="")
    except BenchError as e:
        print(f"Fehler: {e}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
