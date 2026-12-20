#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
"""Build a deterministic newc cpio initramfs for the LinxISA guest."""
import argparse
import os
import stat
import sys

MAGIC = b"070701"
TRAILER = "TRAILER!!!"


def _pad4(out):
    out.extend(b"\0" * ((4 - len(out) % 4) % 4))


def _entry(out, ino, name, mode, data=b"", rdev=(0, 0)):
    name_b = name.encode("ascii")
    fields = [
        ino,
        mode,
        0,  # uid
        0,  # gid
        1,  # nlink
        0,  # mtime
        len(data),
        0,  # devmajor
        0,  # devminor
        rdev[0],
        rdev[1],
        len(name_b) + 1,
        0,  # check
    ]
    header = MAGIC + b"".join(b"%08X" % f for f in fields)
    assert len(header) == 110
    out.extend(header)
    out.extend(name_b)
    out.extend(b"\0")
    _pad4(out)
    out.extend(data)
    _pad4(out)


def _add_parents(entries, relpath):
    parent = os.path.dirname(relpath)
    while parent:
        if parent not in entries:
            entries[parent] = ("dir", stat.S_IFDIR | 0o755, b"", (0, 0))
        parent = os.path.dirname(parent)


def build_cpio(root, init, output):
    entries = {}

    def add_dir(path):
        entries[path] = ("dir", stat.S_IFDIR | 0o755, b"", (0, 0))

    for base in ("dev", "etc", "lib", "lib/modules", "proc", "root", "sys", "tmp"):
        add_dir(base)
    entries["dev/console"] = ("chr", stat.S_IFCHR | 0o600, b"", (5, 1))
    entries["dev/null"] = ("chr", stat.S_IFCHR | 0o666, b"", (1, 3))
    entries["dev/ttyS0"] = ("chr", stat.S_IFCHR | 0o600, b"", (4, 64))

    if root is not None:
        if not os.path.isdir(root):
            raise FileNotFoundError("root directory not found: %s" % root)
        for dirpath, dirnames, filenames in os.walk(root):
            dirnames.sort()
            filenames.sort()
            rel_dir = os.path.relpath(dirpath, root)
            if rel_dir != ".":
                st = os.lstat(dirpath)
                add_dir(rel_dir.replace(os.sep, "/"))
            for fname in filenames:
                full = os.path.join(dirpath, fname)
                rel = os.path.relpath(full, root).replace(os.sep, "/")
                st = os.lstat(full)
                with open(full, "rb") as f:
                    data = f.read()
                if stat.S_ISLNK(st.st_mode):
                    entries[rel] = (
                        "file",
                        stat.S_IFLNK | 0o777,
                        os.readlink(full).encode("utf-8"),
                        (0, 0),
                    )
                else:
                    entries[rel] = (
                        "file",
                        stat.S_IFREG | (st.st_mode & 0o777),
                        data,
                        (0, 0),
                    )

    if init is not None:
        if not os.path.isfile(init):
            raise FileNotFoundError("init binary not found: %s" % init)
        with open(init, "rb") as f:
            data = f.read()
        entries["init"] = ("file", stat.S_IFREG | 0o755, data, (0, 0))

    if "init" not in entries:
        raise ValueError("no init entry; pass --init or place init in root")

    for name in entries:
        _add_parents(entries, name)

    out = bytearray()
    ino = 1
    for name in sorted(entries):
        kind, mode, data, rdev = entries[name]
        _entry(out, ino, name, mode, data, rdev)
        ino += 1
    _entry(out, ino, TRAILER, 0)

    os.makedirs(os.path.dirname(os.path.abspath(output)), exist_ok=True)
    with open(output, "wb") as f:
        f.write(out)
    return len(out)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root_pos", nargs="?", help="optional staging root directory")
    parser.add_argument("output_pos", nargs="?", help="optional output cpio path")
    parser.add_argument("--root", dest="root", help="staging root directory to pack")
    parser.add_argument("--init", help="init binary to place at /init")
    parser.add_argument("--output", dest="output", help="output cpio path")
    args = parser.parse_args(argv)

    root = args.root or args.root_pos
    output = args.output or args.output_pos or "bochs-3.1/test-debian/linx-initramfs-login.cpio"
    if root is None and args.init is None:
        args.init = "bochs-3.1/test-debian/linxinit"
    size = build_cpio(root, args.init, output)
    print("wrote %s (%d bytes)" % (output, size))
    return 0


if __name__ == "__main__":
    sys.exit(main())
