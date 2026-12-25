import os
import subprocess

from support import TreeTest, terracube, terracube_json


def run_tool(*words):
    return subprocess.run(list(map(str, words)), capture_output=True, text=True, errors="replace", check=True)


def junction(link, target):
    run_tool("cmd", "/c", "mklink", "/J", link, target)


class SpecialFiles(TreeTest):
    def test_hard_links_count_once(self):
        original = self.write("a\\original.bin", os.urandom(300_000))
        for number in range(3):
            os.link(original, f"{original}.{number}")
        os.makedirs(self.root / "b")
        os.link(original, str(self.root / "b" / "far.bin"))
        summary = self.assert_matches_independent_count()
        self.assertEqual(summary["logicalSize"], 300_000)
        self.assertEqual(summary["hardLinkRepeats"], 4)

    def test_junctions_and_cycles_are_not_followed(self):
        self.write("inside\\file.bin", b"x" * 1000)
        outside = self.workspace / "outside"
        outside.mkdir()
        (outside / "secret.bin").write_bytes(b"y" * 999_999)
        junction(self.root / "inside" / "loop", self.root)
        junction(self.root / "away", outside)
        junction(self.root / "dangling", self.workspace / "missing")
        summary = self.assert_matches_independent_count()
        self.assertEqual(summary["logicalSize"], 1000)
        self.assertEqual(summary["links"], 3)
        self.assertEqual(summary["issues"], 0)

    def test_symbolic_links_are_not_followed(self):
        target = self.write("real\\file.bin", b"x" * 5000)
        try:
            os.symlink(target, self.root / "file-link")
            os.symlink(self.root / "real", self.root / "folder-link", target_is_directory=True)
        except OSError as error:
            self.skipTest(f"this account may not create symbolic links: {error}")
        summary = self.assert_matches_independent_count()
        self.assertEqual((summary["logicalSize"], summary["links"]), (5000, 2))

    def test_a_junction_given_as_the_root_is_resolved(self):
        self.write("file.bin", b"x" * 1234)
        link = self.workspace / "link"
        junction(link, self.root)
        summary = terracube_json("scan", link)["summary"]
        self.assertEqual(summary["root"], str(self.root))
        self.assertEqual(summary["logicalSize"], 1234)

    def test_sparse_files_show_both_sizes(self):
        path = str(self.root / "sparse.img")
        with open(path, "wb") as file:
            run_tool("fsutil", "sparse", "setflag", path)
            file.truncate(500_000_000)
            file.seek(400_000_000)
            file.write(b"data" * 1000)
        summary = self.assert_matches_independent_count()
        self.assertEqual(summary["logicalSize"], 500_000_000)
        self.assertLess(summary["diskSize"], 10_000_000)
        self.assertEqual(summary["sparseFiles"], 1)

    def test_compressed_files_show_both_sizes(self):
        path = self.root / "text.log"
        path.write_bytes(b"the same line again\r\n" * 100_000)
        run_tool("compact", "/c", path)
        summary = self.assert_matches_independent_count()
        self.assertEqual(summary["logicalSize"], 2_100_000)
        self.assertLess(summary["diskSize"], 1_000_000)
        self.assertEqual(summary["compressedFiles"], 1)

    def test_system_compressed_files_show_both_sizes(self):
        path = self.root / "program.exe"
        path.write_bytes(b"the same line again\r\n" * 100_000)
        run_tool("compact", "/c", "/exe:lzx", path)
        summary = self.assert_matches_independent_count()
        self.assertEqual(summary["logicalSize"], 2_100_000)
        self.assertLess(summary["diskSize"], 1_000_000)

    def test_unreadable_folders_are_listed(self):
        self.write("open\\file.bin", b"x" * 100)
        self.write("closed\\file.bin", b"x" * 100)
        closed = self.root / "closed"
        run_tool("icacls", closed, "/deny", "*S-1-1-0:(RD)")
        self.addCleanup(run_tool, "icacls", closed, "/remove:d", "*S-1-1-0")
        issues = terracube_json("issues", self.root)["issues"]
        self.assertEqual(issues["total"], 1)
        self.assertEqual(issues["items"][0]["path"], str(closed))
        self.assertEqual(issues["items"][0]["code"], 5)
        self.assertEqual(terracube_json("scan", self.root, "--strict", expect=3)["summary"]["logicalSize"], 100)
        self.assertIn("1 place could not be read", terracube("scan", self.root))
        self.assertIn("Access is denied", terracube("scan", closed, expect=1))

    def test_a_file_that_is_being_written_is_measured_with_exact(self):
        path = str(self.root / "growing.log")
        with open(path, "wb") as file:
            file.write(b"x" * 1_000_000)
            file.flush()
            exact = terracube_json("scan", self.root, "--exact")["summary"]
            self.assertEqual(exact["logicalSize"], 1_000_000)
