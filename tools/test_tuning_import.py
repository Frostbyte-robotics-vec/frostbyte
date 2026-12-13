"""Tests für tools/tuning_import.py (D-23). Alle Werte synthetisch: bekannte Werte rein, dieselben Werte raus (± Toleranz aus der
Stichprobengröße, etwa 4 Standardfehler des Schätzers)."""
import json
import math
import os
import random
import shutil
import tempfile
import unittest

import log_plot
import tuning_import as ti

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

GOOD_TUNING = (
    "# frostbyte-tuning v1\n"
    "lat.kp=1.05\nlat.ki=0.02\nlat.kd=0.085\nlat.iz=3\n"
    "ang.kp=0.155\nang.ki=0.45\nang.kd=0.012\nang.iz=12.5\n"
)

CONFIG_SNIPPET = """// Kopf
inline constexpr frostbyte::PidGains lateral_pid{
    .kp = 1.0, .ki = 0.0, .kd = 0.08, .i_zone = 0.0, .i_max_v = 2.0, .out_max_v = 12.0};
inline constexpr frostbyte::PidGains angular_pid{
    .kp = 0.15, .ki = 0.5, .kd = 0.01, .i_zone = 10.0, .i_max_v = 2.0, .out_max_v = 12.0};
// Fuss
"""

PARAMS_SNIPPET = """{
  "rauschen_profile": { "realistic": { "skala": 1.0 } },
  "roboter": {
    "robot_a": {
      "masse_lb": 15.0,
      "sensoren": {
        "tracking": { "skalierung_fehler": 0.005, "sigma_in_pro_takt": 0.01 },
        "imu": { "drift_deg_pro_min": 1.0, "sigma_deg": 0.05 },
        "gps": { "sigma_in": 0.5, "sigma_deg": 1.0, "aussetzer_anteil": 0.02, "guete_verlust_pro_in_s": 0.02, "quelle": "schaetzung" },
        "distanz": { "aktiv": false, "reichweite_in": 78.0, "sigma_in": 0.3, "aussetzer_anteil": 0.02, "quelle": "schaetzung" }
      }
    },
    "robot_b": {
      "sensoren": {
        "imu": { "drift_deg_pro_min": 1.0, "sigma_deg": 0.05 }
      }
    }
  }
}
"""


def log_text(robot, rows):
    """rows: Liste von Dicts {spalte: wert}; fehlende Spalten leer."""
    out = ["# frostbyte-log v2 robot=%s source=robot seed=- build=test\n" % robot, ",".join(log_plot.COLUMNS) + "\n"]
    for r in rows:
        cells = []
        for c in log_plot.COLUMNS:
            v = r.get(c)
            cells.append("" if v is None else (v if isinstance(v, str) else "%.3f" % v))  # wie lib/core/log_format.hpp
        out.append(",".join(cells) + "\n")
    return "".join(out)


class Tmp(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.addCleanup(lambda: shutil.rmtree(self.dir, ignore_errors=True))

    def write(self, name, text):
        p = os.path.join(self.dir, name)
        with open(p, "w", encoding="utf-8", newline="") as f:
            f.write(text)
        return p


class TuningFileTest(unittest.TestCase):
    def test_gueltige_datei_liefert_werte_als_text(self):
        v = ti.parse_tuning(GOOD_TUNING, ti.load_bounds())
        self.assertEqual(v["lat.kp"], "1.05")
        self.assertEqual(v["ang.iz"], "12.5")
        self.assertEqual(len(v), 8)

    def test_grenzen_kommen_aus_tuning_hpp(self):
        b = ti.load_bounds()
        self.assertEqual(sorted(b), sorted(["lat.kp", "lat.ki", "lat.kd", "lat.iz", "ang.kp", "ang.ki", "ang.kd", "ang.iz"]))
        self.assertTrue(all(lo < hi for lo, hi in b.values()))

    def test_ganz_oder_gar_nicht_wie_adr_020(self):
        b = ti.load_bounds()
        bad = {
            "falsche Version": GOOD_TUNING.replace("v1", "v2"),
            "abgeschnitten": GOOD_TUNING[:-1],
            "Schlüssel fehlt": GOOD_TUNING.replace("ang.iz=12.5\n", ""),
            "doppelt": GOOD_TUNING + "lat.kp=1.0\n",
            "unbekannt": GOOD_TUNING + "lat.xx=1.0\n",
            "Müll hinter dem Wert": GOOD_TUNING.replace("lat.kp=1.05", "lat.kp=1.05x"),
            "Leerzeichen hinten": GOOD_TUNING.replace("lat.kp=1.05", "lat.kp=1.05 "),
            "nicht endlich": GOOD_TUNING.replace("lat.kp=1.05", "lat.kp=inf"),
            "außerhalb der Grenzen": GOOD_TUNING.replace("ang.kp=0.155", "ang.kp=99"),
            "Python-Unterstrich": GOOD_TUNING.replace("lat.iz=3", "lat.iz=1_0"),
            "ohne Gleichheitszeichen": GOOD_TUNING.replace("lat.kp=1.05", "lat.kp 1.05"),
        }
        for name, text in bad.items():
            with self.subTest(name):
                with self.assertRaises(ti.DataError):
                    ti.parse_tuning(text, b)


class ConfigPatchTest(unittest.TestCase):
    def test_nur_die_vier_werte_je_regler_als_text_aus_der_datei(self):
        v = ti.parse_tuning(GOOD_TUNING, ti.load_bounds())
        new = ti.patch_config(CONFIG_SNIPPET, v)
        self.assertIn(".kp = 1.05, .ki = 0.02, .kd = 0.085, .i_zone = 3, .i_max_v = 2.0, .out_max_v = 12.0};", new)
        self.assertIn(".kp = 0.155, .ki = 0.45, .kd = 0.012, .i_zone = 12.5, .i_max_v = 2.0", new)
        self.assertTrue(new.startswith("// Kopf\n") and new.endswith("// Fuss\n"))
        diff = ti.unified_diff(CONFIG_SNIPPET, new, "config/robot_a.hpp")
        self.assertIn("-    .kp = 1.0, .ki = 0.0", diff)
        self.assertIn("+    .kp = 1.05, .ki = 0.02", diff)

    def test_echte_config_dateien_haben_beide_regler_genau_einmal(self):
        for robot in ("robot_a", "robot_b"):
            with self.subTest(robot):
                with open(os.path.join(ROOT, "config", robot + ".hpp"), encoding="utf-8") as f:
                    text = f.read()
                for name in ("lateral_pid", "angular_pid"):
                    self.assertEqual(len(ti.find_pid_blocks(text, name)), 1)

    def test_fehlender_block_wird_abgelehnt(self):
        with self.assertRaises(ti.DataError):
            ti.patch_config("// leer\n", ti.parse_tuning(GOOD_TUNING, ti.load_bounds()))


class TuningCliTest(Tmp):
    def test_ohne_apply_nur_diff_mit_apply_geschrieben(self):
        cfg = self.write("robot_a.hpp", CONFIG_SNIPPET)
        tun = self.write("tuning.txt", GOOD_TUNING)
        self.assertEqual(ti.main(["tuning", "--robot", "robot_a", "--config", cfg, tun]), 0)
        with open(cfg, encoding="utf-8") as f:
            self.assertEqual(f.read(), CONFIG_SNIPPET)
        self.assertEqual(ti.main(["tuning", "--robot", "robot_a", "--config", cfg, "--apply", tun]), 0)
        with open(cfg, encoding="utf-8") as f:
            self.assertIn(".kp = 1.05", f.read())

    def test_ungueltige_datei_exit_1_nichts_geaendert(self):
        cfg = self.write("robot_a.hpp", CONFIG_SNIPPET)
        tun = self.write("tuning.txt", GOOD_TUNING[:-1])
        self.assertEqual(ti.main(["tuning", "--robot", "robot_a", "--config", cfg, "--apply", tun]), 1)
        with open(cfg, encoding="utf-8") as f:
            self.assertEqual(f.read(), CONFIG_SNIPPET)


def still_rows(rng, seconds=60.0, dt=0.02, drift_deg_min=1.5, imu_sigma=0.05, gps_sigma=0.4, gps_sigma_deg=1.5,
               dropout=0.05, with_gps=True, h0=30.0):
    rows = []
    n = int(round(seconds / dt))
    for i in range(n):
        t = i * dt
        r = {"t_s": t, "robot": "robot_a", "x_in": 10.0, "y_in": -20.0,
             "h_deg": h0 + drift_deg_min / 60.0 * t + rng.gauss(0.0, imu_sigma)}
        if with_gps and rng.random() >= dropout:
            r.update({"gx_in": 10.0 + rng.gauss(0.0, gps_sigma), "gy_in": -20.0 + rng.gauss(0.0, gps_sigma),
                      "gh_deg": ti.wrap_deg(179.0 + rng.gauss(0.0, gps_sigma_deg)), "g_err_in": 0.5})
        rows.append(r)
    return rows


def with_distance(rows, rng, sigma, true_in=(30.0, None, 41.0, None), dropout=0.0, valid_only=None):
    """Distanzspalten (v2) in Stillstand-Zeilen: true_in = Wandabstand vorn, hinten, links, rechts; None = nicht verbaut."""
    for r in rows:
        for col, d in zip(("d_front_in", "d_back_in", "d_left_in", "d_right_in"), true_in):
            if d is not None and rng.random() >= dropout:
                r[col] = d + rng.gauss(0.0, sigma)
    return rows


class DistanceEstimateTest(unittest.TestCase):
    def test_sigma_aus_stillstand_je_sensor_und_quadratischer_mittelwert(self):
        rng = random.Random(21)
        rows = with_distance(still_rows(rng, with_gps=False), rng, 0.25, true_in=(30.0, None, 41.0, 12.0), dropout=0.04)
        est = ti.estimate_still(rows, 0.0, 60.0)["distanz"]
        # 3 Sensoren mit je ~2900 Werten: Standardfehler der Streuung ~0,2 %
        self.assertAlmostEqual(est["sigma_in"], 0.25, delta=0.01)
        self.assertAlmostEqual(est["aussetzer_anteil"], 0.04, delta=0.01)  # nur verbaute Sensoren zählen
        per = ti.distance_sigmas(rows)
        self.assertEqual(sorted(per), ["links", "rechts", "vorn"])
        for v in per.values():
            self.assertAlmostEqual(v, 0.25, delta=0.02)

    def test_unterschiedliche_sensoren_ergeben_rms(self):
        rng = random.Random(22)
        rows = still_rows(rng, with_gps=False)
        for r in rows:
            r["d_front_in"] = 30.0 + rng.gauss(0.0, 0.1)
            r["d_right_in"] = 12.0 + rng.gauss(0.0, 0.5)
        est = ti.estimate_still(rows, 0.0, 60.0)["distanz"]
        self.assertAlmostEqual(est["sigma_in"], math.sqrt((0.1 ** 2 + 0.5 ** 2) / 2), delta=0.01)

    def test_v1_log_oder_zu_wenige_werte_ergeben_keinen_distanzwert(self):
        rng = random.Random(23)
        self.assertNotIn("distanz", ti.estimate_still(still_rows(rng, with_gps=False), 0.0, 60.0))
        rows = still_rows(rng, with_gps=False)
        for r in rows[:ti.DISTANCE_MIN_SAMPLES - 1]:
            r["d_front_in"] = 30.0
        self.assertNotIn("distanz", ti.estimate_still(rows, 0.0, 60.0))
        self.assertIn("D-27", ti.DISTANCE_NOTE)

    def test_fahrender_roboter_wird_vor_der_distanz_abgelehnt(self):
        rng = random.Random(24)
        rows = with_distance(still_rows(rng, with_gps=False), rng, 0.25)
        for i, r in enumerate(rows):
            r["x_in"] = 10.0 + i * 0.01
        with self.assertRaises(ti.DataError):
            ti.estimate_still(rows, 0.0, 60.0)


class StillEstimateTest(unittest.TestCase):
    def test_imu_drift_und_rauschen(self):
        rows = still_rows(random.Random(1))
        est = ti.estimate_still(rows, 0.0, 60.0)
        # 3000 Punkte über 60 s: Standardfehler der Steigung ~0,003 °/min, der Streuung ~0,0007 °
        self.assertAlmostEqual(est["imu"]["drift_deg_pro_min"], 1.5, delta=0.015)
        self.assertAlmostEqual(est["imu"]["sigma_deg"], 0.05, delta=0.003)

    def test_drift_nach_unten_ergibt_betrag(self):
        est = ti.estimate_still(still_rows(random.Random(2), drift_deg_min=-0.8), 0.0, 60.0)
        self.assertAlmostEqual(est["imu"]["drift_deg_pro_min"], 0.8, delta=0.015)

    def test_gps_streuung_und_aussetzer(self):
        est = ti.estimate_still(still_rows(random.Random(3)), 0.0, 60.0)
        g = est["gps"]
        # ~2850 Messungen: Standardfehler sigma_in ~0,005, sigma_deg ~0,02, Aussetzer-Anteil ~0,004
        self.assertAlmostEqual(g["sigma_in"], 0.4, delta=0.025)
        self.assertAlmostEqual(g["sigma_deg"], 1.5, delta=0.08)  # um ±180° herum: Wrap muss stimmen
        self.assertAlmostEqual(g["aussetzer_anteil"], 0.05, delta=0.016)

    def test_ohne_gps_keine_gps_werte(self):
        est = ti.estimate_still(still_rows(random.Random(4), with_gps=False), 0.0, 60.0)
        self.assertNotIn("gps", est)

    def test_fenster_mit_bewegung_wird_verweigert(self):
        rows = still_rows(random.Random(5))
        for r in rows[1500:]:
            r["x_in"] = 12.0
        with self.assertRaises(ti.DataError):
            ti.estimate_still(rows, 0.0, 60.0)
        # nur der ruhige Teil: geht
        ti.estimate_still(rows, 0.0, 29.0)

    def test_rueckfall_der_odometrie_im_log_wird_verweigert(self):
        # Nach ODO:FALLBACK misst die Pose die Antriebsencoder (nach :IMU auch das Heading), auch außerhalb des Fensters.
        rows = still_rows(random.Random(10))
        rows[3]["event"] = "PHASE:DRIVER;ODO:FALLBACK:IMU"
        with self.assertRaises(ti.DataError):
            ti.estimate_still(rows, 10.0, 60.0)

    def test_zu_kurzes_fenster_wird_verweigert(self):
        with self.assertRaises(ti.DataError):
            ti.estimate_still(still_rows(random.Random(6)), 0.0, 5.0)


def drive_rows(measured_in, seconds, dt=0.02, stand_s=0.0):
    """Gerade Fahrt über `seconds`, davor und danach `stand_s` Stillstand."""
    n = int(round(seconds / dt)) + 1
    k = int(round(stand_s / dt))
    xs = [0.0] * k + [measured_in * i / (n - 1) for i in range(n)] + [measured_in] * k
    return [{"t_s": i * dt, "robot": "robot_a", "x_in": x, "y_in": 0.0, "h_deg": 0.0} for i, x in enumerate(xs)]


class CalibrationTest(unittest.TestCase):
    def test_skalierung_und_rauschen_je_takt(self):
        rng = random.Random(7)
        scale, sigma_tick, cycle_s = 1.012, 0.02, 0.01
        drives = []
        for k in range(200):
            true_in = (48.0, 72.0, 96.0)[k % 3]
            seconds = 2.0 + true_in / 40.0
            ticks = seconds / cycle_s
            measured = true_in * scale + sigma_tick * math.sqrt(ticks) * rng.gauss(0.0, 1.0)
            drives.append((drive_rows(measured, seconds), true_in))
        est = ti.estimate_calibration(drives, cycle_s)
        # Standardfehler: Skalierung ~0,0003, Streuung bei 200 Fahrten ~5 %
        self.assertAlmostEqual(est["skalierung_fehler"], 0.012, delta=0.0015)
        self.assertAlmostEqual(est["sigma_in_pro_takt"], 0.02, delta=0.004)

    def test_stillstand_vor_und_nach_der_fahrt_zaehlt_nicht(self):
        rng = random.Random(11)
        plain, padded = [], []
        for k in range(10):
            measured = 72.0 * 1.01 + rng.gauss(0.0, 0.3)
            plain.append((drive_rows(measured, 3.0), 72.0))
            padded.append((drive_rows(measured, 3.0, stand_s=5.0), 72.0))
        a, b = ti.estimate_calibration(plain), ti.estimate_calibration(padded)
        self.assertAlmostEqual(a["skalierung_fehler"], b["skalierung_fehler"], places=9)
        self.assertAlmostEqual(a["sigma_in_pro_takt"], b["sigma_in_pro_takt"], delta=0.02 * a["sigma_in_pro_takt"])

    def test_kalibrierfahrt_mit_gps_wird_verweigert(self):
        # Mit GPS (has_gps, D-20) zieht die Fusion x_in zum GPS: die Länge wäre nicht die der Tracking-Räder.
        rows = drive_rows(72.5, 3.0)
        rows[10].update({"gx_in": 5.0, "gy_in": 0.0, "gh_deg": 0.0, "g_err_in": 0.5})
        with self.assertRaises(ti.DataError):
            ti.estimate_calibration([(rows, 72.0)])

    def test_kalibrierfahrt_nach_rueckfall_wird_verweigert(self):
        rows = drive_rows(72.5, 3.0)
        rows[0]["event"] = "ODO:FALLBACK:PARALLEL_INVALID"
        with self.assertRaises(ti.DataError):
            ti.estimate_calibration([(rows, 72.0)])

    def test_eine_fahrt_nur_skalierung(self):
        est = ti.estimate_calibration([(drive_rows(97.0, 4.0), 96.0)], 0.01)
        self.assertAlmostEqual(est["skalierung_fehler"], 1.0 / 96.0, places=9)
        self.assertNotIn("sigma_in_pro_takt", est)

    def test_wahre_laenge_muss_positiv_sein(self):
        with self.assertRaises(ti.DataError):
            ti.estimate_calibration([(drive_rows(10.0, 1.0), 0.0)], 0.01)


class ParamsPatchTest(unittest.TestCase):
    def test_nur_zielpfade_aendern_sich_quelle_nennt_die_gemessenen_schluessel(self):
        est = {"imu": {"drift_deg_pro_min": 0.8312, "sigma_deg": 0.04123},
               "gps": {"sigma_in": 0.3871, "aussetzer_anteil": 0.0412}}
        new = ti.patch_params(PARAMS_SNIPPET, "robot_a", est, "2027-01-10", "D-24")
        before, after = json.loads(PARAMS_SNIPPET), json.loads(new)
        s = after["roboter"]["robot_a"]["sensoren"]
        self.assertEqual(s["imu"]["drift_deg_pro_min"], 0.831)
        self.assertEqual(s["imu"]["sigma_deg"], 0.0412)
        self.assertEqual(s["gps"]["sigma_in"], 0.387)
        self.assertEqual(s["gps"]["sigma_deg"], 1.0)  # nicht gemessen: bleibt
        self.assertEqual(s["imu"]["quelle"], "gemessen 2027-01-10, D-24: drift_deg_pro_min, sigma_deg")
        self.assertEqual(s["gps"]["quelle"],
                         "gemessen 2027-01-10, D-24: aussetzer_anteil, sigma_in; Rest schaetzung")
        # alles andere unverändert (tief verglichen)
        for grp, keys in est.items():
            for k in keys:
                del s[grp][k]
                del before["roboter"]["robot_a"]["sensoren"][grp][k]
            del s[grp]["quelle"]
            before["roboter"]["robot_a"]["sensoren"][grp].pop("quelle", None)
        self.assertEqual(before, after)
        # Text außerhalb der Zielwerte bleibt Zeichen für Zeichen (keine Neuformatierung)
        self.assertIn('"masse_lb": 15.0,', new)
        self.assertEqual(new.count("\n"), PARAMS_SNIPPET.count("\n"))

    def test_unbekannter_pfad_wird_abgelehnt(self):
        with self.assertRaises(ti.DataError):
            ti.patch_params(PARAMS_SNIPPET, "robot_b", {"gps": {"sigma_in": 0.3}}, "2027-01-10", "D-24")

    def test_echte_sim_params_haben_alle_zielschluessel(self):
        with open(os.path.join(ROOT, "sim", "sim_params.json"), encoding="utf-8") as f:
            text = f.read()
        est = {"tracking": {"skalierung_fehler": 0.01, "sigma_in_pro_takt": 0.02},
               "imu": {"drift_deg_pro_min": 0.5, "sigma_deg": 0.02},
               "gps": {"sigma_in": 0.3, "sigma_deg": 0.8, "aussetzer_anteil": 0.01}}
        for robot in ("robot_a", "robot_b"):
            with self.subTest(robot):
                json.loads(ti.patch_params(text, robot, est, "2027-01-10", "D-24"))


class ModelCliTest(Tmp):
    def test_ende_zu_ende_still_und_kalibrierung(self):
        params = self.write("sim_params.json", PARAMS_SNIPPET)
        still = self.write("still.csv", log_text("robot_a", still_rows(random.Random(8))))
        k1 = self.write("k1.csv", log_text("robot_a", drive_rows(48.5, 3.0)))
        k2 = self.write("k2.csv", log_text("robot_a", drive_rows(72.9, 4.0)))
        args = ["modell", "--robot", "robot_a", "--params", params, "--ticket", "D-24", "--datum", "2027-01-10",
                "--still", still, "--von", "0", "--bis", "60", "--kalib", k1 + "=48", "--kalib", k2 + "=72"]
        self.assertEqual(ti.main(args), 0)
        with open(params, encoding="utf-8") as f:
            self.assertEqual(f.read(), PARAMS_SNIPPET)  # ohne --apply nichts geschrieben
        self.assertEqual(ti.main(args + ["--apply"]), 0)
        with open(params, encoding="utf-8") as f:
            s = json.load(f)["roboter"]["robot_a"]["sensoren"]
        self.assertAlmostEqual(s["imu"]["drift_deg_pro_min"], 1.5, delta=0.02)
        self.assertIn("gemessen 2027-01-10, D-24", s["tracking"]["quelle"])
        self.assertIn("gemessen 2027-01-10, D-24", s["gps"]["quelle"])

    def test_falscher_roboter_im_log_wird_abgelehnt(self):
        params = self.write("sim_params.json", PARAMS_SNIPPET)
        still = self.write("still.csv", log_text("robot_b", still_rows(random.Random(9))))
        self.assertEqual(ti.main(["modell", "--robot", "robot_a", "--params", params, "--ticket", "D-24",
                                  "--still", still, "--von", "0", "--bis", "60"]), 1)

    def test_distanz_ende_zu_ende_nur_mit_apply_und_quelle(self):
        rng = random.Random(25)
        params = self.write("sim_params.json", PARAMS_SNIPPET)
        still = self.write("still.csv", log_text("robot_a", with_distance(still_rows(rng, with_gps=False), rng, 0.4)))
        args = ["modell", "--robot", "robot_a", "--params", params, "--ticket", "D-27", "--datum", "2027-01-10",
                "--still", still, "--von", "0", "--bis", "60"]
        self.assertEqual(ti.main(args), 0)
        with open(params, encoding="utf-8") as f:
            self.assertEqual(f.read(), PARAMS_SNIPPET)  # ohne --apply nichts geschrieben
        self.assertEqual(ti.main(args + ["--apply"]), 0)
        with open(params, encoding="utf-8") as f:
            d = json.load(f)["roboter"]["robot_a"]["sensoren"]["distanz"]
        self.assertAlmostEqual(d["sigma_in"], 0.4, delta=0.02)
        self.assertEqual(d["aktiv"], False)  # nur Messwerte werden ersetzt
        self.assertIn("gemessen 2027-01-10, D-27", d["quelle"])

    def test_v1_log_wird_gelesen_und_meldet_keine_distanz(self):
        params = self.write("sim_params.json", PARAMS_SNIPPET)
        text = log_text("robot_a", still_rows(random.Random(26), with_gps=False))
        lines = text.split("\n")
        lines[0] = lines[0].replace("v2", "v1")
        lines[1] = ",".join(log_plot.COLUMNS_V1)
        v1 = "\n".join(lines[:2] + [ln.rsplit(",", 4)[0] for ln in lines[2:-1]]) + "\n"
        still = self.write("v1.csv", v1)
        self.assertEqual(ti.main(["modell", "--robot", "robot_a", "--params", params, "--ticket", "D-27", "--still", still,
                                  "--von", "0", "--bis", "60", "--apply"]), 0)
        with open(params, encoding="utf-8") as f:
            self.assertEqual(json.load(f)["roboter"]["robot_a"]["sensoren"]["distanz"]["sigma_in"], 0.3)


if __name__ == "__main__":
    unittest.main()
