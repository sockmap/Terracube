<img src="brand/logo.svg" alt="" width="72">

# Terracube

**See what your disk is made of.** A read-only disk space explorer for Windows, written in C++20. It scans a folder in parallel and shows what takes up space, on the command line, as JSON, or as one offline HTML file with an interactive treemap.

![Report made from generated sample data](docs/report.png)

## What it does

- Scans in parallel, with paths up to 32,767 characters and any Unicode name.
- Counts hard-linked files once. Does not follow junctions or symbolic links, so there are no cycles.
- Shows size on disk next to file size, including sparse and compressed files.
- Measures cloud placeholder files without downloading them.
- Lists every place it could not read.
- Finds identical files by size, then by a partial hash, then by SHA-256 of the whole content.
- Shows the largest files, file types and age.
- Saves scans and shows what grew between two of them.

It never changes, moves or deletes scanned files, never overwrites an existing file with its own output, and needs no administrator rights.

## Build

Needs Windows 10 or 11 on x64, Visual Studio 2022 Build Tools with C++, CMake 3.25+, Node.js 22+ with npm, and Python 3.13 for the tests. The first build downloads npm packages and the doctest library.

```
cmake --preset release
cmake --build --preset release
```

The program is `build\release\Release\terracube.exe`, a single file.

## Use

```
terracube scan D:\Data
terracube scan D:\Data --save monday.tcube
terracube largest D:\Data --top 50
terracube duplicates D:\Data --min-size 1M
terracube compare monday.tcube friday.tcube
terracube report D:\Data --out report.html --duplicates --baseline monday.tcube
```

Other commands are `types`, `ages` and `issues`. Add `--json` for JSON. `terracube help` lists every option. Exit codes are 0 for success, 1 for failure, 2 for wrong usage, and 3 with `--strict` when something could not be read.

Output for a generated sample folder:

```
> terracube scan C:\terracube-sample

  C:\terracube-sample
  229.8 MiB on disk, 229.6 MiB in files
  140 files, 15 folders, 1 ms
  Every folder was read.

    On disk  Share  File size  Files  Name
  102.0 MiB  44.4%  101.9 MiB     16  Footage\
   50.3 MiB  21.9%   50.2 MiB     54  Photos\
   37.3 MiB  16.2%   37.2 MiB     53  Projects\
   32.0 MiB  13.9%   32.0 MiB      3  Backups\
    8.2 MiB   3.6%    8.2 MiB     14  Documents\
```

A scan of `C:\Windows\System32` (about 21,500 files) took around 50 ms with 8 threads and a warm file cache, on a shared machine.

In the report, click a folder to open it. With the keyboard, use the arrow keys to move, Enter to open and Escape to go up.

## Test

```
ctest --preset release
cmake --preset asan
cmake --build --preset asan
ctest --preset asan
```

The `asan` preset runs the same tests under AddressSanitizer. The tests generate folder trees and compare totals with separate counts made in Python and PowerShell. They also check that scanned files stay untouched and that the program does not import Windows functions that delete, move or change files. The cloud test briefly registers its own temporary sync folder.

For the report page, run these in `ui`. The last one needs Microsoft Edge and a report made with `--duplicates` and `--baseline`, from a folder with at least a few files:

```
npm run lint
npm test
npm run e2e -- <report.html>
```

## Limits

- Windows can update a folder listing late for files that are open for writing, or for hard links whose other name lies outside the scan. `--exact` opens every file for its current size, which is slower.
- Reading files to find duplicates can update their last access time, if Windows is set to record it.
- Alternate data streams and the space used by folders themselves are not counted.
- Symbolic links use the same check as junctions. Their test is skipped on accounts that may not create them.
- Network shares and FAT or ReFS drives are not tested. Hard links are only recognised where the file system reports support for them.
- Cloud folders whose contents are not on this PC are listed as unread.
- A report keeps the 20,000 largest items by default and groups the rest. Its lists show the first 200 rows.
- Duplicates need a folder, because a saved scan holds no file contents.
