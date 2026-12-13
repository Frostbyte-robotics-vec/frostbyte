import json
import os
import tempfile
import unittest

import sim_report

COLS = ("t_s,robot,x_in,y_in,h_deg,gx_in,gy_in,gh_deg,g_err_in,tx_in,ty_in,th_deg,lift_deg,arm_deg,claw_in,"
        "lift_set_deg,arm_set_deg,cycle,route_step,has_cup,has_pin,pin_yellow_up,score,cpu_ms,batt_v,temp_max_c,event")


def row(t, robot, est=None, gps=None, truth=None, score="", event=""):
    c = [""] * 27
    c[0], c[1] = f"{t:.3f}", robot
    if est:
        c[2], c[3], c[4] = (str(v) for v in est)
    if gps:
        c[5], c[6], c[7], c[8] = (str(v) for v in gps)
    if truth:
        c[9], c[10], c[11] = (str(v) for v in truth)
    c[22], c[26] = str(score), event
    return ",".join(c)


def write_run(d, i, robot, rows):
    with open(os.path.join(d, f"run{i:03d}_{robot}.csv"), "w", encoding="utf-8") as f:
        f.write(f"# frostbyte-log v1 robot={robot} source=sim seed={i} build=demo\n{COLS}\n")
        f.write("\n".join(rows) + "\n")


class FailureTest(unittest.TestCase):
    def test_timeouts_per_state(self):
        with tempfile.TemporaryDirectory() as d:
            write_run(d, 0, "robot_a", [row(0.0, "robot_a", event="TIMEOUT:GREIFEN"),
                                        row(0.02, "robot_a", event="TIMEOUT:GREIFEN;BLOCKED"),
                                        row(0.04, "robot_a", event="TIMEOUT:HEBEN")])
            write_run(d, 1, "robot_a", [row(0.0, "robot_a", event="TIMEOUT:GREIFEN"), row(0.02, "robot_a")])
            write_run(d, 2, "robot_a", [row(0.0, "robot_a")])
            m = sim_report.run_metrics(os.path.join(d, "run000_robot_a.csv"))
            self.assertEqual(m["timeouts"], {"GREIFEN": 2, "HEBEN": 1})
            f = sim_report.summarize(d)["robots"]["robot_a"]["failures_by_state"]
            self.assertEqual(f, {"GREIFEN": {"total": 3, "runs": 2}, "HEBEN": {"total": 1, "runs": 1}})
            self.assertIn("GREIFEN", sim_report.html_report(sim_report.summarize(d), []))


class LogV2Test(unittest.TestCase):
    def test_v2_log_mit_distanzspalten_wird_gelesen(self):
        extra = ",d_front_in,d_back_in,d_left_in,d_right_in"
        with tempfile.TemporaryDirectory() as d:
            with open(os.path.join(d, "run000_robot_a.csv"), "w", encoding="utf-8") as f:
                f.write("# frostbyte-log v2 robot=robot_a source=sim seed=0 build=demo\n" + COLS + extra + "\n")
                f.write(row(0.0, "robot_a", event="TIMEOUT:GREIFEN", score=7) + ",,,,30.5\n")
            m = sim_report.run_metrics(os.path.join(d, "run000_robot_a.csv"))
            self.assertEqual(m["timeouts"], {"GREIFEN": 1})
            self.assertEqual(m["score"], 7)


class PercentileTest(unittest.TestCase):
    def test_interpolation(self):
        self.assertEqual(sim_report.percentile([1, 2, 3, 4, 5], 50), 3)
        self.assertAlmostEqual(sim_report.percentile([0, 10], 10), 1.0)
        self.assertEqual(sim_report.percentile([7], 90), 7)

    def test_empty(self):
        self.assertIsNone(sim_report.percentile([], 50))


class MetricsTest(unittest.TestCase):
    def test_counts_errors_and_gps(self):
        with tempfile.TemporaryDirectory() as d:
            write_run(d, 0, "robot_a", [
                row(0.0, "robot_a", est=(0, 0, 0), gps=(0, 0, 0, 0.5), truth=(0, 0, 0)),
                row(0.02, "robot_a", est=(3, 4, 0), truth=(0, 0, 0), event="COLLISION:wall"),
                row(0.04, "robot_a", est=(0, 0, 0), gps=(0, 0, 0, 0.5), truth=(0, 0, 0),
                    event="COLLISION:robot_b;RULE:SG2"),
                row(0.06, "robot_a", est=(0, 0, 0), truth=(0, 0, 0)),
            ])
            m = sim_report.run_metrics(os.path.join(d, "run000_robot_a.csv"))
            self.assertEqual(m["rows"], 4)
            self.assertAlmostEqual(m["odo_err_max_in"], 5.0)
            self.assertAlmostEqual(m["odo_err_final_in"], 0.0)
            self.assertAlmostEqual(m["gps_valid_fraction"], 0.5)
            self.assertEqual(m["wall_contacts"], 1)
            self.assertEqual(m["robot_contacts"], 1)
            self.assertEqual(m["rule_violations"], 1)
            self.assertIsNone(m["score"])

    def test_score_is_last_value(self):
        with tempfile.TemporaryDirectory() as d:
            write_run(d, 0, "robot_b", [row(0.0, "robot_b", score=0), row(0.02, "robot_b", score=14)])
            self.assertEqual(sim_report.run_metrics(os.path.join(d, "run000_robot_b.csv"))["score"], 14)

    def test_robot_without_pose_has_no_error(self):
        with tempfile.TemporaryDirectory() as d:
            write_run(d, 0, "robot_b", [row(0.0, "robot_b"), row(0.02, "robot_b")])
            m = sim_report.run_metrics(os.path.join(d, "run000_robot_b.csv"))
            self.assertIsNone(m["odo_err_max_in"])
            self.assertIsNone(m["gps_valid_fraction"])


class SummaryTest(unittest.TestCase):
    def make_dir(self, d, runs, violations_in_run=None):
        for i in range(runs):
            ev = "RULE:SG6" if i == violations_in_run else ""
            write_run(d, i, "robot_a", [row(0.0, "robot_a", est=(0, 0, 0), truth=(0, 0, 0), score=i * 10, event=ev)])
            write_run(d, i, "robot_b", [row(0.0, "robot_b", est=(0, 0, 0), truth=(0, 0, 0), score=i * 10)])  # Teamsumme: in beiden Logs gleich (ADR-026)

    def test_summary_percentiles_over_runs(self):
        with tempfile.TemporaryDirectory() as d:
            self.make_dir(d, 11)
            s = sim_report.summarize(d)
            self.assertEqual(s["runs"], 11)
            st = s["robots"]["robot_a"]["score"]
            self.assertEqual(st["median"], 50)
            self.assertAlmostEqual(st["p10"], 10.0)
            self.assertAlmostEqual(st["p90"], 90.0)
            self.assertEqual(s["rule_violations"], 0)

    def test_missing_score_is_none_not_zero(self):
        with tempfile.TemporaryDirectory() as d:
            write_run(d, 0, "robot_a", [row(0.0, "robot_a")])
            write_run(d, 0, "robot_b", [row(0.0, "robot_b")])
            self.assertIsNone(sim_report.summarize(d)["robots"]["robot_a"]["score"])

    def test_no_runs_is_error(self):
        with tempfile.TemporaryDirectory() as d:
            with self.assertRaises(SystemExit):
                sim_report.summarize(d)


class AcceptanceTest(unittest.TestCase):
    def test_rule_violation_fails(self):
        with tempfile.TemporaryDirectory() as d:
            SummaryTest().make_dir(d, 3, violations_in_run=1)
            s = sim_report.summarize(d)
            self.assertEqual(s["rule_violations"], 1)
            ok, msgs = sim_report.acceptance(s, {})
            self.assertFalse(ok)
            self.assertTrue(any("RULE" in m or "Regel" in m for m in msgs))

    def test_target_p10_checked_when_score_exists(self):
        with tempfile.TemporaryDirectory() as d:
            SummaryTest().make_dir(d, 11)  # Roboter A-P10 = 10
            s = sim_report.summarize(d)
            self.assertFalse(sim_report.acceptance(s, {"robot_a": 120})[0])
            self.assertTrue(sim_report.acceptance(s, {"robot_a": 10})[0])

    def test_target_not_checkable_without_score_is_reported(self):
        with tempfile.TemporaryDirectory() as d:
            write_run(d, 0, "robot_a", [row(0.0, "robot_a")])
            write_run(d, 0, "robot_b", [row(0.0, "robot_b")])
            ok, msgs = sim_report.acceptance(sim_report.summarize(d), {"robot_a": 120})
            self.assertTrue(ok)  # kein Verstoß ...
            self.assertTrue(any("nicht geprüft" in m for m in msgs))  # ... aber ausdrücklich nicht geprüft


class AllianceTargetTest(unittest.TestCase):
    """Der Spielstand ist die Allianz-Summe (ADR-026): target_p10 gilt einmal, der höhere Wert der Routen (SIM-24)."""

    def test_highest_route_target_applies_once(self):
        with tempfile.TemporaryDirectory() as d:
            SummaryTest().make_dir(d, 11)  # Team-P10 = 10
            s = sim_report.summarize(d)
            ok, msgs = sim_report.acceptance(s, {"robot_a": 120, "robot_b": 80})
            self.assertFalse(ok)
            self.assertEqual(len([m for m in msgs if "target_p10" in m]), 1)  # eine Meldung, nicht je Roboter
            self.assertTrue(any("120" in m and "Allianz" in m for m in msgs))

    def test_lower_route_target_alone_is_not_enough_to_pass_the_higher_one(self):
        with tempfile.TemporaryDirectory() as d:
            SummaryTest().make_dir(d, 11)
            s = sim_report.summarize(d)
            self.assertTrue(sim_report.acceptance(s, {"robot_a": 10, "robot_b": 5})[0])
            self.assertFalse(sim_report.acceptance(s, {"robot_a": 10, "robot_b": 50})[0])  # 50 > 10 gilt

    def test_not_checkable_without_score_is_reported_once(self):
        with tempfile.TemporaryDirectory() as d:
            write_run(d, 0, "robot_a", [row(0.0, "robot_a")])
            write_run(d, 0, "robot_b", [row(0.0, "robot_b")])
            ok, msgs = sim_report.acceptance(sim_report.summarize(d), {"robot_a": 120, "robot_b": 80})
            self.assertTrue(ok)
            self.assertEqual(len([m for m in msgs if "nicht geprüft" in m]), 1)

    def test_differing_scores_in_the_two_logs_fail(self):
        with tempfile.TemporaryDirectory() as d:
            for i in range(3):
                write_run(d, i, "robot_a", [row(0.0, "robot_a", score=50)])
                write_run(d, i, "robot_b", [row(0.0, "robot_b", score=20)])
            ok, msgs = sim_report.acceptance(sim_report.summarize(d), {"robot_a": 10})
            self.assertFalse(ok)
            self.assertTrue(any("verschieden" in m for m in msgs))


class HtmlHintTest(unittest.TestCase):
    def test_hint_matches_current_state(self):
        with tempfile.TemporaryDirectory() as d:
            SummaryTest().make_dir(d, 3)
            html = sim_report.html_report(sim_report.summarize(d), [])
            self.assertNotIn("sobald der Scorer", html)  # der Scorer steht im Log (SIM-20), der alte Hinweis wäre falsch
            self.assertIn("Platzhalter-Zyklen", html)


class RouteTargetTest(unittest.TestCase):
    def test_reads_target_p10(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "a.route")
            with open(p, "w", encoding="utf-8") as f:
                f.write("# Kommentar\ntarget_p10 120\nstart START_ROBOT_A\n")
            self.assertEqual(sim_report.route_target(p), 120)
            self.assertIsNone(sim_report.route_target(os.path.join(d, "fehlt.route")))


class OutputTest(unittest.TestCase):
    def test_writes_json_and_html(self):
        with tempfile.TemporaryDirectory() as d:
            SummaryTest().make_dir(d, 3)
            code = sim_report.main([d, "--summary", os.path.join(d, "summary.json"), "--html", os.path.join(d, "r.html")])
            self.assertEqual(code, 0)
            with open(os.path.join(d, "summary.json"), encoding="utf-8") as f:
                self.assertEqual(json.load(f)["runs"], 3)
            with open(os.path.join(d, "r.html"), encoding="utf-8") as f:
                html = f.read()
            self.assertIn("<table", html)
            self.assertIn("robot_a", html)
            self.assertNotIn("<script", html)


if __name__ == "__main__":
    unittest.main()
