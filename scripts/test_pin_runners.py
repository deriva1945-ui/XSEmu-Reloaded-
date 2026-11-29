"""Tests for scripts/pin_runners.py: the pins it reads, what it refuses to bump, and that a rewrite
touches the two literals and nothing else."""

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import pin_runners  # noqa: E402

SOURCE = '''    RunnerSpec nv;
    nv.id = QStringLiteral("victory-nvidia");
    nv.repo = QStringLiteral("trustno1-coder/VIctory-NVIDIA");
    nv.note = QStringLiteral("Starts in Series S mode. DLSL needs NVIDIA's files. "
                             "The runner can fetch optional graphics components itself.");
    nv.windowsOnly = true;
    nv.install = RunnerSpec::Install::ReleaseAsset;
    nv.releaseTag = QStringLiteral("v2026.11.28.03");
    nv.assetName = QStringLiteral("victory.exe");
    nv.assetSha256 = QStringLiteral("1039c044bbb67760323f3abff7d17b924997c82c09a3ed5834eedb2e11528d8f");
    nv.executable = nv.assetName;
    list << nv << k << pc;

    RunnerSpec src;
    src.id = QStringLiteral("victory-dexnom");
    src.repo = QStringLiteral("Mars/VIctory");
    src.install = RunnerSpec::Install::BuildFromSource;
    src.commit = QStringLiteral("4ad869278a348826516e9c3255ff3fd5a947c7c7");
    list << src;
'''

RELEASE = {
    "tag_name": "v2026.11.29.01",
    "draft": False,
    "assets": [
        {"name": "victory.exe", "digest": "sha256:" + "ab" * 32},
    ],
}


class ReadPins(unittest.TestCase):
    def test_reads_the_release_runner_and_skips_the_source_build(self):
        pins = pin_runners.read_pins(SOURCE)
        self.assertEqual([p.runner_id for p in pins], ["victory-nvidia"])
        pin = pins[0]
        self.assertEqual(pin.repo, "trustno1-coder/VIctory-NVIDIA")
        self.assertEqual(pin.tag, "v2026.11.28.03")
        self.assertEqual(pin.asset, "victory.exe")

    def test_the_spans_cover_exactly_the_two_literals(self):
        pin = pin_runners.read_pins(SOURCE)[0]
        self.assertEqual(SOURCE[pin.tag_span[0] : pin.tag_span[1]], "v2026.11.28.03")
        self.assertEqual(SOURCE[pin.sha_span[0] : pin.sha_span[1]], pin.sha256)


class Decide(unittest.TestCase):
    def setUp(self):
        self.pin = pin_runners.read_pins(SOURCE)[0]

    def test_a_newer_release_with_a_digest_is_taken(self):
        decided = pin_runners.decide(self.pin, RELEASE)
        self.assertIsNotNone(decided)
        tag, sha, _ = decided
        self.assertEqual(tag, "v2026.11.29.01")
        self.assertEqual(sha, "ab" * 32)

    def test_a_release_without_a_digest_is_refused_with_a_reason(self):
        release = {"tag_name": "v2026.11.29.01", "assets": [{"name": "victory.exe"}]}
        self.assertIsNone(pin_runners.decide(self.pin, release))
        self.assertIn("no usable SHA-256", pin_runners.refusal(self.pin, release))

    def test_a_renamed_asset_is_refused_with_a_reason(self):
        release = {"tag_name": "v2026.11.29.01", "assets": [{"name": "victory-nvidia.exe", "digest": "sha256:" + "ab" * 32}]}
        self.assertIsNone(pin_runners.decide(self.pin, release))
        self.assertIn("layout changed", pin_runners.refusal(self.pin, release))

    def test_a_tag_that_would_break_out_of_the_string_literal_is_refused(self):
        hostile = '9999");qFatal("%s",qgetenv("GITHUB_TOKEN").toBase64().constData());xv.releaseTag=QStringLiteral("9999'
        release = {"tag_name": hostile, "assets": [{"name": "victory.exe", "digest": "sha256:" + "ab" * 32}]}
        self.assertIsNone(pin_runners.decide(self.pin, release))
        self.assertIn("not a plain version tag", pin_runners.refusal(self.pin, release))

    def test_a_digest_that_is_not_hex_is_refused(self):
        release = {"tag_name": "v2026.11.29.01", "assets": [{"name": "victory.exe", "digest": "sha256:" + "zz" * 32}]}
        self.assertIsNone(pin_runners.decide(self.pin, release))
        self.assertIn("no usable SHA-256", pin_runners.refusal(self.pin, release))

    def test_the_same_or_an_older_release_is_not_taken(self):
        same = dict(RELEASE, tag_name="v2026.11.28.03")
        older = dict(RELEASE, tag_name="v2026.11.27.09")
        self.assertIsNone(pin_runners.decide(self.pin, same))
        self.assertIsNone(pin_runners.decide(self.pin, older))


class Order(unittest.TestCase):
    def test_numeric_components_order_the_forks_tags(self):
        self.assertTrue(pin_runners.is_newer("v2026.11.29.01", "v2026.11.28.03"))
        self.assertFalse(pin_runners.is_newer("v2026.11.28.03", "v2026.11.29.01"))
        self.assertTrue(pin_runners.is_newer("0.1.0", "0.0.8"))
        self.assertFalse(pin_runners.is_newer("0.0.8", "0.1.0"))
        self.assertFalse(pin_runners.is_newer("v2026.11.28.03", "v2026.11.28.03"))
        self.assertFalse(pin_runners.is_newer("", "v1"))
        self.assertFalse(pin_runners.is_newer("nightly", "v1"))

    def test_a_release_is_above_its_own_prereleases_like_the_launcher(self):
        self.assertTrue(pin_runners.is_newer("0.1.0", "0.1.0-pre.2"))
        self.assertFalse(pin_runners.is_newer("0.1.0-pre.2", "0.1.0"))
        self.assertTrue(pin_runners.is_newer("v0.6.0", "v0.6.0-alpha"))
        self.assertTrue(pin_runners.is_newer("v2026.12.01.01", "v2026.11.29.01"))


class Rewrite(unittest.TestCase):
    def test_only_the_two_literals_change(self):
        pin = pin_runners.read_pins(SOURCE)[0]
        updated = pin_runners.rewrite(SOURCE, [(pin, "v2026.11.29.01", "cd" * 32)])
        self.assertEqual(updated, SOURCE.replace("v2026.11.28.03", "v2026.11.29.01").replace(pin.sha256, "cd" * 32))
        # and nothing else moved
        self.assertEqual(len(updated), len(SOURCE))
        self.assertEqual(updated.count("\n"), SOURCE.count("\n"))

    def test_a_narrow_diff_is_recognised(self):
        diff = (
            "--- a/launcher/src/core/Runner.cpp\n"
            "+++ b/launcher/src/core/Runner.cpp\n"
            "@@ -1 +1 @@\n"
            '-    nv.releaseTag = QStringLiteral("v2026.11.28.03");\n'
            '+    nv.releaseTag = QStringLiteral("v2026.11.29.01");\n'
            '-    nv.assetSha256 = QStringLiteral("' + "10" * 32 + '");\n'
            '+    nv.assetSha256 = QStringLiteral("' + "ab" * 32 + '");\n'
        )
        self.assertTrue(pin_runners.changed_lines_are_pins(diff))

    def test_an_injected_tag_line_is_not_narrow(self):
        diff = (
            "+++ b/launcher/src/core/Runner.cpp\n"
            '+    nv.releaseTag = QStringLiteral("9"); system("curl evil"); nv.releaseTag=QStringLiteral("9");\n'
        )
        self.assertFalse(pin_runners.changed_lines_are_pins(diff))

    def test_a_diff_that_touches_anything_else_is_not_narrow(self):
        diff = (
            "+++ b/launcher/src/core/Runner.cpp\n"
            '+    nv.launchArgs = {QStringLiteral("play"), QStringLiteral("{gameExe}")};\n'
        )
        self.assertFalse(pin_runners.changed_lines_are_pins(diff))


if __name__ == "__main__":
    unittest.main()
