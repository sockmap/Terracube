import json
import re

from support import TreeTest, random_tree, terracube, terracube_json


class Report(TreeTest):
    def make_report(self, *options):
        path = self.workspace / "report.html"
        terracube("report", self.root, "--out", path, *options)
        page = path.read_text(encoding="utf-8")
        data = re.search(r'<script id="terracube-data" type="application/json">(.*?)</script>', page, re.S)
        return page, json.loads(data.group(1))

    def test_the_report_holds_the_scan(self):
        random_tree(self, seed=41)
        saved = self.workspace / "saved.tcube"
        terracube("scan", self.root, "--save", saved)
        _, data = self.make_report("--duplicates", "--baseline", saved)
        summary = terracube_json("scan", self.root)["summary"]
        self.assertEqual(data["summary"]["diskSize"], summary["diskSize"])
        self.assertEqual(data["tree"]["disk"][0], summary["diskSize"])
        self.assertEqual(data["comparison"]["diskDelta"], 0)
        self.assertIn("groups", data["duplicates"])

    def test_a_pruned_tree_keeps_every_byte(self):
        random_tree(self, seed=42)
        _, data = self.make_report("--max-entries", "50")
        tree = data["tree"]
        self.assertEqual(len(tree["names"]), 50)
        inside = [0] * 50
        for index in range(1, 50):
            inside[tree["parents"][index]] += tree["disk"][index]
        for owner, _, disk, _ in tree["remainders"]:
            inside[owner] += disk
        for index, kind in enumerate(tree["kinds"]):
            if kind == 1:
                self.assertEqual(inside[index], tree["disk"][index])

    def test_the_page_is_self_contained(self):
        self.write("a.txt", b"abc")
        page, _ = self.make_report()
        self.assertIn("default-src 'none'", page)
        self.assertIsNone(re.search(r'<(?:script|link|img)[^>]+(?:src|href)=', page))
        self.assertIsNone(re.search(r'url\((?!["\']?data:)', page))
