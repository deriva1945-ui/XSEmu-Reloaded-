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
        with open(g.CATALOG, encoding="utf-8") as f:
            want = json.dumps(g.build(json.load(f)), indent=2, ensure_ascii=False) + "\n"
        with open(g.OUT, encoding="utf-8") as f:
            self.assertEqual(f.read(), want)

    def test_no_vodka_entry_is_an_error(self):
        with self.assertRaises(SystemExit):
            g.build({"runners": []})


if __name__ == "__main__":
    unittest.main()
