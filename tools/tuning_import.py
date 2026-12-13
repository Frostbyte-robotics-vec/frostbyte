#!/usr/bin/env python3
"""Werte vom echten Roboter in die Simulation übernehmen (D-23, ADR-054). Nur Standardbibliothek.

Eine Quelle je Wert:
  Reglerwerte (getunt am Roboter)   -> config/<roboter>.hpp
  Modellwerte (gemessen am Roboter) -> sim/sim_params.json, roboter.<name>.sensoren, mit "quelle"

  python3 tools/tuning_import.py tuning --robot robot_a /Volumes/SD/tuning.txt [--apply]
      Liest die Tuning-Datei der SD-Karte (ADR-020, ganz oder gar nicht, Grenzen aus lib/control/tuning.hpp) und zeigt die
      Änderung an lateral_pid/angular_pid in config/<roboter>.hpp als Diff. Geschrieben wird nur mit --apply.

  python3 tools/tuning_import.py modell --robot robot_a --ticket D-24 \\
      [--still LOG --von T0 --bis T1] [--kalib LOG=WAHR_IN ...] [--datum JJJJ-MM-TT] [--apply]
      Schätzt Modellwerte aus echten Logs (docs/log_format.md):
        --still: Roboter steht im Fenster [T0, T1] s (Pose darf sich kaum ändern) -> IMU-Drift und -Rauschen;
                 hat das Log GPS-Werte, auch GPS-Streuung (Position, Heading) und Aussetzer-Anteil.
        --kalib: gerade Kalibrierfahrt, wahre Länge mit Maßband (Zoll) -> Skalierungsfehler der Tracking-Räder; ab zwei
                 Fahrten auch das Rauschen je Takt (Sim-Modell: konstanter Maßstab plus unabhängiges Rauschen je Takt).
      Zeigt die Änderung an sim/sim_params.json als Diff; "quelle" nennt die gemessenen Schlüssel. Nur mit --apply.
      Die Werte gelten für Rauschskala 1.0 (Profil realistic); Vorzeichen fallen weg (die Simulation zieht sie zufällig).

Exit-Code 0 = ok, 1 = Datei ungültig oder Wert nicht bestimmbar (es wird dann nichts geschrieben).
"""
import argparse
import datetime
import difflib
import math
import os
import re
import statistics
import sys

import log_plot

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TUNING_HEADER = "# frostbyte-tuning v1"
TUNING_LINE_MAX = 63  # wie lib/control/tuning.hpp (char line[64])
CYCLE_S = 0.010  # Steuertakt 10 ms (CLAUDE.md); das Rauschen der Tracking-Räder gilt je Takt (sim/sensor_models.cpp)
STILL_MIN_S = 20.0
STILL_MAX_POSE_IN = 0.5  # größte Spanne von x bzw. y im Stillstand-Fenster
MOVE_MIN_IN = 0.05  # Kalibrierfahrt: ab dieser Abweichung von Start- bzw. Endpose zählt eine Zeile als bewegt
DISTANCE_COLUMNS = (("vorn", "d_front_in"), ("hinten", "d_back_in"), ("links", "d_left_in"), ("rechts", "d_right_in"))
DISTANCE_MIN_SAMPLES = 100  # gültige Messwerte je Sensor im Fenster (bei 50 Hz Log etwa 2 s)
DISTANCE_NOTE = ("Distanz-Sigma: nicht bestimmt, im Fenster stehen keine ausreichenden d_*_in-Werte (Log v1, kein Sensor "
                 "verbaut oder zu wenige gültige Messungen; Log v2, D-27)")
PID_FIELDS = (("kp", "kp"), ("ki", "ki"), ("kd", "kd"), ("iz", "i_zone"))
PID_BLOCKS = (("lat", "lateral_pid"), ("ang", "angular_pid"))
_NUMBER = re.compile(r"\s*[+-]?(\d+(\.\d*)?|\.\d+)([eE][+-]?\d+)?")


class DataError(Exception):
    pass


def wrap_deg(a):
    a = math.fmod(a + 180.0, 360.0)
    if a <= 0.0:
        a += 360.0
    return a - 180.0


# ---------------------------------------------------------------- Tuning-Datei -> config/

def load_bounds(path=os.path.join(ROOT, "lib", "control", "tuning.hpp")):
    """Grenzen je Schlüssel aus der Tabelle in tuning.hpp (eine Quelle mit dem Roboter)."""
    with open(path, encoding="utf-8") as f:
        text = f.read()
    found = re.findall(r'\{"((?:lat|ang)\.\w+)",\s*([-+\d.eE]+),\s*([-+\d.eE]+)', text)
    bounds = {k: (float(lo), float(hi)) for k, lo, hi in found}
    if len(bounds) != 8:
        raise DataError("%s: Tabelle der Tuning-Parameter nicht gefunden (%d statt 8)" % (path, len(bounds)))
    return bounds


def parse_tuning(text, bounds):
    """Tuning-Datei v1 (ADR-020) -> {schluessel: wert als Text}. Ganz oder gar nicht, wie parse_tuning() in C++."""
    if not text.endswith("\n"):
        raise DataError("letzte Zeile ohne Zeilenende (abgeschnitten)")
    lines = text[:-1].split("\n")
    if lines[0] != TUNING_HEADER:
        raise DataError("Kopfzeile ist nicht %r" % TUNING_HEADER)
    values = {}
    for n, line in enumerate(lines[1:], start=2):
        if len(line) > TUNING_LINE_MAX:
            raise DataError("Zeile %d zu lang" % n)
        if "=" not in line:
            raise DataError("Zeile %d: kein '='" % n)
        key, raw = line.split("=", 1)
        if key not in bounds:
            raise DataError("Zeile %d: unbekannter Schlüssel %r" % (n, key))
        if key in values:
            raise DataError("Zeile %d: Schlüssel %r doppelt" % (n, key))
        if not _NUMBER.fullmatch(raw):
            raise DataError("Zeile %d: keine Zahl: %r" % (n, raw))
        v = float(raw)
        lo, hi = bounds[key]
        if not math.isfinite(v) or v < lo or v > hi:
            raise DataError("Zeile %d: %s=%s außerhalb [%g, %g]" % (n, key, raw, lo, hi))
        values[key] = raw.strip()
    missing = sorted(set(bounds) - set(values))
    if missing:
        raise DataError("Schlüssel fehlen: %s" % ", ".join(missing))
    return values


def find_pid_blocks(text, name):
    return list(re.finditer(r"inline constexpr frostbyte::PidGains %s\{(.*?)\};" % re.escape(name), text, re.S))


def patch_config(text, values):
    """Ersetzt kp/ki/kd/i_zone in lateral_pid und angular_pid; Zahlen als Text aus der Tuning-Datei."""
    for prefix, name in PID_BLOCKS:
        blocks = find_pid_blocks(text, name)
        if len(blocks) != 1:
            raise DataError("%s: %d Blöcke gefunden, erwartet genau einen" % (name, len(blocks)))
        m = blocks[0]
        body = m.group(1)
        for key, field in PID_FIELDS:
            body, count = re.subn(r"(\.%s\s*=\s*)[^,}\s]+" % field, lambda mm, v=values[prefix + "." + key]: mm.group(1) + v,
                                  body)
            if count != 1:
                raise DataError("%s: Feld .%s nicht genau einmal gefunden" % (name, field))
        text = text[:m.start(1)] + body + text[m.end(1):]
    return text


def unified_diff(old, new, path):
    return "".join(difflib.unified_diff(old.splitlines(True), new.splitlines(True), "a/" + path, "b/" + path))


# ---------------------------------------------------------------- Logs -> Modellwerte

def _unwrap(angles):
    out = []
    for a in angles:
        out.append(a if not out else out[-1] + wrap_deg(a - out[-1]))
    return out


def _fit_line(ts, ys):
    """Kleinste Quadrate: Steigung und Reste."""
    t_mean, y_mean = statistics.fmean(ts), statistics.fmean(ys)
    sxx = sum((t - t_mean) ** 2 for t in ts)
    slope = sum((t - t_mean) * (y - y_mean) for t, y in zip(ts, ys)) / sxx
    return slope, [y - (y_mean + slope * (t - t_mean)) for t, y in zip(ts, ys)]


def _refuse_fallback(rows, what):
    """Nach ODO:FALLBACK (D-18) misst die Pose die Antriebsencoder, nach :IMU auch das Heading: dann misst das Log nicht
    die Tracking-Räder bzw. das IMU. Gilt für das ganze Log, das Token steht nur einmal je Lauf."""
    for r in rows:
        if "ODO:FALLBACK" in (r.get("event") or ""):
            raise DataError("%s: Log enthält ODO:FALLBACK (t=%.2f s), die Pose stammt nicht von Tracking-Rädern und IMU"
                            % (what, r.get("t_s") or 0.0))


def estimate_still(rows, t0, t1):
    """Stillstand-Fenster -> {"imu": {...}, "gps": {...} (falls GPS im Log), "distanz": {...} (falls Distanzwerte im Log)}."""
    _refuse_fallback(rows, "Stillstand")
    win = [r for r in rows if r.get("t_s") is not None and t0 <= r.get("t_s") <= t1]
    if len(win) < 2 or win[-1]["t_s"] - win[0]["t_s"] < STILL_MIN_S:
        raise DataError("Stillstand-Fenster kürzer als %g s" % STILL_MIN_S)
    for col in ("x_in", "y_in", "h_deg"):
        if any(r[col] is None for r in win):
            raise DataError("Stillstand-Fenster: Spalte %s hat Lücken (Pose am Roboter noch nicht verdrahtet?)" % col)
    for col in ("x_in", "y_in"):
        span = max(r[col] for r in win) - min(r[col] for r in win)
        if span > STILL_MAX_POSE_IN:
            raise DataError("Roboter steht nicht: %s ändert sich im Fenster um %.2f in" % (col, span))
    ts = [r.get("t_s") for r in win]
    slope_deg_s, resid = _fit_line(ts, _unwrap([r.get("h_deg") for r in win]))
    out = {"imu": {"drift_deg_pro_min": abs(slope_deg_s) * 60.0, "sigma_deg": statistics.stdev(resid)}}
    gps = [r for r in win if r.get("gx_in") is not None and r.get("gy_in") is not None and r.get("gh_deg") is not None]
    if len(gps) >= 2:
        var_xy = (statistics.variance([r.get("gx_in") for r in gps]) + statistics.variance([r.get("gy_in") for r in gps])) / 2.0
        hs = [math.radians(r.get("gh_deg")) for r in gps]
        mean_h = math.degrees(math.atan2(sum(map(math.sin, hs)), sum(map(math.cos, hs))))
        out["gps"] = {
            "sigma_in": math.sqrt(var_xy),
            "sigma_deg": statistics.stdev([wrap_deg(r.get("gh_deg") - mean_h) for r in gps]),
            "aussetzer_anteil": 1.0 - len(gps) / len(win),
        }
    dist = estimate_distance(win)
    if dist:
        out["distanz"] = dist
    return out


def estimate_distance(win):
    """Zeilen eines Stillstand-Fensters (Roboter steht vor einer Wand) -> {"sigma_in", "aussetzer_anteil"} oder None.
    sim_params.json hat nur ein sigma_in für alle Sensoren: es wird der quadratische Mittelwert der Streuungen der
    Sensoren mit genug gültigen Werten (Standardabweichung je Sensor). Ein Sensor ohne gültige Zelle gilt als nicht verbaut
    und zählt nicht zum Aussetzeranteil. Je Sensor steht die Streuung zusätzlich in der Ausgabe (print_distance)."""
    sigmas, total, valid_total = [], 0, 0
    for _, col in DISTANCE_COLUMNS:
        vals = [r.get(col) for r in win if r.get(col) is not None]
        if not vals:
            continue
        total += len(win)
        valid_total += len(vals)
        if len(vals) >= DISTANCE_MIN_SAMPLES:
            sigmas.append(statistics.stdev(vals))
    if not sigmas:
        return None
    return {"sigma_in": math.sqrt(statistics.fmean(s * s for s in sigmas)), "aussetzer_anteil": 1.0 - valid_total / total}


def distance_sigmas(win):
    """{Seitenname: Standardabweichung in} für die Ausgabe je Sensor (nur Sensoren mit genug gültigen Werten)."""
    out = {}
    for name, col in DISTANCE_COLUMNS:
        vals = [r.get(col) for r in win if r.get(col) is not None]
        if len(vals) >= DISTANCE_MIN_SAMPLES:
            out[name] = statistics.stdev(vals)
    return out


def estimate_calibration(drives, cycle_s=CYCLE_S):
    """drives: [(zeilen, wahre_laenge_in)] gerader Fahrten -> {"skalierung_fehler", "sigma_in_pro_takt" (ab 2 Fahrten)}."""
    meas = []
    for rows, true_in in drives:
        if not true_in > 0.0:
            raise DataError("wahre Länge muss > 0 sein")
        _refuse_fallback(rows, "Kalibrierfahrt")
        if any(r.get("gx_in") is not None for r in rows):
            raise DataError("Kalibrierfahrt mit GPS-Werten: die Fusion zieht die Pose zum GPS (has_gps = false fahren)")
        pts = [r for r in rows if r.get("x_in") is not None and r.get("y_in") is not None and r.get("t_s") is not None]
        if len(pts) < 2:
            raise DataError("Kalibrierfahrt ohne Pose")
        a, b = pts[0], pts[-1]
        # Takte nur im bewegten Abschnitt: echte Encoder rauschen nur in Bewegung (die Simulation auch im Stand, ADR-054).
        far = lambda r, p: math.hypot(r.get("x_in") - p.get("x_in"), r.get("y_in") - p.get("y_in")) > MOVE_MIN_IN
        i0 = max(0, next((i for i, r in enumerate(pts) if far(r, a)), 0) - 1)
        i1 = min(len(pts) - 1, max((i for i, r in enumerate(pts) if far(r, b)), default=len(pts) - 1) + 1)
        ticks = (pts[i1].get("t_s") - pts[i0].get("t_s")) / cycle_s
        if ticks <= 0:
            raise DataError("Kalibrierfahrt ohne Dauer")
        meas.append((math.hypot(b.get("x_in") - a.get("x_in"), b.get("y_in") - a.get("y_in")), true_in, ticks))
    ratio = statistics.fmean(m / w for m, w, _ in meas)
    out = {"skalierung_fehler": abs(ratio - 1.0)}
    if len(meas) >= 2:
        out["sigma_in_pro_takt"] = statistics.stdev((m - w * ratio) / math.sqrt(n) for m, w, n in meas)
    return out


# ---------------------------------------------------------------- sim_params.json (Text ersetzen, nicht neu formatieren)

def _json_spans(text):
    """Pfad (Tupel) -> (start, ende) des Werts im Text. Kleiner Scanner, nur für gültiges JSON."""
    spans = {}
    ws = " \t\r\n"

    def skip(i):
        while i < len(text) and text[i] in ws:
            i += 1
        return i

    def string(i):
        j = i + 1
        while text[j] != '"':
            j += 2 if text[j] == "\\" else 1
        return j + 1

    def value(i, path):
        i = skip(i)
        start = i
        c = text[i]
        if c == "{":
            i = skip(i + 1)
            while text[i] != "}":
                end = string(i)
                key = text[i + 1:end - 1]
                i = skip(end)
                i = value(i + 1, path + (key,))
                i = skip(i)
                if text[i] == ",":
                    i = skip(i + 1)
            i += 1
        elif c == "[":
            i = skip(i + 1)
            n = 0
            while text[i] != "]":
                i = skip(value(i, path + (n,)))
                n += 1
                if text[i] == ",":
                    i = skip(i + 1)
            i += 1
        elif c == '"':
            i = string(i)
        else:
            while i < len(text) and text[i] not in ",}] \t\r\n":
                i += 1
        spans[path] = (start, i)
        return i

    value(0, ())
    return spans


def _fmt(v, digits=3):
    """Drei gültige Stellen, ohne Exponent (wie die übrigen Zahlen in sim_params.json)."""
    if v == 0.0:
        return "0.0"
    decimals = max(1, min(12, digits - 1 - int(math.floor(math.log10(abs(v))))))
    s = "%.*f" % (decimals, v)
    s = s.rstrip("0")
    return s + "0" if s.endswith(".") else s


def patch_params(text, robot, est, date, ticket):
    """Setzt die geschätzten Werte in roboter.<robot>.sensoren.<gruppe>.<schluessel> und je Gruppe "quelle"."""
    import json
    data = json.loads(text)
    spans = _json_spans(text)
    edits = []
    for group, values in est.items():
        gpath = ("roboter", robot, "sensoren", group)
        if gpath not in spans:
            raise DataError("sim_params: %s fehlt" % ".".join(gpath))
        gdata = data["roboter"][robot]["sensoren"][group]
        for key, v in values.items():
            if gpath + (key,) not in spans:
                raise DataError("sim_params: %s fehlt" % ".".join(gpath + (key,)))
            s, e = spans[gpath + (key,)]
            edits.append((s, e, _fmt(v)))
        rest = sorted(k for k, x in gdata.items() if k != "quelle" and k not in values and isinstance(x, (int, float)))
        quelle = "gemessen %s, %s: %s" % (date, ticket, ", ".join(sorted(values)))
        if rest:
            quelle += "; Rest schaetzung"
        quoted = json.dumps(quelle, ensure_ascii=False)
        if gpath + ("quelle",) in spans:
            s, e = spans[gpath + ("quelle",)]
            edits.append((s, e, quoted))
        else:
            s, e = spans[gpath]
            close = e - 1
            before = close
            while text[before - 1] in " \t\r\n":
                before -= 1
            edits.append((before, before, ', "quelle": ' + quoted))
    for s, e, new in sorted(edits, key=lambda x: x[0], reverse=True):
        text = text[:s] + new + text[e:]
    json.loads(text)  # muss gültig bleiben
    return text


# ---------------------------------------------------------------- Kommandozeile

def _read_robot_log(path, robot):
    head, rows = log_plot.read_log(path)
    if head.get("robot") != robot:
        raise DataError("%s: Log ist von robot=%s, nicht %s" % (path, head.get("robot"), robot))
    return rows


def _show_or_write(path, old, new, apply, label):
    if old == new:
        print("%s: keine Änderung" % label)
        return
    sys.stdout.write(unified_diff(old, new, os.path.relpath(path, ROOT) if path.startswith(ROOT) else path))
    if apply:
        with open(path, "w", encoding="utf-8", newline="") as f:
            f.write(new)
        print("%s: geschrieben" % label)
    else:
        print("%s: nur Vorschlag (mit --apply schreiben)" % label)


def cmd_tuning(a):
    config = a.config or os.path.join(ROOT, "config", a.robot + ".hpp")
    with open(a.file, encoding="utf-8", newline="") as f:
        values = parse_tuning(f.read(), load_bounds())
    with open(config, encoding="utf-8", newline="") as f:
        old = f.read()
    _show_or_write(config, old, patch_config(old, values), a.apply, config)


def cmd_modell(a):
    if not a.still and not a.kalib:
        raise DataError("nichts zu schätzen: --still und/oder --kalib angeben")
    est = {}
    if a.still:
        if a.von is None or a.bis is None:
            raise DataError("--still braucht --von und --bis (Sekunden)")
        est.update(estimate_still(_read_robot_log(a.still, a.robot), a.von, a.bis))
    if a.kalib:
        drives = []
        for item in a.kalib:
            path, sep, true_in = item.rpartition("=")
            if not sep:
                raise DataError("--kalib erwartet LOG=WAHRE_LAENGE_IN, nicht %r" % item)
            drives.append((_read_robot_log(path, a.robot), float(true_in)))
        est["tracking"] = estimate_calibration(drives, a.takt_s)
    for group in sorted(est):
        for key, v in sorted(est[group].items()):
            print("%-9s %-24s %s" % (group, key, _fmt(v)))
    if "distanz" in est:
        win = [r for r in _read_robot_log(a.still, a.robot) if a.von <= (r.get("t_s") or 0.0) <= a.bis]
        print("Distanz je Sensor (Streuung in): " + ", ".join("%s %s" % (n, _fmt(s)) for n, s in distance_sigmas(win).items()))
    else:
        print(DISTANCE_NOTE)
    with open(a.params, encoding="utf-8", newline="") as f:
        old = f.read()
    new = patch_params(old, a.robot, est, a.datum, a.ticket)
    _show_or_write(a.params, old, new, a.apply, a.params)


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = p.add_subparsers(dest="cmd", required=True)
    t = sub.add_parser("tuning", help="Tuning-Datei der SD-Karte -> config/<roboter>.hpp")
    t.add_argument("--robot", required=True, choices=("robot_a", "robot_b"))
    t.add_argument("--config", help="Standard: config/<roboter>.hpp")
    t.add_argument("--apply", action="store_true")
    t.add_argument("file")
    m = sub.add_parser("modell", help="echte Logs -> sim/sim_params.json")
    m.add_argument("--robot", required=True, choices=("robot_a", "robot_b"))
    m.add_argument("--params", default=os.path.join(ROOT, "sim", "sim_params.json"))
    m.add_argument("--ticket", required=True, help="Ticket der Messung, z. B. D-24 (steht in quelle)")
    m.add_argument("--datum", default=datetime.date.today().isoformat())
    m.add_argument("--still", help="Log mit Stillstand")
    m.add_argument("--von", type=float)
    m.add_argument("--bis", type=float)
    m.add_argument("--kalib", action="append", default=[], help="LOG=WAHRE_LAENGE_IN (mehrfach)")
    m.add_argument("--takt-s", type=float, default=CYCLE_S)
    m.add_argument("--apply", action="store_true")
    a = p.parse_args(argv)
    try:
        cmd_tuning(a) if a.cmd == "tuning" else cmd_modell(a)
    except (DataError, log_plot.LogError, OSError, ValueError) as e:
        print("Fehler: %s" % e, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
