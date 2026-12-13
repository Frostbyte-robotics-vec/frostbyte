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
    c[0], c[1] = f"{t:.3f}", "robot_a"
    c[2], c[3], c[4] = (str(v) for v in est)
    c[9], c[10], c[11] = (str(v) for v in truth)
    c[18] = step
    c[26] = event
    return ",".join(c)


def write_log(rows):
    d = tempfile.mkdtemp()
    p = os.path.join(d, "run000_robot_a.csv")
    with open(p, "w", encoding="utf-8") as f:
        f.write("# frostbyte-log v1 robot=robot_a source=sim seed=1 build=x\n" + COLS + "\n" + "\n".join(rows) + "\n")
    return p


class LogV2Test(unittest.TestCase):
    def test_v2_log_wird_gelesen(self):
        d = tempfile.mkdtemp()
        p = os.path.join(d, "run000_robot_a.csv")
        with open(p, "w", encoding="utf-8") as f:
            f.write("# frostbyte-log v2 robot=robot_a source=sim seed=1 build=x\n" + COLS +
                    ",d_front_in,d_back_in,d_left_in,d_right_in\n")
            f.write(row(0.0, (1.0, 2.0, 3.0), (1.0, 2.0, 3.0), "0:x", "") + ",,,,31.0\n")
        rows = bench.read_log(p)
        self.assertEqual(rows[0]["est"], (1.0, 2.0, 3.0))
        with open(p, "w", encoding="utf-8") as f:
            f.write("# frostbyte-log v4 robot=robot_a source=sim seed=1 build=x\n" + COLS + "\n")
        with self.assertRaises(bench.BenchError):
            bench.read_log(p)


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
        f = bench.bench_field("robot_b", MOVE)
        poses = {p["id"]: p for p in f["posen"]}
        self.assertEqual((poses["START_ROBOT_B"]["x_in"], poses["START_ROBOT_B"]["y_in"]), (0.0, 0.0))
        park = poses["START_ROBOT_A"]
        self.assertGreater(abs(park["x_in"]) + abs(park["y_in"]), 60)
        self.assertEqual(f["goals"], [])
        json.dumps(f)  # muss serialisierbar sein

    def test_builtin_scenarios_stay_inside_field(self):
        half = 72 - 12  # halbe Feldkante minus halber Roboter, mit Rand
        names = set()
        for sc in bench.SCENARIOS:
            self.assertNotIn(sc.name, names)
            names.add(sc.name)
            for x, y in [sc.start[:2]] + ([sc.target_xy] if sc.target_xy else []) + list(sc.steps):
                self.assertLessEqual(abs(x), half, sc.name)
                self.assertLessEqual(abs(y), half, sc.name)

    def test_skewed_start_scenario(self):
        # D-17: Start 60° schräg zum Ziel, 36–48 in. Prüft, ob der Profilmodus beim Eindrehen davonläuft.
        sc = {s.name: s for s in bench.SCENARIOS}["skew60_40"]
        self.assertEqual(sc.kind, "move")
        length = bench.math.dist(sc.start[:2], sc.target_xy)
        self.assertGreaterEqual(length, 36.0)
        self.assertLessEqual(length, 48.0)
        bearing = bench.math.degrees(bench.math.atan2(sc.target_xy[1] - sc.start[1], sc.target_xy[0] - sc.start[0]))
        self.assertAlmostEqual(abs(bench.wrap_deg(bearing - sc.start[2])), 60.0)
        r = bench.scenario_route(sc)
        self.assertIn("start pose x=-20 y=0 h=60", r)
        self.assertIn("goto pose x=20 y=0 h=0", r)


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
            {"robot": "robot_a", "scenario": "s", "kind": "move", "timeout": False, "err_total_in": 0.5,
             "err_ctrl_in": 0.1, "err_est_in": 0.4, "err_rest_in": 0.5, "duration_s": 1.0},
            {"robot": "robot_a", "scenario": "s", "kind": "move", "timeout": False, "err_total_in": 1.0,
             "err_ctrl_in": 0.1, "err_est_in": 0.9, "err_rest_in": 1.0, "duration_s": 1.2},
            {"robot": "robot_a", "scenario": "s", "kind": "move", "timeout": True, "err_total_in": 0.1,
             "err_ctrl_in": 0.1, "err_est_in": 0.0, "err_rest_in": 0.1, "duration_s": 3.0},
        ]
        s = bench.summarize(res, limit_in=0.8, limit_deg=2.0)
        row_ = s[("robot_a", "s")]
        self.assertEqual(row_["n"], 3)
        self.assertAlmostEqual(row_["pass_rate"], 1 / 3)
        self.assertEqual(row_["timeouts"], 1)
        self.assertAlmostEqual(row_["err_total"]["max"], 1.0)
        self.assertAlmostEqual(row_["err_rest"]["max"], 1.0)
        self.assertAlmostEqual(row_["err_total"]["mean"], 1.6 / 3)


class RestTest(unittest.TestCase):
    def test_rest_error_measured_after_settle_time(self):
        # "done" bei 10,0; danach rollt der Roboter auf 10,6 aus (0,5 s später gemessen).
        rows = [row(0.00, (0, 0, 0), (0, 0, 0), "2:goto_pose"), row(0.02, (10, 0, 0), (10, 0, 0), "2:goto_pose"),
                row(0.04, (10, 0, 0), (10, 0, 0), "")]
        rows += [row(0.04 + 0.02 * i, (10.5, 0, 0), (10.6, 0, 0), "") for i in range(1, 40)]
        m = bench.measure(bench.read_log(write_log(rows)), MOVE)
        self.assertAlmostEqual(m["err_total_in"], 0.0)
        self.assertAlmostEqual(m["err_rest_in"], 0.6)

    def test_rest_falls_back_to_last_row(self):
        rows = [row(0.00, (0, 0, 0), (0, 0, 0), "2:turn"), row(0.02, (0, 0, 90), (0, 0, 90), ""),
                row(0.04, (0, 0, 91), (0, 0, 92), "")]
        m = bench.measure(bench.read_log(write_log(rows)), TURN)
        self.assertAlmostEqual(m["err_rest_deg"], 2.0)


class ChainTest(unittest.TestCase):
    SC = bench.Scenario("chain", "chain", (0.0, 0.0, 0.0), steps=((10.0, 0.0), (10.0, 10.0)), repeat=2)

    def test_chain_route(self):
        r = bench.scenario_route(self.SC, timeout_s=4)
        self.assertIn("repeat 2 {", r)
        self.assertIn("goto pose x=10 y=10 h=0 timeout=4", r)

    def test_chain_metrics_per_corner(self):
        # vier Ecken: (10,0) (10,10) (10,0) (10,10); Schätzung driftet von Ecke zu Ecke.
        rows = []
        t = 0.0
        corners = [((10, 0), (10.1, 0)), ((10, 10), (10.3, 10)), ((10, 0), (10.6, 0)), ((10, 10), (11.0, 10))]
        for i, (est, true) in enumerate(corners):
            step = f"{3 + i % 2}:goto_pose"
            rows.append(row(t, (est[0], est[1], 0), (true[0], true[1], 0), step))
            t += 0.02
            rows.append(row(t, (est[0], est[1], 0), (true[0], true[1], 0), "5:wait" if i == 3 else ""))
            t += 0.02
        m = bench.measure(bench.read_log(write_log(rows)), self.SC)
        self.assertEqual(m["moves"], 4)
        self.assertFalse(m["timeout"])
        self.assertAlmostEqual(m["err_est_in"], 1.0)  # letzte Ecke
        self.assertAlmostEqual(m["err_est_max_in"], 1.0)
        self.assertAlmostEqual(m["err_total_in"], 1.0)
        self.assertAlmostEqual(m["err_ctrl_in"], 0.0)

    def test_chain_missing_moves_is_timeout(self):
        rows = [row(0.0, (10, 0, 0), (10, 0, 0), "3:goto_pose"), row(0.02, (10, 0, 0), (10, 0, 0), "")]
        self.assertTrue(bench.measure(bench.read_log(write_log(rows)), self.SC)["timeout"])


class SweepTest(unittest.TestCase):
    def test_parse_sweep(self):
        axes = bench.parse_sweep("robot_a.angular.kp=0.1,0.2; robot_a.motion.turn_tol_deg=0.5")
        self.assertEqual(axes, [(("robot_a", "angular", "kp"), [0.1, 0.2]),
                                (("robot_a", "motion", "turn_tol_deg"), [0.5])])

    def test_parse_sweep_errors(self):
        for bad in ["", "robot_a.angular=1", "x.angular.kp=1", "robot_a.angluar.kp=1", "robot_a.angular.kp=",
                    "robot_a.angular.kp=a", "robot_a.angular.kp=1;robot_a.angular.kp=2"]:
            with self.assertRaises(bench.BenchError, msg=bad):
                bench.parse_sweep(bad)

    def test_candidates_are_product_merged_into_base(self):
        base = {"robot_a": {"lateral": {"kp": 1.0}, "angular": {"kd": 0.01}}}
        axes = bench.parse_sweep("robot_a.angular.kp=0.1,0.2;robot_b.lateral.ki=0,0.05")
        cands = bench.candidates(axes, base)
        self.assertEqual(len(cands), 4)
        label, g = cands[1]
        self.assertEqual(label, "robot_a.angular.kp=0.1 robot_b.lateral.ki=0.05")
        self.assertEqual(g["robot_a"]["angular"], {"kd": 0.01, "kp": 0.1})
        self.assertEqual(g["robot_a"]["lateral"], {"kp": 1.0})
        self.assertEqual(g["robot_b"]["lateral"], {"ki": 0.05})
        self.assertEqual(base["robot_a"]["angular"], {"kd": 0.01})  # Basis unverändert

    def test_score_and_ranking(self):
        def summ(pass_rate, p95_rest, dur):
            return {("robot_a", "turn_90"): {"unit": "deg", "pass_rate": pass_rate, "err_rest": {"p95": p95_rest},
                                             "duration": {"mean": dur}}}
        a = bench.score(summ(1.0, 1.0, 2.0), limit_in=0.8, limit_deg=2.0)
        b = bench.score(summ(1.0, 0.5, 3.0), limit_in=0.8, limit_deg=2.0)
        c = bench.score(summ(0.9, 0.1, 1.0), limit_in=0.8, limit_deg=2.0)
        self.assertAlmostEqual(a["worst_p95_rel"], 0.5)
        ranked = sorted([("a", a), ("b", b), ("c", c)], key=lambda x: bench.rank_key(x[1]))
        self.assertEqual([n for n, _ in ranked], ["b", "a", "c"])  # bestanden zuerst, dann P95, dann Dauer

    def test_sim_command_passes_gains(self):
        cmd = bench.sim_command("sim", "p.json", "realistic", {"robot_a": "s.route", "robot_b": "e.route"}, 3, 7,
                                "out", "f.json", gains="g.json")
        self.assertEqual(cmd[cmd.index("--gains") + 1], "g.json")
        self.assertNotIn("--gains", bench.sim_command("sim", "p.json", "realistic",
                                                       {"robot_a": "s", "robot_b": "e"}, 3, 7, "out", "f.json"))


class FaultsTest(unittest.TestCase):
    def _params(self, robots):
        d = tempfile.mkdtemp()
        src = os.path.join(d, "p.json")
        data = {"roboter": {r: {"antrieb": {}, **({"fehlerquellen": {"aktiv": False, "totzeit_ms": 10}} if has else {})}
                            for r, has in robots.items()}}
        with open(src, "w", encoding="utf-8") as f:
            json.dump(data, f)
        return d, src

    def test_switches_on_copy_and_keeps_original(self):
        d, src = self._params({"robot_a": True, "robot_b": True})
        dst = os.path.join(d, "out.json")
        bench.params_with_faults(src, dst)
        out = json.load(open(dst, encoding="utf-8"))
        self.assertTrue(out["roboter"]["robot_a"]["fehlerquellen"]["aktiv"])
        self.assertTrue(out["roboter"]["robot_b"]["fehlerquellen"]["aktiv"])
        self.assertEqual(out["roboter"]["robot_b"]["fehlerquellen"]["totzeit_ms"], 10)
        self.assertFalse(json.load(open(src, encoding="utf-8"))["roboter"]["robot_a"]["fehlerquellen"]["aktiv"])

    def test_missing_block_is_error(self):
        d, src = self._params({"robot_a": True, "robot_b": False})
        with self.assertRaises(bench.BenchError):
            bench.params_with_faults(src, os.path.join(d, "out.json"))

    def test_repo_params_have_inactive_blocks(self):
        data = json.load(open(os.path.join(bench.ROOT, "sim", "sim_params.json"), encoding="utf-8"))
        for r in ("robot_a", "robot_b"):
            self.assertFalse(data["roboter"][r]["fehlerquellen"]["aktiv"], r)


class LocalizationSwitchTest(unittest.TestCase):
    """D-25: --lokalisierung schaltet roboter.<name>.sensoren.lokalisierung in einer Kopie ein."""

    def _params(self, robots):
        d = tempfile.mkdtemp()
        src = os.path.join(d, "p.json")
        data = {"roboter": {r: {"sensoren": {"tracking": {}, **({"lokalisierung": {"aktiv": False, "parallel_y_in": 1.0}}
                                                              if has else {})}}
                            for r, has in robots.items()}}
        with open(src, "w", encoding="utf-8") as f:
            json.dump(data, f)
        return d, src

    def test_switches_on_copy_and_keeps_original(self):
        d, src = self._params({"robot_a": True, "robot_b": True})
        dst = os.path.join(d, "out.json")
        bench.params_with_localization(src, dst)
        out = json.load(open(dst, encoding="utf-8"))
        for r in ("robot_a", "robot_b"):
            self.assertTrue(out["roboter"][r]["sensoren"]["lokalisierung"]["aktiv"])
            self.assertEqual(out["roboter"][r]["sensoren"]["lokalisierung"]["parallel_y_in"], 1.0)
        self.assertFalse(json.load(open(src, encoding="utf-8"))["roboter"]["robot_a"]["sensoren"]["lokalisierung"]["aktiv"])

    def test_missing_block_is_error(self):
        d, src = self._params({"robot_a": True, "robot_b": False})
        with self.assertRaises(bench.BenchError):
            bench.params_with_localization(src, os.path.join(d, "out.json"))

    def test_repo_params_have_inactive_blocks(self):
        data = json.load(open(os.path.join(bench.ROOT, "sim", "sim_params.json"), encoding="utf-8"))
        for r in ("robot_a", "robot_b"):
            self.assertFalse(data["roboter"][r]["sensoren"]["lokalisierung"]["aktiv"], r)


class PerturbTest(unittest.TestCase):
    DATA = {"roboter": {
        "robot_a": {"antrieb": {"kS_V": 1.0, "kV_V_per_in_s": 0.2, "kA_V_per_in_s2": 0.04, "spurbreite_in": 12.0,
                                "mu": 1.0, "motor_max_V": 12.0, "quelle": "x"},
                    "akku": {"spannung_V": 12.6}, "fehlerquellen": {"aktiv": True, "totzeit_ms": 10}},
        "robot_b": {"antrieb": {"kS_V": 2.0, "kV_V_per_in_s": 0.3, "kA_V_per_in_s2": 0.05, "spurbreite_in": 10.0,
                               "mu": 0.8, "motor_max_V": 12.0}, "akku": {"spannung_V": 12.6}}}}

    def test_parse_ranges(self):
        r = bench.parse_perturb_ranges("kS_V=0.3; spurbreite_in=0.05; akku=11.5:12.8")
        self.assertEqual(r, {"kS_V": ("rel", 0.3), "spurbreite_in": ("rel", 0.05), "akku": ("abs", 11.5, 12.8)})
        self.assertIn("kV_V_per_in_s", bench.parse_perturb_ranges(bench.PERTURB_DEFAULT))

    def test_parse_ranges_errors(self):
        for bad in ["", "motor_max_V=0.1", "kS_V=", "kS_V=x", "kS_V=0.95", "kS_V=-0.1", "akku=12.8:11.5",
                    "akku=0.1", "kS_V=0.1;kS_V=0.2"]:
            with self.assertRaises(bench.BenchError, msg=bad):
                bench.parse_perturb_ranges(bad)

    def test_perturb_within_ranges_deterministic_original_unchanged(self):
        import random
        ranges = bench.parse_perturb_ranges("kS_V=0.3;spurbreite_in=0.05;akku=11.5:12.8")
        before = json.dumps(self.DATA, sort_keys=True)
        a, desc = bench.perturb_params(self.DATA, random.Random(7), ranges)
        b, _ = bench.perturb_params(self.DATA, random.Random(7), ranges)
        self.assertEqual(a, b)
        self.assertEqual(json.dumps(self.DATA, sort_keys=True), before)
        for robot, ks, sp in (("robot_a", 1.0, 12.0), ("robot_b", 2.0, 10.0)):
            ant = a["roboter"][robot]["antrieb"]
            self.assertTrue(0.7 * ks <= ant["kS_V"] <= 1.3 * ks)
            self.assertTrue(0.95 * sp <= ant["spurbreite_in"] <= 1.05 * sp)
            self.assertEqual(ant["kV_V_per_in_s"], self.DATA["roboter"][robot]["antrieb"]["kV_V_per_in_s"])
            self.assertEqual(ant["motor_max_V"], 12.0)
            self.assertTrue(11.5 <= a["roboter"][robot]["akku"]["spannung_V"] <= 12.8)
        self.assertEqual(a["roboter"]["robot_a"]["fehlerquellen"], self.DATA["roboter"]["robot_a"]["fehlerquellen"])
        self.assertNotEqual(a["roboter"]["robot_a"]["antrieb"]["kS_V"] / 1.0,
                            a["roboter"]["robot_b"]["antrieb"]["kS_V"] / 2.0)  # je Roboter eigener Zug
        self.assertIn("robot_a", desc)
        self.assertIn("kS_V", desc)

    def test_make_variants_first_is_nominal(self):
        d = tempfile.mkdtemp()
        src = os.path.join(d, "p.json")
        with open(src, "w", encoding="utf-8") as f:
            json.dump(self.DATA, f)
        v = bench.make_variants(src, 3, 5, bench.parse_perturb_ranges("kS_V=0.3"), os.path.join(d, "out"))
        self.assertEqual(len(v), 4)
        self.assertEqual(v[0][0], "nominal")
        self.assertEqual(v[0][1], src)
        self.assertEqual([x[0] for x in v[1:]], ["var_01", "var_02", "var_03"])
        again = bench.make_variants(src, 3, 5, bench.parse_perturb_ranges("kS_V=0.3"), os.path.join(d, "out2"))
        self.assertEqual(json.load(open(v[2][1])), json.load(open(again[2][1])))
        self.assertEqual(bench.make_variants(src, 0, 5, {}, d), [("nominal", src, "Nennwerte")])

    def _res(self, variant, scen, err, timeout=False):
        return {"robot": "robot_a", "scenario": scen, "kind": "move", "variant": variant, "timeout": timeout,
                "err_total_in": err, "err_ctrl_in": err, "err_est_in": 0.0, "err_rest_in": err, "duration_s": 1.0}

    def test_worst_variant_and_score(self):
        res = [self._res("nominal", "a", 0.1), self._res("nominal", "a", 0.1), self._res("nominal", "b", 0.1),
               self._res("var_01", "a", 0.1), self._res("var_01", "a", 2.0), self._res("var_01", "b", 0.1),
               self._res("var_02", "a", 2.0), self._res("var_02", "a", 2.0), self._res("var_02", "b", 0.1)]
        worst = bench.worst_variants(res, limit_in=0.8, limit_deg=2.0)
        self.assertEqual(worst[("robot_a", "a")], ("var_02", 0.0))
        self.assertEqual(worst[("robot_a", "b")][1], 1.0)
        summary = bench.summarize(res, limit_in=0.8, limit_deg=2.0)
        sc = bench.score(summary, 0.8, 2.0, res)
        self.assertAlmostEqual(sc["min_variant_pass"], 0.5)  # var_02: a 0 %, b 100 %
        self.assertAlmostEqual(sc["pass_rate"], (3 / 6 + 1.0) / 2)
        robust = dict(sc, pass_rate=0.6, min_variant_pass=0.6)
        fragile = dict(sc, pass_rate=0.9, min_variant_pass=0.2)
        self.assertLess(bench.rank_key(robust), bench.rank_key(fragile))


class BrakeSweepTest(unittest.TestCase):
    def test_drive_brake_mode_values_are_text(self):
        axes = bench.parse_sweep("robot_a.drive.brake_mode=off,hold;robot_a.angular.kp=0.2")
        self.assertEqual(axes[0], (("robot_a", "drive", "brake_mode"), ["off", "hold"]))
        label, g = bench.candidates(axes, {})[1]
        self.assertEqual(g["robot_a"]["drive"], {"brake_mode": "hold"})
        self.assertEqual(label, "robot_a.drive.brake_mode=hold robot_a.angular.kp=0.2")

    def test_drive_brake_mode_errors(self):
        for bad in ["robot_a.drive.brake_mode=stop", "robot_a.drive.mode=hold", "robot_a.drive.brake_mode=1"]:
            with self.assertRaises(bench.BenchError, msg=bad):
                bench.parse_sweep(bad)


class MotionModeSweepTest(unittest.TestCase):
    def test_motion_mode_values_are_text(self):
        axes = bench.parse_sweep("robot_a.motion.mode=pid,profile;robot_a.motion.turn_tol_deg=1")
        self.assertEqual(axes[0], (("robot_a", "motion", "mode"), ["pid", "profile"]))
        label, g = bench.candidates(axes, {})[1]
        self.assertEqual(g["robot_a"]["motion"], {"mode": "profile", "turn_tol_deg": 1.0})
        self.assertEqual(label, "robot_a.motion.mode=profile robot_a.motion.turn_tol_deg=1")

    def test_motion_mode_errors(self):
        for bad in ["robot_a.motion.mode=trapez", "robot_a.motion.mode=1", "robot_a.motion.mode="]:
            with self.assertRaises(bench.BenchError, msg=bad):
                bench.parse_sweep(bad)


if __name__ == "__main__":
    unittest.main()
