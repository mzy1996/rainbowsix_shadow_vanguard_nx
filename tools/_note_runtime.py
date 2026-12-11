import io

def patch(path, pairs):
    s = open(path, encoding="utf-8").read()
    for old, new in pairs:
        if old in s:
            s = s.replace(old, new)
        else:
            print("  miss in %s: %s" % (path, old[:48]))
    open(path, "w", encoding="utf-8", newline="").write(s)

patch("README.md", [
    ("| `runtime/` | the android32/dcr32 runtime this port is built on (vendored) |",
     "| `runtime/` | the android32/dcr32 runtime this port is built on, vendored at **v2.0.0** |"),
    ("Requires devkitPro with devkitARM and devkitA64, MSYS2, `libnx32` at",
     "Built against **android32 v2.0.0**. Requires devkitPro with devkitARM and devkitA64, MSYS2, `libnx32` at"),
])

patch("README.zh-CN.md", [
    ("| `runtime/` | 本移植所基于的 android32/dcr32 运行时（vendored） |",
     "| `runtime/` | 本移植所基于的 android32/dcr32 运行时，vendored 于 **v2.0.0** |"),
    ("需要 devkitPro（devkitARM + devkitA64）",
     "基于 **android32 v2.0.0** 构建。需要 devkitPro（devkitARM + devkitA64）"),
])
print("readmes patched")
