import hashlib
import os
import struct
import subprocess
from pathlib import Path

from support import EXECUTABLE, TreeTest, extended, random_tree, terracube

CHANGING_FUNCTIONS = {
    "CopyFileW", "CopyFileExW", "CreateDirectoryW", "CreateHardLinkW", "CreateSymbolicLinkW", "DeleteFileA",
    "DeleteFileW", "DeviceIoControl", "EncryptFileW", "MoveFileW", "MoveFileExW", "MoveFileWithProgressW",
    "RemoveDirectoryW", "ReplaceFileW", "SetEndOfFile", "SetFileAttributesW", "SetFileInformationByHandle",
    "SetFileSecurityW", "SetFileTime", "SetNamedSecurityInfoW", "SetSecurityInfo", "ShellExecuteW",
    "CreateProcessW", "SHFileOperationW",
}


def imported_functions(path):
    image = Path(path).read_bytes()
    header = struct.unpack_from("<I", image, 0x3C)[0]
    section_count, optional_size = struct.unpack_from("<H12xH", image, header + 6)
    optional = header + 24
    import_table = struct.unpack_from("<I", image, optional + 112 + 8)[0]
    sections = [
        struct.unpack_from("<8xIIII", image, optional + optional_size + 40 * index) for index in range(section_count)
    ]

    def offset(address):
        for size, start, raw_size, raw in sections:
            if start <= address < start + max(size, raw_size):
                return raw + address - start
        raise ValueError(hex(address))

    def text(address):
        start = offset(address)
        return image[start:image.index(b"\0", start)].decode("ascii")

    functions = set()
    descriptor = offset(import_table)
    while struct.unpack_from("<I", image, descriptor + 12)[0]:
        lookup, thunks = struct.unpack_from("<I12xI", image, descriptor)
        entry = offset(lookup or thunks)
        while value := struct.unpack_from("<Q", image, entry)[0]:
            if not value >> 63:
                functions.add(text(value + 2))
            entry += 8
        descriptor += 20
    return functions


def fingerprint(root):
    state = {}
    for folder, folders, files in os.walk(extended(root)):
        for name in folders + files:
            path = os.path.join(folder, name)
            details = os.lstat(path)
            content = hashlib.sha256(Path(path).read_bytes()).hexdigest() if name in files else None
            state[path] = (details.st_size, details.st_mtime_ns, details.st_ctime_ns, details.st_birthtime_ns,
                           details.st_file_attributes, details.st_ino, content)
    permissions = subprocess.run(["icacls", str(root), "/T", "/C"], capture_output=True, check=True).stdout
    return state, permissions


class ReadOnly(TreeTest):
    def test_no_command_changes_the_scanned_files(self):
        random_tree(self, seed=21, files=200)
        before = fingerprint(self.root)
        saved = self.workspace / "saved.tcube"
        terracube("scan", self.root, "--save", saved, "--exact")
        for command in ["scan", "largest", "types", "ages", "issues", "duplicates"]:
            terracube(command, self.root)
            terracube(command, self.root, "--json")
        terracube("duplicates", self.root, "--min-size", "0")
        terracube("compare", saved, saved)
        terracube("report", self.root, "--out", self.workspace / "report.html", "--duplicates", "--baseline", saved)
        self.assertEqual(fingerprint(self.root), before)

    def test_the_program_cannot_reach_functions_that_change_files(self):
        functions = imported_functions(EXECUTABLE)
        self.assertIn("CreateFileW", functions)
        self.assertEqual(functions & CHANGING_FUNCTIONS, set())

    def test_existing_files_are_never_overwritten(self):
        self.write("a.txt", b"abc")
        for command, option in [("scan", "--save"), ("report", "--out")]:
            target = self.workspace / f"precious-{command}"
            target.write_bytes(b"keep me")
            errors = terracube(command, self.root, option, target, expect=1)
            self.assertIn("already exists", errors)
            self.assertEqual(target.read_bytes(), b"keep me")
