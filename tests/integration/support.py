import ctypes
import json
import os
import random
import shutil
import stat
import subprocess
import tempfile
import unittest
from ctypes import wintypes
from pathlib import Path

EXECUTABLE = os.environ["TERRACUBE_EXE"]
EXTENDED = "\\\\?\\"

kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
kernel32.CreateFileW.restype = wintypes.HANDLE
kernel32.CreateFileW.argtypes = [
    wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID,
    wintypes.DWORD, wintypes.DWORD, wintypes.HANDLE,
]
kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
kernel32.GetFileInformationByHandleEx.argtypes = [
    wintypes.HANDLE, ctypes.c_int, wintypes.LPVOID, wintypes.DWORD,
]
kernel32.GetCompressedFileSizeW.restype = wintypes.DWORD
kernel32.GetCompressedFileSizeW.argtypes = [wintypes.LPCWSTR, ctypes.POINTER(wintypes.DWORD)]


class StandardInfo(ctypes.Structure):
    _fields_ = [
        ("allocated", ctypes.c_longlong),
        ("size", ctypes.c_longlong),
        ("links", wintypes.DWORD),
        ("delete_pending", ctypes.c_ubyte),
        ("directory", ctypes.c_ubyte),
    ]


def extended(path):
    path = str(path)
    return path if path.startswith(EXTENDED) else EXTENDED + path


def allocated_size(path):
    attributes = os.lstat(path).st_file_attributes
    if attributes & (stat.FILE_ATTRIBUTE_SPARSE_FILE | stat.FILE_ATTRIBUTE_COMPRESSED):
        high = wintypes.DWORD()
        low = kernel32.GetCompressedFileSizeW(path, ctypes.byref(high))
        return (high.value << 32) | low
    share_all = 7
    open_existing = 3
    read_attributes = 0x80
    handle = kernel32.CreateFileW(path, read_attributes, share_all, None, open_existing, 0x02200000, None)
    if handle == wintypes.HANDLE(-1).value:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        info = StandardInfo()
        if not kernel32.GetFileInformationByHandleEx(handle, 1, ctypes.byref(info), ctypes.sizeof(info)):
            raise ctypes.WinError(ctypes.get_last_error())
        return info.allocated
    finally:
        kernel32.CloseHandle(handle)


def independent_count(root):
    totals = {"files": 0, "folders": 0, "links": 0, "logicalSize": 0, "diskSize": 0}
    seen = set()
    pending = [extended(root)]
    while pending:
        with os.scandir(pending.pop()) as entries:
            for entry in entries:
                if entry.is_symlink() or entry.is_junction():
                    totals["links"] += 1
                elif entry.is_dir(follow_symlinks=False):
                    totals["folders"] += 1
                    pending.append(entry.path)
                else:
                    totals["files"] += 1
                    details = os.stat(entry.path, follow_symlinks=False)
                    if (details.st_dev, details.st_ino) not in seen:
                        seen.add((details.st_dev, details.st_ino))
                        totals["logicalSize"] += details.st_size
                        totals["diskSize"] += allocated_size(entry.path)
    return totals


def terracube(*words, expect=0):
    completed = subprocess.run([EXECUTABLE, *map(str, words)], capture_output=True, timeout=120)
    output = completed.stdout.decode("utf-8")
    errors = completed.stderr.decode("utf-8")
    if completed.returncode != expect:
        raise AssertionError(f"exit code {completed.returncode}, expected {expect}\n{output}\n{errors}")
    return output if expect in (0, 3) else errors


def terracube_json(*words, expect=0):
    return json.loads(terracube(*words, "--json", expect=expect))


def make_executable_writable(function, path, _):
    os.chmod(path, stat.S_IWRITE)
    function(path)


class TreeTest(unittest.TestCase):
    def setUp(self):
        self.workspace = Path(os.path.realpath(tempfile.mkdtemp(prefix="terracube-test-")))
        self.root = self.workspace / "tree"
        self.root.mkdir()
        self.addCleanup(shutil.rmtree, extended(self.workspace), onexc=make_executable_writable)

    def write(self, relative, content):
        path = extended(self.root / relative) if isinstance(relative, Path) else extended(self.root) + "\\" + relative
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as file:
            file.write(content)
        return path

    def assert_matches_independent_count(self, *options):
        summary = terracube_json("scan", self.root, *options)["summary"]
        expected = independent_count(self.root)
        self.assertEqual({key: summary[key] for key in expected}, expected)
        return summary


def random_tree(test, seed, files=600):
    source = random.Random(seed)
    folders = [""]
    names = ["plain", "räksmörgås", "漢字", "Кириллица", "emoji 😀", "space  inside", "#%&'(){}", "עברית", "e\u0301"]
    for number in range(80):
        folders.append(source.choice(folders) + source.choice(names) + f" {number}\\")
    extensions = [".txt", ".JPG", ".dll", ".mp4", "", ".漢", ".tar.gz"]
    for number in range(files):
        size = source.choice([0, 1, 500, 4096, 4097, source.randrange(200_000)])
        name = source.choice(folders) + source.choice(names) + f"-{number}" + source.choice(extensions)
        test.write(name, source.randbytes(size))
