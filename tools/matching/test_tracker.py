import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from xml.etree import ElementTree

import tracker as t


class MatchingTests(unittest.TestCase):
    def test_regression(self):
        for after in [(3,5,24,50), (4,5,19,50)]:
            with self.assertRaises(ValueError):
                t.check({"game": (4,5,20,50)}, {"game": after})

    def test_verify_and_preserve(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            report = out / "progress.md"
            report.write_text("| game | 1 / 2 (50%) | 20 / 50 (40%) |\n| **Total** | 1 / 2 (50%) | 20 / 50 (40%) |\n")
            funcs = {0x401000: (20,"game"), 0x401100: (30,"game"), 0x407930: (3,"game")}
            results = {"401000": {"ok": True}}
            with patch.multiple(t, OUT=out, REPORT=report, INDEX=out/"functions.csv"), \
                 patch.object(t.mtool,"cmd_report"), patch.object(t.mtool,"load_functions",return_value=funcs), \
                 patch.object(t.mtool,"coverage",return_value=(funcs,results)):
                t.main("verify")
                ElementTree.parse(out/"map.svg")
                data = json.loads((out/"report.json").read_text())
                self.assertEqual(data["measures"]["matched_code"], "20")
                unit = data["units"][0]
                self.assertEqual(unit["metadata"]["progress_categories"], ["game"])
                self.assertEqual(data["categories"], [
                    dict(id="game", name="Game", measures=unit["measures"])])
                self.assertEqual(len(data["units"][0]["functions"]),2)
                self.assertIn("401100,30,game,unmatched", (out/"remaining.csv").read_text())
                results.clear()
                with self.assertRaisesRegex(ValueError, "401000"):
                    t.main("verify")


if __name__ == "__main__":
    unittest.main()
