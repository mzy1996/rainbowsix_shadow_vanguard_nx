# Rainbow Six: Shadow Vanguard — Nintendo Switch

**English** | [中文](README.zh-CN.md) · **[Download](../../releases)** · [Reverse-engineering notes](docs/RE_NOTES.md) · [Changelog](docs/CHANGELOG.md)

An unofficial port of Gameloft's *Tom Clancy's Rainbow Six: Shadow Vanguard* —
the Sony Ericsson **Xperia Play** release, 1.1.6 — to the Nintendo Switch. The
game's own 32-bit ARM engine runs as an AArch32 process on the console, with
libnx32 underneath and Mesa's nouveau driver for graphics. No emulator, no
Java VM: this is the game's own code, running natively.

```
64-bit launcher NRO  ──installs──▶  32-bit game program (ExeFS override)
      (libnx)                          libnx32 + Mesa 32-bit (nouveau)
```

`lib/armeabi-v7a/librainbowsix.so` is loaded and run by the
[android32 / dcr32](https://github.com/aks796/android32) runtime — the same one
the sibling *Modern Combat*, *N.O.V.A.* and *Brothers in Arms* ports use. The
Java layer the engine expects is answered in C: its `JNIEnv` calls are served
by a table of handlers, which is what makes its resource loader, audio and
device queries work.

## Status

Version **1.0.0**, played through on hardware.

| | |
|---|---|
| Boot, engine init, 60 fps | working |
| Graphics (nouveau, GLES 2) | working |
| Textures (ATC, the Xperia Play data set) | working |
| Gameloft logo video | working (needs `LOGO.mjpeg`, see below) |
| Menus, HUD, language select | working |
| Gameplay, missions | working |
| Movement stick / camera stick | working |
| Fire, aim, crouch, sprint, reload, grenade, weapon switch | working |
| Audio (the engine's `AudioTrack` stream + `GLMediaPlayer` sounds) | working |
| Saves | the engine writes its own into the game folder |

Known limits: the port targets the **1.1.6** engine (both the Xperia Play and the "HD Free" distribution carry it, and they are 24 bytes apart). Other
builds have a different engine binary), and it is a single-player offline port
— the market, GLLive and IGP integrations answer as "not available", as they
would on a decommissioned phone.

## Install

1. Download `rainbowsix_shadow_vanguard_nx_sd_v1.0.0.zip` from
   [Releases](../../releases) and unpack it into the root of your SD card, so
   that `sdmc:/switch/rainbowsix_shadow_vanguard_nx/` holds the NRO (and
   `LOGO.mjpeg`, if the zip has one).
2. Copy **your own** game files in, next to the NRO:
   - the game APK: the Xperia Play build or the "HD Free" one, either works because both carry the same engine (any file name — it only has to contain
     `lib/armeabi-v7a/librainbowsix.so`, 6466208 bytes);
   - the game data, keeping the phone's own folder name:
     `gameloft/games/GloftR6HP/` (about 754 MB).
3. Start `rainbowsix_shadow_vanguard_nx.nro` from the Homebrew Menu. On the
   first start it installs the 32-bit program as its own HOME-menu icon (an
   Atmosphère ExeFS override) and starts it. From then on the icon is the way
   in.

```
sdmc:/switch/rainbowsix_shadow_vanguard_nx/
    rainbowsix_shadow_vanguard_nx.nro
    LOGO.mjpeg                        (optional, see below)
    <your game>.apk
    gameloft/games/GloftR6HP/
        data/Res.array  data/2d.zip  data/3d.zip  data/3d_tga.zip
        data/texts.zip  data/audio.zip  data/Constants.bin  data/3d/ ...
```

The APK and its data are yours to supply. Nothing of the game is distributed
here — neither in the release zip nor in this repository.

## Controls

The game is played through the phone's **on-screen HUD**, so every Switch
button is a touch at the HUD control it stands for, in the engine's 854x480
pixels — exactly what the phone's Java layer forwarded.

| Switch | Action | The HUD control |
|---|---|---|
| **left stick** | move | the movement stick, centre (122, 376) |
| **right stick** | look | drag across the camera area, centre (427, 240) |
| **ZR** | fire | right bullet button (712, 372) |
| **ZL** | aim / scope | bottom-right button (828, 461) |
| **B** | sprint / cover | bottom-centre button (532, 461) |
| **A** | crouch | bottom-left crouch zone (10, 472) |
| **Y** | reload | tap the weapon icon (798, 21) |
| **R** | throw grenade | tap the grenade icon (774, 117) |
| **D-pad left / right** | previous / next weapon | swipe the weapon icon |
| **D-pad up / down** | grenade up / down | swipe the grenade icon |
| **touch screen** | menus | passed through |

Everything is adjustable in `config.ini` under `[controls]`
(`stick_x/y/r`, `camera_x/y/r`, `fire_x/y`, `aim_x/y`, `sprint_x/y`,
`crouch_x/y`, `weapon_x/y`, `grenade_x/y`, plus `deadzone`,
`look_sensitivity`, `invert_move_y`, `invert_y`). A control that sits a few
pixels off is corrected there, without rebuilding; `tools/hud_windows.py` reads
the positions out of a screenshot.

Other settings: `[display] resolution`, `engine_width/height`, `fps`,
`swap_interval`; `[game] language` (or `auto` to follow the console),
`gpu_profile`; `[debug] log_java_calls`, `boot_log_on_screen`.

## Building

Built against **android32 v2.0.0**, with Mesa as the renderer; ./package_dkgl.sh makes an experimental deko3d one. Requires devkitPro with devkitARM and devkitA64, MSYS2, `libnx32` at
`$(DEVKITPRO)/libnx32`, and 32-bit Mesa in `portlibs32/` (the sibling ports'
`deps/` and `portlibs32/` provide both).

```sh
./build.sh            # the 32-bit game program (rainbowsix_shadow_vanguard_nx.nsp)
./launcher/build.sh   # the 64-bit launcher NRO (launcher/*.nro)
./package.sh          # both, plus the SD zip in dist/
```

`build.sh` ends with the port's own artifact checks (`tools/check_nso.py`,
`tools/check_npdm.py`), so a broken NSO or NPDM fails the build instead of the
console.

The import table is generated: `tools/gen_needed.py` refreshes
`tools/imports_needed.txt` from the APK's library, and
`tools/gen_imports_local.py` writes `source/imports.c` (local stand-ins for the
runtime's pyelftools-based scripts).

## How it works

| path | |
|---|---|
| `source/` | the port: boot sequence, JNI answers, GL, audio, input, config |
| `launcher/` | the 64-bit NRO that installs and starts the 32-bit program |
| `runtime/` | the android32/dcr32 runtime this port is built on, vendored at **v2.0.0** |
| `tools/` | build, packaging, checking, and the analysis aids (a DEX reader, an ELF string dump, the HUD measurement) |
| `docs/` | what was read out of the APK and the engine, the port's status, and [what of the runtime v2 is wired up](docs/RUNTIME.md) |

The engine is told its screen is the Xperia Play's 854x480 and the port scales
`glViewport`/`glScissor` on the window by 1.5 to fill 1280x720 (both 16:9). Its
ATC textures are decoded to RGBA in `source/r6_atc.c` and uploaded
uncompressed; on the phone Gameloft's injected `libStormGLOFT.so` did the same,
which is why the port does not need to load it.

Sound comes out of two paths, both mixed by `source/r6_audio.c` onto audout:
the engine's own Vox mixer, which opens an `android.media.AudioTrack` and
streams PCM into it (`getMinBufferSize` / `<init>` / `write` / `release` are
answered with a ring buffer), and its `GLMediaPlayer` calls, which play the
1668 sounds inside `data/audio.zip` on demand.

`docs/RE_NOTES.md` has the details: the boot sequence recovered from
`classes.dex`, the JNI method table found in the engine's strings, the data
layout, and the ATC format.

## Logo video (optional)

The Gameloft logo the phone's Java layer played before the game is played by
the port itself, from `LOGO.mjpeg` next to the NRO. Build it from your own copy
of the game's video:

```sh
python3 tools/make_intro.py "LOGO_Gameloft_480x800.mp4" LOGO.mjpeg
```

(the file that ships in `data/video/`). Without it the engine starts straight
away; any button or a touch skips it.

## Credits

* [android32 / dcr32](https://github.com/aks796/android32) — the 32-bit runtime
  this port is built on.
* The sibling ports this one follows — Modern Combat 2, Brothers in Arms 2,
  N.O.V.A. 1/2 — for the layout, the JNI model, the ATC decoder and the build
  conventions.
* Mesa (nouveau), libnx32, libnx, devkitPro.
* `stb_vorbis` and `stb_image` (public domain).

*Tom Clancy's Rainbow Six: Shadow Vanguard* and all of its assets are
© Gameloft / Ubisoft. This repository contains none of them; the port's own
code is MIT — see [LICENSE](LICENSE).
