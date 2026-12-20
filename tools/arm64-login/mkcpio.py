#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026, jianglijia
"""Build a tiny newc initramfs for the ARM64 Bochs login test."""
import os
import stat
import sys

OUT = sys.argv[1] if len(sys.argv) > 1 else "arm64-login.cpio"
INIT = sys.argv[2] if len(sys.argv) > 2 else "init"


def pad4(n):
    return (4 - (n % 4)) % 4


class Cpio:
    def __init__(self):
        self.buf = bytearray()
        self.ino = 1

    def entry(self, name, mode, data=b"", rdev=(0, 0)):
        namez = name.encode() + b"\0"
        hdr = b"070701"
        fields = [
            self.ino, mode, 0, 0, 1, 0, len(data),
            0, 0, rdev[0], rdev[1], len(namez), 0,
        ]
        for f in fields:
            hdr += b"%08X" % f
        self.buf += hdr
        self.buf += namez
        self.buf += b"\0" * pad4(len(hdr) + len(namez))
        self.buf += data
        self.buf += b"\0" * pad4(len(data))
        self.ino += 1

    def write(self, path):
        # trailer
        namez = b"TRAILER!!!\0"
        hdr = b"070701" + b"".join(b"%08X" % x for x in
                                   [0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0,
                                    len(namez), 0])
        self.buf += hdr + namez
        self.buf += b"\0" * pad4(len(hdr) + len(namez))
        with open(path, "wb") as f:
            f.write(self.buf)


def main():
    with open(INIT, "rb") as f:
        init_data = f.read()
    c = Cpio()
    c.entry(".", stat.S_IFDIR | 0o755)
    c.entry("dev", stat.S_IFDIR | 0o755)
    c.entry("dev/console", stat.S_IFCHR | 0o600, b"", rdev=(5, 1))
    c.entry("proc", stat.S_IFDIR | 0o555)
    c.entry("sys", stat.S_IFDIR | 0o555)
    c.entry("init", stat.S_IFREG | 0o755, init_data)
    c.write(OUT)
    print("wrote %s (%d bytes), init=%d bytes" % (OUT, len(c.buf),
                                                  len(init_data)))


if __name__ == "__main__":
    main()
