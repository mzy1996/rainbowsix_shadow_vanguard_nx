#!/usr/bin/env python3
"""axml.py -- read an Android binary manifest (AXML) as an element tree.

    python3 tools/axml.py <AndroidManifest.xml>

Prints every element with its attributes, which is what a port needs to know
before adopting an APK as its base: package, version code and name, activity,
screen support.
"""
import struct
import sys


def u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


class Strings:
    """ResStringPool."""

    def __init__(self, data, off):
        self.d = data
        self.off = off
        self.count = u32(data, off + 8)
        self.flags = u32(data, off + 16)
        self.strings_start = u32(data, off + 20)
        self.utf8 = bool(self.flags & 0x100)
        self.idx = off + 28
        self.base = off + self.strings_start

    def get(self, i):
        if i == 0xFFFFFFFF or i >= self.count:
            return ""
        o = self.base + u32(self.d, self.idx + 4 * i)
        d = self.d
        if self.utf8:
            n = d[o]
            o += 2 if (n & 0x80) else 1
            n = d[o]
            if n & 0x80:
                n = ((n & 0x7F) << 8) | d[o + 1]
                o += 2
            else:
                o += 1
            return d[o:o + n].decode("utf-8", "replace")
        n = u16(d, o)
        o += 2
        if n & 0x8000:
            n = ((n & 0x7FFF) << 16) | u16(d, o)
            o += 2
        return d[o:o + n * 2].decode("utf-16-le", "replace")


def value_of(data, s, ao):
    raw = u32(data, ao + 8)
    dtype = data[ao + 15]
    dval = u32(data, ao + 16)
    if raw != 0xFFFFFFFF:
        return s.get(raw)
    if dtype == 0x10:
        return str(dval)
    if dtype == 0x12:
        return "true" if dval else "false"
    if dtype == 0x01:
        return "#%08x" % dval
    if dtype == 0x03:
        return s.get(dval)
    return "0x%x" % dval


def main():
    data = open(sys.argv[1], "rb").read()
    off = 8
    s = None
    depth = 0
    while off + 8 <= len(data):
        ctype = u16(data, off)
        hsize = u16(data, off + 2)
        csize = u32(data, off + 4)
        if csize <= 0:
            break
        if ctype == 0x0001:
            s = Strings(data, off)
        elif ctype == 0x0102:
            name = s.get(u32(data, off + 20))
            astart = u16(data, off + 24)
            acount = u16(data, off + 28)
            base = off + 16 + astart
            attrs = []
            for i in range(acount):
                ao = base + i * 20
                attrs.append((s.get(u32(data, ao + 4)), value_of(data, s, ao)))
            print("%s<%s%s>" % ("  " * depth, name,
                                "".join(" %s=%s" % kv for kv in attrs)))
            depth += 1
        elif ctype == 0x0103:
            depth = max(0, depth - 1)
        off += csize


if __name__ == "__main__":
    main()
