import os
import subprocess
import time
from collections import Counter

from support import TreeTest, extended, random_tree, terracube_json


class GeneratedTrees(TreeTest):
    def test_totals_match_python(self):
        random_tree(self, seed=11)
        summary = self.assert_matches_independent_count()
        self.assertEqual(summary["issues"], 0)
        self.assert_matches_independent_count("--threads", "1")
        self.assert_matches_independent_count("--exact")

    def test_totals_match_powershell(self):
        random_tree(self, seed=12)
        script = (
            "$m = Get-ChildItem -LiteralPath $env:TREE -Recurse -File -Force | Measure-Object Length -Sum;"
            "\"$($m.Count) $([long]$m.Sum)\""
        )
        completed = subprocess.run(
            ["powershell", "-NoProfile", "-Command", script],
            capture_output=True, text=True, check=True, env={**os.environ, "TREE": str(self.root)},
        )
        count, size = map(int, completed.stdout.split())
        summary = terracube_json("scan", self.root)["summary"]
        self.assertEqual((summary["files"], summary["logicalSize"]), (count, size))

    def test_types_and_largest_match_python(self):
        random_tree(self, seed=13)
        sizes = {}
        by_extension = Counter()
        for folder, _, names in os.walk(self.root):
            for name in names:
                path = os.path.join(folder, name)
                sizes[path] = os.path.getsize(path)
                stem, dot, extension = name.rpartition(".")
                by_extension[extension.lower() if stem and dot else ""] += sizes[path]
        types = terracube_json("types", self.root, "--top", "0")["types"]
        self.assertEqual({row["extension"]: row["logicalSize"] for row in types["extensions"]["items"]}, dict(by_extension))
        self.assertEqual(sum(group["logicalSize"] for group in types["groups"]), sum(sizes.values()))
        largest = terracube_json("largest", self.root, "--by", "logical", "--top", "25")["largest"]["items"]
        self.assertEqual([item["logicalSize"] for item in largest], sorted(sizes.values(), reverse=True)[:25])
        for item in largest:
            self.assertEqual(sizes[item["path"]], item["logicalSize"])

    def test_ages_follow_the_modification_time(self):
        now = int(time.time())
        day = 86400
        for name, days in {"new": 1, "month": 45, "year": 200, "older": 500, "old": 1000, "ancient": 4000}.items():
            os.utime(self.write(name, b"x" * 1000), (now, now - days * day))
        os.utime(self.write("future", b"x" * 1000), (now, now + 30 * day))
        ages = terracube_json("ages", self.root)["ages"]
        self.assertEqual([band["files"] for band in ages], [1] * 7)

    def test_names_windows_tools_struggle_with(self):
        for name in ["trailing dot.", "trailing space ", "CON", "nul.txt", "lone \ud83d surrogate", "PRN\\aux", " lead"]:
            self.write(name, b"12345")
        self.assert_matches_independent_count()
        paths = {item["path"] for item in terracube_json("largest", self.root)["largest"]["items"]}
        self.assertIn(f"{self.root}\\lone \ud83d surrogate", paths)
        self.assertIn(f"{self.root}\\PRN\\aux", paths)

    def test_very_deep_and_very_long_paths(self):
        deep = extended(self.root)
        while len(deep) < 32000:
            deep += "\\" + "d" * 60
        os.makedirs(deep)
        with open(deep + "\\file.bin", "wb") as file:
            file.write(b"z" * 7777)
        summary = self.assert_matches_independent_count()
        self.assertEqual(summary["logicalSize"], 7777)
        self.assertGreater(summary["folders"], 500)

    def test_a_wide_folder(self):
        for number in range(5000):
            self.write(f"wide\\{number:05}.txt", b"ab")
        summary = self.assert_matches_independent_count()
        self.assertEqual(summary["files"], 5000)
