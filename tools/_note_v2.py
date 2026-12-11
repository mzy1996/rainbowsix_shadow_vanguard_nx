import io

def patch(path, pairs):
    s = open(path, encoding="utf-8").read()
    for old, new in pairs:
        if old in s:
            s = s.replace(old, new, 1)
        else:
            print("  miss in %s: %s" % (path, old[:56]))
    open(path, "w", encoding="utf-8", newline="").write(s)

patch("README.md", [
    ("| `docs/` | what was read out of the APK and the engine, and the port's status |",
     "| `docs/` | what was read out of the APK and the engine, the port's status, and [what of the runtime v2 is wired up](docs/RUNTIME.md) |"),
])

patch("README.zh-CN.md", [
    ("| `docs/` | 从 APK 和引擎里读出来的东西，以及移植状态 |",
     "| `docs/` | 从 APK 和引擎里读出来的东西、移植状态，以及[运行库 v2 的实装情况](docs/RUNTIME.md) |"),
])

patch("docs/CHANGELOG.md", [
    ("## 1.0.1 — 2026-12-08\n\n",
     """## 1.0.1 — 2026-12-08

* **Everything of runtime v2.0.0 except the NRO output is wired up**
  ([docs/RUNTIME.md](RUNTIME.md)): SaltyNX gets the port's FPS and resolution
  for Status Monitor, the log reaches the SD card every five seconds during
  play, the C++ exception table is the runtime's new `dcr32.ld`, and
  `PORT_GL=dkgl` is available for when dkgl32 is published. `[debug]
  force_emulator` exposes v2's `dcr_set_emulator()` so an emulator-only bug can
  be reproduced on hardware. `./build.sh nro` is the one thing that does not
  work yet: devkitPro's `elf2nro` accepts AArch64 only, and switch-tools
  1.13.1 is the newest available.

"""),
])
print("docs patched")
