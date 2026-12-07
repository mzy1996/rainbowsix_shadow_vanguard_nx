# Rainbow Six: Shadow Vanguard — Nintendo Switch

**[English](README.md) | [中文](README.zh-CN.md)**

An unofficial port of Gameloft's *Rainbow Six: Shadow Vanguard* — the Sony
Ericsson **Xperia Play** release, 1.1.6 — to the Nintendo Switch. The game's
own 32-bit ARM engine runs as an AArch32 process on the console, with
libnx32 underneath and Mesa's nouveau driver for graphics. No emulator, no
Java VM.

```
64-bit launcher NRO  ──installs──▶  32-bit game program (ExeFS override)
      (libnx)                          libnx32 + Mesa 32-bit (nouveau)
```

`lib/armeabi-v7a/librainbowsix.so` is loaded and run by the
[android32 / dcr32](https://github.com/aks796/android32) runtime — the same one
the sibling Modern Combat, N.O.V.A. and Brothers in Arms ports use. The Java
layer the engine expects is answered in C: its `JNIEnv` calls are served by a
table of handlers (`source/r6_jni.c`), which is what makes its resource
loader, audio and device queries work.

## Status

**Built and artifact-checked; not yet run on a console.** The 32-bit NSP passes
the runtime's own NSO/NPDM checks, and the launcher installs it as its
forwarder's ExeFS override. What a first hardware run can disagree with is
listed in [docs/RE_NOTES.md](docs/RE_NOTES.md) (there are six places).

## What you need

* The Xperia Play 1.1.6 APK — it must contain
  `lib/armeabi-v7a/librainbowsix.so`, 6466208 bytes.
* The matching data: the `gameloft/games/GloftR6HP/` folder (≈754 MB).
* A Switch with Atmosphère and a launcher that can start an NRO (sphaira,
  hbmenu).

The APK and its data are yours to supply; nothing of the game is in this
repository.

## Layout on the SD card

```
sdmc:/switch/rainbowsix_shadow_vanguard_nx/
    rainbowsix_shadow_vanguard_nx.nro                 the launcher (this port)
    <your game>.apk           any name; the launcher says what it found
    gameloft/games/GloftR6HP/ the game data, exactly as the phone had it
        data/Res.array  data/2d.zip  data/3d.zip  data/3d_tga.zip
        data/texts.zip  data/audio.zip  data/Constants.bin  data/3d/ ...
```

## Building

Requires devkitPro with devkitARM and devkitA64, MSYS2, libnx32 at
`$(DEVKITPRO)/libnx32`, and Mesa 32-bit in `portlibs32/` (both are in the
sibling ports' `deps/` and `portlibs32/`).

```sh
./build.sh            # the 32-bit game program (rainbowsix_shadow_vanguard_nx.nsp)
./launcher/build.sh   # the 64-bit launcher NRO (launcher/rainbowsix_shadow_vanguard_nx.nro)
./package.sh          # both, plus a release zip in dist/
```

`build.sh` ends with the port's own artifact checks (`tools/check_nso.py`,
`tools/check_npdm.py`), so a broken NSO or NPDM fails the build instead of the
console.

The import table is generated: `tools/gen_needed.py` refreshes
`tools/imports_needed.txt` from the APK's library, and
`tools/gen_imports_local.py` writes `source/imports.c` (both are local
stand-ins for the runtime's pyelftools-based scripts).

## Controls

The port plays the phone: it tells the engine it runs on an Xperia Play with
the slider open and both touchpads present, then sends the phone's own input
events.

| Switch | Action | The phone's event |
|---|---|---|
| **left stick** | move (left touchpad) | touch with the touchpad flag, around (170, 360) |
| **right stick** | look (right touchpad) | touch with the touchpad flag, around (640, 240) |
| **D-pad** | directions | key codes 19–22 |
| **A / B / X / Y** | ✕ / ○ / □ / △ | 96 / 97 / 99 / 100 (`nintendo` labels; `xperia` swaps A/B and X/Y to the phone's positions) |
| **L / ZL** | aim | `BUTTON_L1` (102) |
| **R / ZR** | fire | `BUTTON_R1` (103) |
| **+ / −** | Start / Select | 108 / 109 |
| **stick clicks** | Back / Menu | 4 / 82 |
| **touch screen** | menus | passed through, scaled to 854x480 |

All of it is tunable in `config.ini` under `[controls]`: `look_mode`
(`pad` = the touch holds a position like the phone's nub, `drag` = it moves
across the screen as the stick is held), `look_sensitivity`, `invert_y`,
`deadzone`, `pad_radius`, the two pad centres (`move_pad_x/y`,
`look_pad_x/y`) and `button_layout` (`xperia` or `nintendo`).

The engine's keyboard handler (`notifyKeyPressed`) understands only the
D-pad, L1/R1, Back and Menu codes — the rest of the phone's buttons reach it
through the same codes the phone sent, so a mapping that turns out wrong is
one table entry in `source/r6_input.c`.

## How it works

| path | |
|---|---|
| `source/` | the port: boot sequence, JNI answers, GL, audio, input, config |
| `launcher/` | the 64-bit NRO that installs and starts the 32-bit program |
| `runtime/` | the android32/dcr32 runtime this port is built on (vendored) |
| `tools/` | build, packaging, checking and import-table scripts |
| `docs/` | design notes: what was read out of the APK and the engine |

The engine is told its screen is the Xperia Play's 854x480 and the port scales
`glViewport`/`glScissor` on the window by 1.5 to fill 1280x720 (both 16:9).
Its ATC textures (the data set is the Adreno "ATC" profile) are decoded to
RGBA in `source/r6_atc.c` and uploaded uncompressed; the phone did the same in
Gameloft's injected `libStormGLOFT.so`, which the port does not need.

The engine's sound comes out of two paths, both mixed by `source/r6_audio.c`
onto audout: its `GLMediaPlayer` calls (the mixer reads the 1668 sounds inside
`data/audio.zip` on demand) and the engine's own Vox mixer, which opens an
`android.media.AudioTrack` and streams PCM into it — the port answers
`getMinBufferSize` / `<init>` / `write` / `release` with a ring buffer that the
same mixer plays.


## Logo video (optional)

The Gameloft logo the phone's Java layer played before the game is played by
the port itself, from `LOGO.mjpeg` next to the NRO. Build it from your own
copy of the game's video:

```sh
python3 tools/make_intro.py "LOGO_Gameloft_480x800.mp4" LOGO.mjpeg
```

(the file that ships in `data/video/`). Without it the engine starts straight
away; any button or a touch skips it. The player is `source/r6_intro.c`, the
same MJPG container the MC2BP_NX and nova_nx ports use.
## Credits

* [android32 / dcr32](https://github.com/aks796/android32) — the 32-bit
  runtime this port is built on.
* [mc2bp_nx](../MC2BP_NX), [bia2_nx](../bia2_nx), [nova2_nx](../nova2_nx) —
  layout, JNI, ATC and build conventions this port follows.
* Mesa (nouveau), libnx32, libnx, devkitPro.
* `stb_vorbis` (public domain).

*Rainbow Six: Shadow Vanguard* and all of its assets are (c) Gameloft. This
repository contains none of them; the port's own code is MIT — see
[LICENSE](LICENSE).

