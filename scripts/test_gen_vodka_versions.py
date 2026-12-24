import json
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_vodka_versions as g  # noqa: E402

CATALOG = {"runners": [{
    "id": "vodka", "releaseTag": "v9.9.9", "assetName": "vodka-win64.zip", "assetSha256": "a" * 64,
    "fetchLists": ["scripts/get-runtimes.ps1"], "fileSha256": {"scripts/get-runtimes.ps1": "b" * 64},
    "fetches": [{"sha256": "d" * 64}, {"sha256": "c" * 64}, {"sha256": "c" * 64}, {"url": "x"}],
}]}


class VodkaVersions(unittest.TestCase):
    def test_builds_from_the_catalog_only(self):
        d = g.build(CATALOG)
        v = d["versions"]["v9.9.9"]
        self.assertEqual(v["asset"], {"name": "vodka-win64.zip", "sha256": "a" * 64})
        self.assertEqual(v["fetchLists"], {"scripts/get-runtimes.ps1": "b" * 64})
        self.assertEqual(v["fetchSha256"], ["c" * 64, "d" * 64])  # unique, sorted, only what has a hash
        self.assertEqual(list(d["versions"]), ["v9.9.9"])

    def test_cache_epochs_are_ascending(self):
        parts = [tuple(int(x) for x in e.split(".")) for e in g.CACHE_EPOCHS]
        self.assertEqual(parts, sorted(parts))

    def test_the_file_in_the_repository_is_up_to_date(self):
        with open(g.CATALOG, encoding="utf-8") as f, open(g.TEMPLATE, encoding="utf-8") as t:
            want = json.dumps(g.build(json.load(f), t.read()), indent=2, ensure_ascii=False) + "\n"
        with open(g.OUT, encoding="utf-8") as f:
            self.assertEqual(f.read(), want)

    def test_template_keys(self):
        text = ("[picture]\n\n; Frame-rate cap. Frames a second.\n; Values: default, 20, 30. Takes effect at once.\n"
                "frame_rate = default\nno_comment = default\n\n; Neural Rendering. Off.\n; Values: default, on. Takes effect at once.\n"
                "neural_rendering_x = default\n\n[untested]\n\n; Range. Something.\n"
                "; Values: default, 1 to 9. Takes effect at once.\nr = default\n"
                "; Q. Quality.\n; Values: default, low, high. Takes effect at once.\nq = default\n")
        keys = g.parse_template(text)
        self.assertEqual(keys[0], {"key": "frame_rate", "section": "picture", "values": ["default", "20", "30"], "label": "Frame-rate cap"})
        self.assertEqual([k["key"] for k in keys], ["frame_rate", "r", "q"])  # no comment, or not installed: left out
        self.assertEqual(keys[1]["values"], [])  # a range is not a list
        self.assertNotIn("label", keys[2])  # only [picture] keys carry a label

    def test_real_template_has_both_sections(self):
        with open(g.TEMPLATE, encoding="utf-8") as t:
            keys = g.parse_template(t.read())
        self.assertGreaterEqual(len([k for k in keys if k["section"] == "picture"]), 25)
        self.assertGreaterEqual(len([k for k in keys if k["section"] == "untested"]), 70)
        self.assertTrue(all(k["values"][0] == "default" for k in keys if k["values"]))

    def test_no_vodka_entry_is_an_error(self):
        with self.assertRaises(SystemExit):
            g.build({"runners": []})


if __name__ == "__main__":
    unittest.main()
