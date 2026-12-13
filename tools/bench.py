#!/usr/bin/env python3
"""Regler-Prüfstand (SIM-49, ADR-052): Standard-Manöver × Seeds in der Simulation, Fehler getrennt ausgewiesen.

  python3 tools/bench.py [--robot robot_a|robot_b|both] [--runs 20] [--seed 1] [--noise realistic]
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

Fehlerquellen (SIM-50): --fehler schaltet roboter.<name>.fehlerquellen (Totzeit, Encoder-/IMU-Auflösung, Asymmetrie)
in einer Kopie der Parameter ein (<out>/params_fehler.json); sim_params.json selbst bleibt aus.
Lokalisierung (D-25): --lokalisierung rechnet die Pose wie am Roboter (Localization, Tracking-Räder, Rückfall), ebenfalls
in einer Kopie (<out>/params_lokalisierung.json); mit --fehler zusammen kombinierbar.

Robustheit (SIM-51): --perturb N lässt zusätzlich N Varianten der Fahrwerte laufen (Variante „nominal“ = unverändert).
  Jede Variante zieht je Roboter: kS, kV, kA, Spurbreite, mu relativ (± Anteil) und die Akkuspannung absolut (Bereich).
  --perturb-seed S (Standard 1) macht die Varianten reproduzierbar, --perturb-range ändert die Bereiche, z. B.
  "kS_V=0.3;kV_V_per_in_s=0.15;akku=11.5:12.8". Die Fahrwerte sind Schätzungen (SIM-08): ein Regler, der nur bei den
  Nennwerten gewinnt, verliert wahrscheinlich am Roboter. Bericht: schlechteste Variante je Szenario; im Sweep zählt
  zuerst der Anteil bestanden der schlechtesten Variante.

Reglerwerte ohne neu zu bauen (SIM-52, sim/gains.hpp):
  --gains <datei.json>       Felder aus config/ ersetzen, z. B. {"robot_a": {"angular": {"kp": 0.2}}}
  --sweep "<pfad>=<w1>,<w2>;…" alle Kombinationen durchprobieren und reihen, Pfad = roboter.block.feld
                              (block: lateral, angular, motion; drive.brake_mode=off,coast,brake,hold;
                              motion.mode=pid,profile), z. B.
                              --robot robot_a --sweep "robot_a.angular.kp=0.1,0.15,0.2;robot_a.motion.turn_tol_deg=0.5,1"
  Rangfolge: Anteil bestanden (alle Szenarien) ↓, dann schlechtestes P95 in Ruhe / Grenze ↑, dann mittlere Dauer ↑.
  Ausgabe: <out>/sweep.md, <out>/sweep.csv, je Kandidat <out>/cand_NN/ (gains.json, bench.md). Ergebnis ist ein
  Vorschlag für config/<roboter>.hpp, nichts wird automatisch geändert.
Ausgang: 0 ok (auch wenn Läufe nicht bestehen), 2 Eingabe- oder Simulationsfehler.
"""
import argparse
import copy
import csv
import itertools
import json
import math
import os
import random
import subprocess
import sys
from dataclasses import dataclass
from typing import Optional, Tuple

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CM_PER_IN = 2.54
BAD_EVENTS = ("TIMEOUT:", "BLOCKED")
# Parkposen des jeweils anderen Roboters: Ecke, weit weg von allen Szenarien (Feld ±72 in).
PARK = {"robot_a": (-58.0, 58.0, 0.0), "robot_b": (58.0, 58.0, 180.0)}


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
    # D-17: 60° schräg zum Ziel, 40 in. Das Profil startet sofort, der Roboter muss erst eindrehen.
    Scenario("skew60_40", "move", (-20.0, 0.0, 60.0), target_xy=(20.0, 0.0)),
    Scenario("turn_45", "turn", (0.0, 0.0, 0.0), target_h=45.0),
    Scenario("turn_90", "turn", (0.0, 0.0, 0.0), target_h=90.0),
    Scenario("turn_180", "turn", (0.0, 0.0, 0.0), target_h=179.0),  # 179: Drehrichtung eindeutig
    # Viele Bewegungen hintereinander (wie ein Match): zeigt, wie Odometrie-/IMU-Fehler von Ecke zu Ecke wachsen.
    Scenario("square_48x5", "chain", (-24.0, -24.0, 0.0),
             steps=((24.0, -24.0), (24.0, 24.0), (-24.0, 24.0), (-24.0, -24.0)), repeat=5, timeout_s=5.0),
]
REST_S = 0.5  # „in Ruhe“: so lange nach dem Ende der Bewegung (MotionController gibt dann 0 V, der Roboter rollt aus)


def _fmt(v):
    return v if isinstance(v, str) else f"{v:g}"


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
    other = "robot_b" if robot == "robot_a" else "robot_a"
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
    if len(lines) < 2 or not lines[0].startswith(("# frostbyte-log v1 ", "# frostbyte-log v2 ", "# frostbyte-log v3 ")):
        raise BenchError(f"kein Log v1 oder v2: {path}")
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


def sim_command(sim, params, noise, routes, runs, seed, out_dir, field, gains=None):
    cmd = [sim, "--robot-a", routes["robot_a"], "--robot-b", routes["robot_b"], "--runs", str(runs), "--seed",
           str(seed), "--out", out_dir, "--params", params, "--field", field, "--noise", noise]
    if gains:
        cmd += ["--gains", gains]
    return cmd


def run_scenario(sim, params, noise, robot, sc, runs, seed, out_dir, gains=None):
    d = os.path.join(out_dir, robot, sc.name)
    os.makedirs(d, exist_ok=True)
    route, field = os.path.join(d, "scenario.route"), os.path.join(d, "field.json")
    with open(route, "w", encoding="utf-8") as f:
        f.write(scenario_route(sc))
    with open(field, "w", encoding="utf-8") as f:
        json.dump(bench_field(robot, sc), f, indent=2)
    empty = os.path.join(ROOT, "test", "fixtures", "empty.route")
    routes = {"robot_a": empty, "robot_b": empty, robot: route}
    cmd = sim_command(sim, params, noise, routes, runs, seed, d, field, gains)
    p = subprocess.run(cmd, capture_output=True, text=True)
    if p.returncode != 0:
        raise BenchError(f"Simulation fehlgeschlagen ({robot}/{sc.name}): {p.stderr.strip()}")
    results = []
    for i in range(runs):
        m = measure(read_log(os.path.join(d, f"run{i:03d}_{robot}.csv")), sc)
        m.update({"robot": robot, "scenario": sc.name, "kind": sc.kind, "seed": seed + i})
        results.append(m)
    return results


def _params_with_switch(src, dst, path, flag):
    """Kopie von src mit roboter.<name>.<path...>.aktiv = true für beide Roboter. Ohne Block: Fehler."""
    try:
        with open(src, encoding="utf-8") as f:
            data = json.load(f)
    except (OSError, ValueError) as e:
        raise BenchError(f"Parameter nicht lesbar: {src}: {e}")
    for robot in ("robot_a", "robot_b"):
        block = data.get("roboter", {}).get(robot, {})
        for key in path:
            block = block.get(key) if isinstance(block, dict) else None
        if not isinstance(block, dict):
            raise BenchError(f"{flag}: roboter.{robot}.{'.'.join(path)} fehlt in {src}")
        block["aktiv"] = True
    with open(dst, "w", encoding="utf-8") as f:
        json.dump(data, f, indent=2, ensure_ascii=False)
    return dst


def params_with_faults(src, dst):
    """Kopie von src mit fehlerquellen.aktiv = true für beide Roboter (SIM-50). Ohne Block: Fehler."""
    return _params_with_switch(src, dst, ("fehlerquellen",), "--fehler")


def params_with_localization(src, dst):
    """Kopie von src mit sensoren.lokalisierung.aktiv = true für beide Roboter (D-25). Ohne Block: Fehler."""
    return _params_with_switch(src, dst, ("sensoren", "lokalisierung"), "--lokalisierung")


# Streubereiche der Fahrwerte (SIM-51): relative Anteile für roboter.<name>.antrieb, absoluter Bereich für den Akku.
# Analyse-Einstellung des Prüfstands, keine Modellzahl: die Nennwerte stehen weiter nur in sim_params.json.
PERTURB_DEFAULT = "kS_V=0.3;kV_V_per_in_s=0.15;kA_V_per_in_s2=0.3;spurbreite_in=0.05;mu=0.2;akku=11.5:12.8"
PERTURB_KEYS = ("kS_V", "kV_V_per_in_s", "kA_V_per_in_s2", "spurbreite_in", "mu")


def parse_perturb_ranges(spec):
    """'kS_V=0.3;akku=11.5:12.8' → {"kS_V": ("rel", 0.3), "akku": ("abs", 11.5, 12.8)}."""
    out = {}
    for part in (p.strip() for p in spec.split(";")):
        if not part:
            continue
        key, sep, val = (x.strip() for x in part.partition("="))
        if not sep or key in out:
            raise BenchError(f"--perturb-range: '{part}' ungültig oder doppelt")
        try:
            if key == "akku":
                lo, hi = (float(x) for x in val.split(":"))
                if not 0 < lo <= hi:
                    raise ValueError
                out[key] = ("abs", lo, hi)
            elif key in PERTURB_KEYS:
                f = float(val)
                if not 0 <= f < 0.9:
                    raise ValueError
                out[key] = ("rel", f)
            else:
                raise BenchError(f"--perturb-range: unbekannt '{key}' (erlaubt: {', '.join(PERTURB_KEYS)}, akku)")
        except ValueError:
            raise BenchError(f"--perturb-range: Wert von {key} ungültig: '{val}' (relativ 0 ≤ f < 0,9, akku lo:hi)")
    if not out:
        raise BenchError("--perturb-range ist leer")
    return out


def perturb_params(data, rng, ranges):
    """Kopie von data mit gestreuten Fahrwerten; je Roboter eigener Zug, feste Reihenfolge (reproduzierbar)."""
    out = copy.deepcopy(data)
    desc = []
    for robot in ("robot_a", "robot_b"):
        r = out.get("roboter", {}).get(robot)
        if r is None:
            continue
        parts = []
        for key in sorted(ranges):
            rng_def = ranges[key]
            if rng_def[0] == "abs":
                v = rng.uniform(rng_def[1], rng_def[2])
                r["akku"]["spannung_V"] = v
                parts.append(f"akku={v:.2f}V")
            else:
                f = 1.0 + rng.uniform(-rng_def[1], rng_def[1])
                r["antrieb"][key] *= f
                parts.append(f"{key}×{f:.2f}")
        desc.append(f"{robot}: {' '.join(parts)}")
    return out, "; ".join(desc)


def make_variants(params_path, n, seed, ranges, out_dir):
    """[(id, Pfad, Beschreibung)]: zuerst „nominal“ (die Datei selbst), dann n gestreute Kopien in out_dir."""
    variants = [("nominal", params_path, "Nennwerte")]
    if n <= 0:
        return variants
    try:
        with open(params_path, encoding="utf-8") as f:
            data = json.load(f)
    except (OSError, ValueError) as e:
        raise BenchError(f"Parameter nicht lesbar: {params_path}: {e}")
    os.makedirs(out_dir, exist_ok=True)
    rng = random.Random(seed)
    for i in range(1, n + 1):
        varied, desc = perturb_params(data, rng, ranges)
        path = os.path.join(out_dir, f"var_{i:02d}.json")
        with open(path, "w", encoding="utf-8") as f:
            json.dump(varied, f, indent=2, ensure_ascii=False)
        variants.append((f"var_{i:02d}", path, desc))
    return variants


def _passed(r, limit_in, limit_deg):
    unit = "deg" if r["kind"] == "turn" else "in"
    return not r["timeout"] and r[f"err_rest_{unit}"] <= (limit_deg if unit == "deg" else limit_in)


def _variant_rates(results, limit_in, limit_deg):
    """{(variant, robot, scenario): Anteil bestanden}."""
    groups = {}
    for r in results:
        groups.setdefault((r.get("variant", "nominal"), r["robot"], r["scenario"]), []).append(r)
    return {k: sum(_passed(r, limit_in, limit_deg) for r in rs) / len(rs) for k, rs in groups.items()}


def worst_variants(results, limit_in, limit_deg):
    """{(robot, scenario): (Variante, Anteil bestanden)} – die Variante mit dem kleinsten Anteil (erste bei Gleichstand)."""
    out = {}
    for (variant, robot, scen), rate in _variant_rates(results, limit_in, limit_deg).items():
        if (robot, scen) not in out or rate < out[(robot, scen)][1]:
            out[(robot, scen)] = (variant, rate)
    return out


GAIN_BLOCKS = ("lateral", "angular", "motion", "drive")
BRAKE_MODES = ("off", "coast", "brake", "hold")  # drive.brake_mode (D-16), Textfeld
MOTION_MODES = ("pid", "profile")  # motion.mode (D-15), Textfeld


def parse_sweep(spec):
    """'robot_a.angular.kp=0.1,0.2;…' → [((robot, block, feld), [werte]), …]. Feldnamen prüft frostbyte_sim."""
    axes, seen = [], set()
    for part in (p.strip() for p in spec.split(";")):
        if not part:
            continue
        path, sep, vals = part.partition("=")
        keys = tuple(k.strip() for k in path.split("."))
        if not sep or len(keys) != 3 or keys[0] not in ("robot_a", "robot_b") or keys[1] not in GAIN_BLOCKS or not keys[2]:
            raise BenchError(f"--sweep: '{part}' ist nicht roboter.block.feld=w1,w2 (block: {', '.join(GAIN_BLOCKS)})")
        if keys in seen:
            raise BenchError(f"--sweep: {'.'.join(keys)} doppelt")
        seen.add(keys)
        if keys[1] == "drive":
            values = [v.strip() for v in vals.split(",")]
            if keys[2] != "brake_mode" or not values or any(v not in BRAKE_MODES for v in values):
                raise BenchError(f"--sweep: drive kennt nur brake_mode={','.join(BRAKE_MODES)}: '{part}'")
        elif keys[1:] == ("motion", "mode"):
            values = [v.strip() for v in vals.split(",")]
            if not values or any(v not in MOTION_MODES for v in values):
                raise BenchError(f"--sweep: motion.mode kennt nur {','.join(MOTION_MODES)}: '{part}'")
        else:
            try:
                values = [float(v) for v in vals.split(",")]
            except ValueError:
                raise BenchError(f"--sweep: Werte von {'.'.join(keys)} sind keine Zahlen: '{vals}'")
        axes.append((keys, values))
    if not axes:
        raise BenchError("--sweep ist leer")
    return axes


def candidates(axes, base):
    """Alle Kombinationen; jede als (Beschriftung, Gains-Objekt = Basis + Kombination)."""
    out = []
    for combo in itertools.product(*(vals for _, vals in axes)):
        g = copy.deepcopy(base)
        for (robot, block, fld), v in zip((k for k, _ in axes), combo):
            g.setdefault(robot, {}).setdefault(block, {})[fld] = v
        out.append((" ".join(f"{'.'.join(k)}={_fmt(v)}" for (k, _), v in zip(axes, combo)), g))
    return out


def score(summary, limit_in, limit_deg, results=None):
    rates = [s["pass_rate"] for s in summary.values()]
    rel = [s["err_rest"]["p95"] / (limit_deg if s["unit"] == "deg" else limit_in) for s in summary.values()]
    pass_rate = sum(rates) / len(rates)
    min_variant = pass_rate
    if results:  # SIM-51: Anteil bestanden je Variante (Mittel über die Szenarien), davon der kleinste
        per_variant = {}
        for (variant, _, _), rate in _variant_rates(results, limit_in, limit_deg).items():
            per_variant.setdefault(variant, []).append(rate)
        min_variant = min(sum(v) / len(v) for v in per_variant.values())
    return {"pass_rate": pass_rate, "min_variant_pass": min_variant, "worst_p95_rel": max(rel),
            "mean_duration": sum(s["duration"]["mean"] for s in summary.values()) / len(summary)}


def rank_key(sc):
    """Robust vor gut im Mittel: schlechteste Variante zuerst (ohne --perturb gleich dem Mittel)."""
    return (-sc.get("min_variant_pass", sc["pass_rate"]), -sc["pass_rate"], sc["worst_p95_rel"], sc["mean_duration"])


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


def render_md(summary, args, worst=None):
    def val(s, unit):  # Positionsfehler in cm (Grenze der Antriebs-Prüfung D-07), Winkel in Grad
        f = CM_PER_IN if unit == "in" else 1.0
        return f"{s['mean'] * f:.2f} / {s['p95'] * f:.2f} / {s['max'] * f:.2f}"

    lines = [
        "# Regler-Prüfstand (SIM-49)",
        "",
        f"Läufe je Szenario: {args.runs} (Seed {args.seed}–{args.seed + args.runs - 1}) · Rauschen: {args.noise} · "
        f"Parameter: `{os.path.relpath(args.params, ROOT)}`{' (Fehlerquellen an)' if args.fehler else ''}{' (Lokalisierung an)' if args.lokalisierung else ''} · Grenze: {args.limit_cm} cm / {args.limit_deg}°",
        "",
        "Fehler als Mittel / P95 / Max; Fahrten in **cm**, Drehungen in **Grad**. "
        "gesamt = wahr − Ziel beim Ende der Bewegung, in Ruhe = dasselbe 0,5 s später (ausgerollt), "
        "Regelung = geschätzt − Ziel, Schätzung = wahr − geschätzt (ADR-052). "
        "Ketten (square_*): Werte an der letzten Ecke; Dauer = ganze Kette.",
        "",
        "| Roboter | Szenario | bestanden | Timeouts | gesamt | in Ruhe | Regelung | Schätzung | Dauer s (Mittel/Max) |"
        + (" schlechteste Variante |" if worst else ""),
        "| --- | --- | --- | --- | --- | --- | --- | --- | --- |" + (" --- |" if worst else ""),
    ]
    for (robot, name), s in summary.items():
        u = s["unit"]
        w = f" {worst[(robot, name)][0]}: {worst[(robot, name)][1] * 100:.0f} % |" if worst else ""
        lines.append(f"| {robot} | {name} | {s['pass_rate'] * 100:.0f} % | {s['timeouts']} | {val(s['err_total'], u)} | "
                     f"{val(s['err_rest'], u)} | "
                     f"{val(s['err_ctrl'], u)} | {val(s['err_est'], u)} | "
                     f"{s['duration']['mean']:.2f} / {s['duration']['max']:.2f} |" + w)
    if worst:
        lines += ["", f"Varianten (SIM-51, Seed {args.perturb_seed}, Bereiche `{args.perturb_range}`); "
                  "„bestanden“ oben zählt alle Varianten zusammen:", ""]
        lines += [f"- `{vid}`: {desc}" for vid, _, desc in args.variants]
    lines += ["", "Hinweis: Fahrwerte in sim_params.json sind Schätzungen (SIM-08) – die Tabelle reiht Regler, sie sagt "
              "keine absoluten Fehler am echten Roboter voraus."]
    return "\n".join(lines) + "\n"


def run_bench(args, robots, scenarios, out_dir, gains_path):
    results = []
    variants = args.variants
    for vid, vpath, _ in variants:
        vdir = out_dir if len(variants) == 1 else os.path.join(out_dir, vid)
        for robot in robots:
            for sc in scenarios:
                for r in run_scenario(args.sim, vpath, args.noise, robot, sc, args.runs, args.seed, vdir, gains_path):
                    r["variant"] = vid
                    results.append(r)
    limit_in = args.limit_cm / CM_PER_IN
    summary = summarize(results, limit_in, args.limit_deg)
    write_csv(os.path.join(out_dir, "bench.csv"), results)
    md = render_md(summary, args, worst_variants(results, limit_in, args.limit_deg) if len(variants) > 1 else None)
    with open(os.path.join(out_dir, "bench.md"), "w", encoding="utf-8") as f:
        f.write(md)
    return md, summary, results


def run_sweep(args, robots, scenarios, base):
    cands = candidates(parse_sweep(args.sweep), base)
    n_runs = len(cands) * len(args.variants) * len(robots) * len(scenarios) * args.runs
    print(f"Sweep: {len(cands)} Kandidaten × {len(args.variants)} Varianten × {len(robots)} Roboter × "
          f"{len(scenarios)} Szenarien × {args.runs} Läufe = {n_runs} Simulationen (~{n_runs * 0.15 / 60:.1f} min)", file=sys.stderr)
    rows = []
    for i, (label, g) in enumerate(cands):
        d = os.path.join(os.path.abspath(args.out), f"cand_{i:02d}")
        os.makedirs(d, exist_ok=True)
        gp = os.path.join(d, "gains.json")
        with open(gp, "w", encoding="utf-8") as f:
            json.dump(g, f, indent=2)
        _, summary, results = run_bench(args, robots, scenarios, d, gp)
        sc = score(summary, args.limit_cm / CM_PER_IN, args.limit_deg, results)
        sc["per_scenario"] = " ".join(f"{name}:{v['pass_rate'] * 100:.0f}" for (_, name), v in summary.items())
        rows.append((f"cand_{i:02d}", label, sc))
        print(f"  {i + 1}/{len(cands)} {label}: bestanden {sc['pass_rate'] * 100:.0f} % "
              f"(schlechteste Variante {sc['min_variant_pass'] * 100:.0f} %)", file=sys.stderr)
    rows.sort(key=lambda r: rank_key(r[2]))
    with open(os.path.join(args.out, "sweep.csv"), "w", encoding="utf-8", newline="") as f:
        w = csv.writer(f, lineterminator="\n")
        w.writerow(["rank", "candidate", "settings", "pass_rate", "min_variant_pass", "worst_p95_rel",
                    "mean_duration_s"])
        for k, (cid, label, sc) in enumerate(rows, 1):
            w.writerow([k, cid, label, f"{sc['pass_rate']:.4f}", f"{sc['min_variant_pass']:.4f}",
                        f"{sc['worst_p95_rel']:.4f}",
                        f"{sc['mean_duration']:.3f}"])
    lines = [
        "# Gain-Sweep (SIM-52)", "",
        f"Roboter: {', '.join(robots)} · Szenarien: {', '.join(s.name for s in scenarios)} · Läufe: {args.runs} "
        f"(Seed {args.seed}–{args.seed + args.runs - 1}) · Rauschen: {args.noise} · Grenze: {args.limit_cm} cm / "
        f"{args.limit_deg}°" + (f" · Basis: `{args.gains}`" if args.gains else "")
        + (" · Fehlerquellen an" if args.fehler else "")
        + (" · Lokalisierung an" if args.lokalisierung else "")
        + (f" · Varianten: nominal + {len(args.variants) - 1} (Seed {args.perturb_seed}, `{args.perturb_range}`)"
           if len(args.variants) > 1 else ""), "",
        "Rangfolge: bestanden in der schlechtesten Variante ↓ (ohne --perturb = bestanden), dann bestanden ↓, dann "
        "schlechtestes P95 in Ruhe / Grenze ↑ (< 1 = alle P95 innerhalb der Grenze), dann mittlere Dauer ↑. "
        "Details je Kandidat in `cand_NN/bench.md`.", "",
        "| Rang | Kandidat | Werte | bestanden | schlechteste Variante | P95/Grenze (schlechtestes) | Dauer s (Mittel) "
        "| bestanden je Szenario % |",
        "| --- | --- | --- | --- | --- | --- | --- | --- |",
    ]
    for k, (cid, label, sc) in enumerate(rows, 1):
        lines.append(f"| {k} | {cid} | `{label}` | {sc['pass_rate'] * 100:.0f} % | "
                     f"{sc['min_variant_pass'] * 100:.0f} % | {sc['worst_p95_rel']:.2f} | "
                     f"{sc['mean_duration']:.2f} | {sc['per_scenario']} |")
    lines += ["", "Vorschlag für config/: Werte des ersten Rangs (Datei `" + rows[0][0] + "/gains.json`). "
              "Fahrwerte in sim_params.json sind Schätzungen (SIM-08); vor dem Übernehmen mit "
              "`--noise harsh` gegenprüfen und am Roboter bestätigen (D-10)."]
    md = "\n".join(lines) + "\n"
    with open(os.path.join(args.out, "sweep.md"), "w", encoding="utf-8") as f:
        f.write(md)
    print(md, end="")
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--robot", choices=["robot_a", "robot_b", "both"], default="both")
    ap.add_argument("--runs", type=int, default=20)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--noise", default="realistic")
    ap.add_argument("--params", default=os.path.join(ROOT, "sim", "sim_params.json"))
    ap.add_argument("--scenarios", default="", help="Komma-Liste; leer = alle")
    ap.add_argument("--out", default=os.path.join(ROOT, "out", "bench"))
    ap.add_argument("--sim", default=os.path.join(ROOT, "build-test", "frostbyte_sim"))
    ap.add_argument("--limit-cm", type=float, default=2.0)
    ap.add_argument("--limit-deg", type=float, default=2.0)
    ap.add_argument("--gains", default="", help="JSON mit Reglerwerten (SIM-52), ersetzt Felder aus config/")
    ap.add_argument("--fehler", action="store_true", help="Fehlerquellen einschalten (SIM-50)")
    ap.add_argument("--lokalisierung", action="store_true",
                    help="Pose mit Localization wie am Roboter (D-25, sensoren.lokalisierung)")
    ap.add_argument("--perturb", type=int, default=0, help="Anzahl gestreuter Varianten der Fahrwerte (SIM-51)")
    ap.add_argument("--perturb-seed", type=int, default=1)
    ap.add_argument("--perturb-range", default=PERTURB_DEFAULT)
    ap.add_argument("--sweep", default="", help="roboter.block.feld=w1,w2;… alle Kombinationen reihen (SIM-52)")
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
        robots = ["robot_a", "robot_b"] if args.robot == "both" else [args.robot]
        args.params = os.path.abspath(args.params)
        if args.fehler:
            os.makedirs(args.out, exist_ok=True)
            args.params = params_with_faults(args.params, os.path.join(os.path.abspath(args.out), "params_fehler.json"))
        if args.lokalisierung:
            os.makedirs(args.out, exist_ok=True)
            args.params = params_with_localization(args.params,
                                                   os.path.join(os.path.abspath(args.out), "params_lokalisierung.json"))
        if args.perturb < 0:
            raise BenchError("--perturb muss ≥ 0 sein")
        args.variants = make_variants(args.params, args.perturb, args.perturb_seed,
                                      parse_perturb_ranges(args.perturb_range),
                                      os.path.join(os.path.abspath(args.out), "varianten"))
        base = {}
        if args.gains:
            try:
                with open(args.gains, encoding="utf-8") as f:
                    base = json.load(f)
            except (OSError, ValueError) as e:
                raise BenchError(f"--gains nicht lesbar: {args.gains}: {e}")
        if args.sweep:
            return run_sweep(args, robots, [by_name[n] for n in names], base)
        os.makedirs(args.out, exist_ok=True)
        gains_path = None
        if args.gains:
            gains_path = os.path.join(os.path.abspath(args.out), "gains.json")
            with open(gains_path, "w", encoding="utf-8") as f:
                json.dump(base, f, indent=2)
        md, _, _ = run_bench(args, robots, [by_name[n] for n in names], args.out, gains_path)
        print(md, end="")
    except BenchError as e:
        print(f"Fehler: {e}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
