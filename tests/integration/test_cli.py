import hashlib
import os
import random

from support import TreeTest, random_tree, terracube, terracube_json


class CommandLine(TreeTest):
    def test_help_and_version(self):
        self.assertIn("Usage", terracube())
        self.assertRegex(terracube("--version"), r"^terracube \d+\.\d+\.\d+\n$")

    def test_wrong_usage_exits_with_two(self):
        self.assertIn("Unknown command", terracube("erase", self.root, expect=2))
        self.assertIn("Unknown option", terracube("scan", self.root, "--force", expect=2))

    def test_missing_sources_exit_with_one(self):
        self.assertIn("Cannot open", terracube("scan", self.root / "missing", expect=1))
        not_a_scan = self.workspace / "notes.txt"
        for content in [b"", b"hello", b"TCUBE\x01\r\n", b"TCUBE\x01\r\n" + bytes(64)]:
            not_a_scan.write_bytes(content)
            terracube("scan", not_a_scan, expect=1)

    def test_tables_hold_the_same_numbers_as_json(self):
        self.write("folder\\big.bin", b"x" * 3 * 1024 * 1024)
        self.write("small.txt", b"y" * 2048)
        table = terracube("scan", self.root)
        self.assertIn("3.0 MiB on disk, 3.0 MiB in files", table)
        self.assertIn("folder\\", table)
        self.assertIn("2.0 KiB", terracube("largest", self.root))
        self.assertIn("... 1 more", terracube("scan", self.root, "--top", "1"))
        contents = terracube_json("scan", self.root)["contents"]
        self.assertEqual([item["name"] for item in contents["items"]], ["folder", "small.txt"])

    def test_a_saved_scan_answers_like_the_folder(self):
        random_tree(self, seed=31)
        saved = self.workspace / "scan.tcube"
        terracube("scan", self.root, "--save", saved)
        for command in ["scan", "largest", "types", "ages", "issues"]:
            live = terracube_json(command, self.root, "--top", "0") if command != "ages" else terracube_json(command, self.root)
            loaded = terracube_json(command, saved, "--top", "0") if command != "ages" else terracube_json(command, saved)
            for document in (live, loaded):
                document["summary"].pop("scannedAt")
                document["summary"].pop("durationMs")
            self.assertEqual(live, loaded)
        self.assertIn("needs a folder", terracube("duplicates", saved, expect=1))

    def test_comparison_shows_what_grew(self):
        self.write("logs\\app.log", b"x" * 100_000)
        self.write("old\\gone.bin", b"x" * 50_000)
        self.write("same.bin", b"x" * 10_000)
        first = self.workspace / "first.tcube"
        second = self.workspace / "second.tcube"
        terracube("scan", self.root, "--save", first)
        self.write("logs\\app.log", b"x" * 900_000)
        self.write("fresh\\deep\\new.bin", b"x" * 400_000)
        os.remove(self.root / "old" / "gone.bin")
        terracube("scan", self.root, "--save", second)
        comparison = terracube_json("compare", first, second)["comparison"]
        self.assertEqual(comparison["logicalDelta"], 800_000 + 400_000 - 50_000)
        folders = {item["path"]: (item["state"], item["logicalDelta"]) for item in comparison["folders"]["items"]}
        self.assertEqual(folders, {
            f"{self.root}\\logs": ("changed", 800_000),
            f"{self.root}\\fresh": ("added", 400_000),
            f"{self.root}\\old": ("changed", -50_000),
        })
        self.assertEqual(sum(item["diskDelta"] for item in comparison["folders"]["items"]), comparison["diskDelta"])
        self.assertIn("(added)", terracube("compare", first, second))
        self.assertIn("No sizes changed", terracube("compare", first, first))

    def test_duplicates_match_an_independent_search(self):
        source = random.Random(5)
        contents = [source.randbytes(source.choice([5000, 40_000, 40_000, 90_000])) for _ in range(12)]
        expected = {}
        for number in range(80):
            content = source.choice(contents)
            self.write(f"d{number % 7}\\f{number}.bin", content)
            expected.setdefault(hashlib.sha256(content).hexdigest(), set()).add(f"{self.root}\\d{number % 7}\\f{number}.bin")
        groups = terracube_json("duplicates", self.root, "--top", "0")["duplicates"]["groups"]["items"]
        found = {group["sha256"]: set(group["paths"]) for group in groups}
        self.assertEqual(found, {digest: paths for digest, paths in expected.items() if len(paths) > 1})
        self.assertIn("sets of identical files", terracube("duplicates", self.root))
