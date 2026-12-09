"""Tests for scripts/check_diagnosis_rules.py: the real rules pass, and broken ones are named."""

import contextlib
import io
import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import check_diagnosis_rules  # noqa: E402


def run(doc) -> tuple[int, str]:
    with tempfile.TemporaryDirectory() as d:
        path = Path(d) / "rules.json"
        path.write_text(json.dumps(doc), encoding="utf-8")
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            code = check_diagnosis_rules.main([str(path)])
        return code, out.getvalue()


def real():
    return json.loads(check_diagnosis_rules.RULES.read_text(encoding="utf-8"))


class CheckDiagnosisRules(unittest.TestCase):
    def test_real_rules_pass(self):
        code, out = run(real())
        self.assertEqual(code, 0, out)

    def test_duplicate_id(self):
        doc = real()
        doc["rules"].append(dict(doc["rules"][0]))
        code, out = run(doc)
        self.assertEqual(code, 1)
        self.assertIn("used twice", out)

    def test_unknown_fact_and_bad_pattern(self):
        doc = real()
        doc["rules"][0]["when"] = {"all": [{"fact": "nope", "eq": 1}, {"fact": "crashModule", "matches": "("}]}
        code, out = run(doc)
        self.assertEqual(code, 1)
        self.assertIn("unknown fact 'nope'", out)
        self.assertIn("does not compile", out)

    def test_every_category_has_a_rule(self):
        doc = real()
        doc["rules"] = [r for r in doc["rules"] if r["category"] != "outOfRam"]
        code, out = run(doc)
        self.assertEqual(code, 1)
        self.assertIn("outOfRam", out)

    def test_unreadable(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "x.json"
            p.write_text("{", encoding="utf-8")
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(check_diagnosis_rules.main([str(p)]), 2)


if __name__ == "__main__":
    unittest.main()
