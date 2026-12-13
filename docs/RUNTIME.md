# The runtime this port sits on

`runtime/` is vendored at **android32/dcr32 v2.0.0**
(`runtime/UPSTREAM_COMMIT`). This page says what of v2 is wired up in this
port, what is not, and why.

| v2 feature | State here |
|---|---|
| ExeFS build (`./build.sh`) | **used** — this is how the port ships |
| 32-bit NRO (`./build.sh nro`) | **not built**: see below |
| `PORT_GL = dkgl` (deko3d) | **built and shipped as a second package**: `./package_dkgl.sh` |
| SaltyNX status output | **on** — Status Monitor shows the port's FPS and resolution |
| Log flushed to the SD card during play | **on** — every `RT_LOG_FLUSH_SECONDS` (5 s) |
| C++ exceptions caught (`dcr32.ld`) | **on** — it is the runtime's own link script |
| `dcr_set_emulator()` | **exposed** as `[debug] force_emulator` |
| Hold + and - to close | **not applicable** — that is the NRO mode's exit |
| `rt_is_nro()` paths | **not applicable** — the ExeFS build is never an NRO |

## SaltyNX

Nothing to configure. `main.c` calls `rt_saltynx_init()` once the services are
up, and the EGL layer calls `rt_saltynx_present()` after every swap, so the
Status Monitor Overlay (and its forks) shows the port's frame rate and the
window it draws into. Without SaltyNX installed both calls do nothing.
`RT_SALTYNX 0` in `port_config.h` would compile them out; this port keeps them.

## The log during play

The watchdog thread flushes the log to the SD card every five seconds while
the game runs, so `debug.log` survives a crash or a forced close. Before v2 the
log only reached the card when it was closed.

## deko3d (`PORT_GL = dkgl`)

dkgl32 ([aks796/dkgl32](https://github.com/aks796/dkgl32), v0.1.0) is OpenGL ES
3.x and EGL on deko3d for 32-bit programs. Unzip its release into this folder so
that `dkgl32/lib/libdkgl.a` exists, then:

```sh
./package_dkgl.sh        # dist/..._sd_v1.0.1_dkgl.zip, the same port on deko3d
```

The NSO comes out at 1.76 MB against Mesa's 3.68 MB.

**What it cannot do yet for this game.** The engine imports 145 `gl*` names.
dkgl32 has 95 of them; 12 more are plain OES aliases of core ES 2/3 calls
(`glBindFramebufferOES` -> `glBindFramebuffer`, and so on); the remaining **38
are GLES 1 fixed-function calls**:

```
glMatrixMode  glLoadIdentity  glLoadMatrixf  glMultMatrixf  glPushMatrix
glPopMatrix   glVertexPointer glNormalPointer glColorPointer glTexCoordPointer
glEnableClientState  glDisableClientState  glClientActiveTexture
glMultiTexCoord4f  glColor4f  glColor4ub  glNormal3f  glTexEnvi  glTexEnvf
glTexEnvfv  glAlphaFunc  glShadeModel  glPointSize  glPointParameterf
glPointParameterfv  glLightf  glLightfv  glLightModelf  glLightModelfv
glMaterialf  glMaterialfv  glFogf  glFogfv  glClipPlanef  glTexImage3DOES
glTexSubImage3DOES  glCompressedTexImage3DOES  glCompressedTexSubImage3DOES
```

`tools/check_dkgl.py` prints that list from the engine's own import table.

The port links dkgl without Mesa's GLES 1 archive, and the build **succeeds**:
those names are not link-time symbols here, they are looked up when the engine
loads, so they end up on the runtime's stand-ins. Whether the 2D path (menus,
HUD, briefings) survives that is what the dkgl package is for testing — Mesa,
which serves all of them, stays the default and is what the release notes point
at. A GLES 1 -> ES 2 layer would be the way to make deko3d a first-class
renderer for this engine.

## `[debug] force_emulator`

```ini
[debug]
force_emulator = true
```

Calls `dcr_set_emulator()` before the engine loads, which puts the runtime on
the paths an emulator needs (no service pause, timing that a hypervisor cannot
give). It is for reproducing an emulator-only bug on real hardware, and the
boot log says when it is on.

## Why there is no NRO

`make nro` in v2.0.0 hands the ELF to devkitPro's `elf2nro`, and that tool
accepts **AArch64 only** — it stops with `Invalid ELF: expected AArch64!` on
this port's 32-bit ARM ELF. switch-tools 1.13.1 is the newest in the devkitPro
repositories, so the tool that would accept ELF32 is not available here.

The format is not a mystery: the 32-bit NROs already on this machine
(`fast5.nro`, `tintin_nx.nro`) share the same header —

```
0x00  20 00 00 14  f0 00 00 00  "HOMEBREW"
0x10  "NRO0"  version  size(0x3c000)  flags
0x20  asset header, then the icon and the NACP
0x3c000  "ASET" — the romfs asset header, then the icon at 0x3c038
```

— so a builder is a matter of writing `tools/elf2nro32.py` the way
`tools/elf2nso32.py` already writes the NSO, and then testing it on hardware
(hbl32 is what loads it). That is deliberately out of scope for this build:
the ExeFS program and the launcher NRO install and start as they always did.

If a later switch-tools accepts ELF32, `./build.sh nro` should produce the
NRO with no change here — the rule is the runtime's, and the port sets
`PORT_NRO_TITLE`, `PORT_NRO_AUTHOR`, `PORT_NRO_VERSION` and `PORT_NRO_ICON`
from `launcher/Makefile` and `launcher/icon.jpg` through the runtime's
defaults.
