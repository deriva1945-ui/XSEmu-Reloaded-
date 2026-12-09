"""Tests for scripts/check_tuning_rules.py: the real rules pass, and broken ones are named."""

import contextlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import check_tuning_rules  # noqa: E402


def run(doc) -> tuple[int, str]:
    with tempfile.TemporaryDirectory() as d:
        path = Path(d) / "rules.json"
        path.write_text(json.dumps(doc), encoding="utf-8")
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = check_tuning_rules.main([str(path)])
        return code, out.getvalue()


def real():
    return json.loads(check_tuning_rules.RULES.read_text(encoding="utf-8"))


def rule(doc, rid):
    return next(r for r in doc["rules"] if r["id"] == rid)


class CheckTuningRules(unittest.TestCase):
    def test_real_rules_pass(self):
        code, out = run(real())
        self.assertEqual(code, 0, out)

    def test_duplicate_id(self):
        doc = real()
        doc["rules"].append(dict(doc["rules"][0]))
        code, out = run(doc)
        self.assertEqual(code, 1)
        self.assertIn("used twice", out)

    def test_unknown_fact_option_and_pattern(self):
        doc = real()
        doc["rules"][0]["when"] = {"all": [{"fact": "nope", "eq": 1}, {"fact": "option.nothing", "eq": True},
                                           {"fact": "gpuVendor", "matches": "("}]}
        code, out = run(doc)
        self.assertEqual(code, 1)
        self.assertIn("unknown fact 'nope'", out)
        self.assertIn("no runner has the option 'nothing'", out)
        self.assertIn("does not compile", out)

    def test_change_must_name_what_a_runner_has(self):
        doc = real()
        rule(doc, "vram-kept-mips")["change"]["key"] = "noSuchSetting"
        rule(doc, "nvidia-profile")["change"]["key"] = "noSuchStep"
        rule(doc, "vram-console")["change"]["value"] = "scarlett"
        rule(doc, "frame-rate-fit")["change"]["value"] = "$guess"
        code, out = run(doc)
        self.assertEqual(code, 1)
        self.assertIn("no runner has the setting 'noSuchSetting'", out)
        self.assertIn("no runner has the setup step 'noSuchStep'", out)
        self.assertIn("the console is one of", out)
        self.assertIn("unknown computed value '$guess'", out)

    def test_advice_is_never_applied(self):
        doc = real()
        rule(doc, "advice-hags")["presets"] = ["stable"]
        code, out = run(doc)
        self.assertEqual(code, 1)
        self.assertIn("advice changes nothing", out)

    def test_high_risk_never_in_a_preset(self):
        doc = real()
        rule(doc, "hdr-display")["risk"] = "high"
        code, out = run(doc)
        self.assertEqual(code, 1)
        self.assertIn("high-risk", out)

    def test_unreadable(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "x.json"
            p.write_text("{", encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(check_tuning_rules.main([str(p)]), 2)


if __name__ == "__main__":
    unittest.main()
