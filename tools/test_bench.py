"""Tests für tools/bench.py (SIM-49, ADR-052). Logs werden von Hand gebaut, keine Werte aus sim/sim_params.json."""
import json
import os
import tempfile
import unittest

import bench

COLS = ("t_s,robot,x_in,y_in,h_deg,gx_in,gy_in,gh_deg,g_err_in,tx_in,ty_in,th_deg,lift_deg,arm_deg,claw_in,"
        "lift_set_deg,arm_set_deg,cycle,route_step,has_cup,has_pin,pin_yellow_up,score,cpu_ms,batt_v,temp_max_c,event")


def row(t, est, truth, step="", event=""):
    c = [""] * 27
    c[0], c[1] = f"{t:.3f}", "stacker"
    c[2], c[3], c[4] = (str(v) for v in est)
    c[9], c[10], c[11] = (str(v) for v in truth)
    c[18] = step
    c[26] = event
    return ",".join(c)


def write_log(rows):
    d = tempfile.mkdtemp()
    p = os.path.join(d, "run000_stacker.csv")
    with open(p, "w", encoding="utf-8") as f:
        f.write("# frostbyte-log v1 robot=stacker source=sim seed=1 build=x\n" + COLS + "\n" + "\n".join(rows) + "\n")
    return p


MOVE = bench.Scenario("straight_10", "move", (0.0, 0.0, 0.0), target_xy=(10.0, 0.0))
TURN = bench.Scenario("turn_90", "turn", (0.0, 0.0, 0.0), target_h=90.0)


class ScenarioTest(unittest.TestCase):
    def test_move_route(self):
        r = bench.scenario_route(MOVE, timeout_s=6)
        self.assertIn("start pose x=0 y=0 h=0", r)
        self.assertIn("goto pose x=10 y=0 h=0 timeout=6", r)
        self.assertTrue(r.rstrip().endswith("end hold"))

    def test_turn_route(self):
        r = bench.scenario_route(TURN, timeout_s=3)
        self.assertIn("turn 90 timeout=3", r)

    def test_field_puts_robot_at_start_and_other_parked(self):
        f = bench.bench_field("runner", MOVE)
        poses = {p["id"]: p for p in f["posen"]}
        self.assertEqual((poses["START_RUNNER"]["x_in"], poses["START_RUNNER"]["y_in"]), (0.0, 0.0))
        park = poses["START_STACKER"]
        self.assertGreater(abs(park["x_in"]) + abs(park["y_in"]), 60)
        self.assertEqual(f["goals"], [])
        json.dumps(f)  # muss serialisierbar sein

    def test_builtin_scenarios_stay_inside_field(self):
        half = 72 - 12  # halbe Feldkante minus halber Roboter, mit Rand
        names = set()
        for sc in bench.SCENARIOS:
            self.assertNotIn(sc.name, names)
            names.add(sc.name)
            for x, y in [sc.start[:2]] + ([sc.target_xy] if sc.target_xy else []):
                self.assertLessEqual(abs(x), half, sc.name)
                self.assertLessEqual(abs(y), half, sc.name)


class MoveMetricsTest(unittest.TestCase):
    def test_errors_are_separated(self):
        # Schätzung glaubt 10,0 (Regelung perfekt), wahr ist 10,3 / 0,4 → gesamt 0,5 in, Schätzung 0,5 in.
        p = write_log([
            row(0.00, (0, 0, 0), (0, 0, 0), "2:goto_pose"),
            row(0.02, (5, 0, 0), (5, 0.2, 0), "2:goto_pose"),
            row(0.04, (10, 0, 0), (10.3, 0.4, 1.5), "2:goto_pose"),
            row(0.06, (10, 0, 0), (10.3, 0.4, 1.5), ""),
            row(0.08, (12, 0, 0), (12, 0, 0), ""),  # nach dem Ende: zählt nicht
        ])
        m = bench.measure(bench.read_log(p), MOVE)
        self.assertFalse(m["timeout"])
        self.assertAlmostEqual(m["duration_s"], 0.06)
        self.assertAlmostEqual(m["err_total_in"], 0.5)
        self.assertAlmostEqual(m["err_ctrl_in"], 0.0)
        self.assertAlmostEqual(m["err_est_in"], 0.5)
        self.assertAlmostEqual(m["overshoot_in"], 0.3)
        self.assertAlmostEqual(m["cross_max_in"], 0.4)
        self.assertAlmostEqual(m["heading_err_deg"], 1.5)

    def test_overshoot_is_max_during_motion(self):
        p = write_log([
            row(0.00, (0, 0, 0), (0, 0, 0), "2:goto_pose"),
            row(0.02, (11, 0, 0), (11.2, 0, 0), "2:goto_pose"),
            row(0.04, (10, 0, 0), (10, 0, 0), "2:goto_pose"),
            row(0.06, (10, 0, 0), (10, 0, 0), ""),
        ])
        m = bench.measure(bench.read_log(p), MOVE)
        self.assertAlmostEqual(m["overshoot_in"], 1.2)
        self.assertAlmostEqual(m["err_total_in"], 0.0)

    def test_timeout_event(self):
        p = write_log([
            row(0.00, (0, 0, 0), (0, 0, 0), "2:goto_pose"),
            row(0.02, (8, 0, 0), (8, 0, 0), "2:goto_pose", "TIMEOUT:goto_pose"),
            row(0.04, (8, 0, 0), (8, 0, 0), ""),
        ])
        self.assertTrue(bench.measure(bench.read_log(p), MOVE)["timeout"])

    def test_never_leaves_step_is_timeout(self):
        p = write_log([row(0.00, (0, 0, 0), (0, 0, 0), "2:goto_pose"), row(0.02, (9, 0, 0), (9, 0, 0), "2:goto_pose")])
        m = bench.measure(bench.read_log(p), MOVE)
        self.assertTrue(m["timeout"])
        self.assertAlmostEqual(m["err_total_in"], 1.0)

    def test_missing_step_is_error(self):
        p = write_log([row(0.00, (0, 0, 0), (0, 0, 0), "")])
        with self.assertRaises(bench.BenchError):
            bench.measure(bench.read_log(p), MOVE)


class TurnMetricsTest(unittest.TestCase):
    def test_turn_errors_and_overshoot(self):
        p = write_log([
            row(0.00, (0, 0, 0), (0, 0, 0), "2:turn"),
            row(0.02, (0, 0, 60), (0, 0, 61), "2:turn"),
            row(0.04, (0, 0, 93), (0.1, 0, 94), "2:turn"),
            row(0.06, (0, 0, 90.5), (0.3, 0.4, 91.5), "2:turn"),
            row(0.08, (0, 0, 90.5), (0.3, 0.4, 91.5), ""),
        ])
        m = bench.measure(bench.read_log(p), TURN)
        self.assertFalse(m["timeout"])
        self.assertAlmostEqual(m["err_total_deg"], 1.5)
        self.assertAlmostEqual(m["err_ctrl_deg"], 0.5)
        self.assertAlmostEqual(m["err_est_deg"], 1.0)
        self.assertAlmostEqual(m["overshoot_deg"], 4.0)
        self.assertAlmostEqual(m["pos_drift_in"], 0.5)

    def test_turn_across_180(self):
        sc = bench.Scenario("turn_m170", "turn", (0.0, 0.0, 170.0), target_h=-170.0)
        p = write_log([
            row(0.00, (0, 0, 170), (0, 0, 170), "2:turn"),
            row(0.02, (0, 0, -175), (0, 0, -175), "2:turn"),
            row(0.04, (0, 0, -171), (0, 0, -171), "2:turn"),
            row(0.06, (0, 0, -171), (0, 0, -171), ""),
        ])
        m = bench.measure(bench.read_log(p), sc)
        self.assertAlmostEqual(m["err_total_deg"], 1.0)
        self.assertAlmostEqual(m["overshoot_deg"], 0.0)


class SummaryTest(unittest.TestCase):
    def test_p95_nearest_rank(self):
        self.assertEqual(bench.p95([1, 2, 3, 4]), 4)
        self.assertEqual(bench.p95(list(range(1, 101))), 95)

    def test_summary_pass_rate(self):
        res = [
            {"robot": "stacker", "scenario": "s", "kind": "move", "timeout": False, "err_total_in": 0.5,
             "err_ctrl_in": 0.1, "err_est_in": 0.4, "duration_s": 1.0},
            {"robot": "stacker", "scenario": "s", "kind": "move", "timeout": False, "err_total_in": 1.0,
             "err_ctrl_in": 0.1, "err_est_in": 0.9, "duration_s": 1.2},
            {"robot": "stacker", "scenario": "s", "kind": "move", "timeout": True, "err_total_in": 0.1,
             "err_ctrl_in": 0.1, "err_est_in": 0.0, "duration_s": 3.0},
        ]
        s = bench.summarize(res, limit_in=0.8, limit_deg=2.0)
        row_ = s[("stacker", "s")]
        self.assertEqual(row_["n"], 3)
        self.assertAlmostEqual(row_["pass_rate"], 1 / 3)
        self.assertEqual(row_["timeouts"], 1)
        self.assertAlmostEqual(row_["err_total"]["max"], 1.0)
        self.assertAlmostEqual(row_["err_total"]["mean"], 1.6 / 3)


if __name__ == "__main__":
    unittest.main()
