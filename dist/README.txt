Rainbow Six: Shadow Vanguard — Nintendo Switch (rainbowsix_shadow_vanguard_nx) 0.0.1
================================================================

Unofficial port of Gameloft's Rainbow Six: Shadow Vanguard (the Sony
Ericsson Xperia Play release, 1.1.6) to the Nintendo Switch. The game's own
32-bit ARM engine (librainbowsix.so) runs as an AArch32 process on the
console, with libnx32 underneath and Mesa's nouveau driver for graphics.
Nothing of the game is in this package.

You need
--------
1. The game's APK (the Xperia Play 1.1.6 build): it must contain
   lib/armeabi-v7a/librainbowsix.so, 6466208 bytes.
   Copy it to   sdmc:/switch/rainbowsix_shadow_vanguard_nx/   (any file name).
2. The game's data, the "gameloft" folder from the Xperia Play build:
   copy it so that
     sdmc:/switch/rainbowsix_shadow_vanguard_nx/gameloft/games/GloftR6HP/data/Res.array
     sdmc:/switch/rainbowsix_shadow_vanguard_nx/gameloft/games/GloftR6HP/data/3d_tga.zip
     sdmc:/switch/rainbowsix_shadow_vanguard_nx/gameloft/games/GloftR6HP/data/audio.zip
   (and the rest: 2d.zip, 3d.zip, texts.zip, Constants.bin, the .array
   files, data/3d, data/2d, data/android, data/menus, data/automat, ...)
   all exist. About 754 MB.

How to start
------------
* Copy rainbowsix_shadow_vanguard_nx.nro to sdmc:/switch/rainbowsix_shadow_vanguard_nx/.
* Start it from the Homebrew Menu (sphaira or nxdumptool's hbmenu).
  On the first start it installs the 32-bit program as its own HOME-menu
  icon (an Atmosphère ExeFS override) and then starts it.
* The launcher shows what it found: the engine build in the APK and where
  the data is. If either is missing it says what to copy where.

Controls
--------
The port plays the phone: the engine is told it runs on an Xperia Play with
the slider open and both touchpads present, and it gets the phone's own
input events.

  left stick          move            (touchpad 1)
  right stick         look            (touchpad 2)
  D-pad               directions      (Android D-pad codes)
  A / B / X / Y       the phone's face buttons
  L                   aim             (BUTTON_L1)
  R / ZR              fire            (BUTTON_R1)
  ZL                  BUTTON_L2
  + / -               Start / Select
  left stick click    Back
  touch screen        menus, on-screen controls (passed through)

The AI in the two sticks, the button mapping and the touchpad centres are
documented in docs/RE_NOTES.md; if something is off on your console, the
debug log (sdmc:/switch/rainbowsix_shadow_vanguard_nx/debug.log) says which event the engine got.

Settings
--------
sdmc:/switch/rainbowsix_shadow_vanguard_nx/config.ini is written on the first start. The useful
ones:

  [display] engine_width / engine_height
      the size the engine believes it renders at (default 854x480, the
      Xperia Play's screen; the GPU scales the result to the window)
  [display] resolution     720, 1080 or auto
  [game] gpu_profile       0..3, what Java's Game.getGPUInfo() answers
                           (2 = the Adreno class, the default)
  [game] language          auto, en, de, fr, it, es, jp, ru, zh
  [debug] log_java_calls   write every Java call to debug.log

What is not tested
-------------------
This port was built and its artifacts checked (NSO segments/hashes, NPDM,
installability), but it has not been run on a console yet. docs/RE_NOTES.md
lists the five places a first run can disagree with the phone; the log is
written for exactly that.

Credits
-------
android32 / dcr32 by aks796 (the runtime every 32-bit Gameloft port shares);
libnx32, libnx, devkitPro; Mesa and the nouveau driver; stb_vorbis (public
domain). The ATC decoder follows nova2_nx's, which was checked against the
game's own font atlas. Rainbow Six: Shadow Vanguard is (c) Gameloft; this
package contains none of it.

Logo video (optional)
---------------------
The Gameloft logo the phone plays before the game can be played by the port
too. Build LOGO.mjpeg from your own copy of the game's video:

  python3 tools/make_intro.py "LOGO_Gameloft_480x800.mp4" LOGO.mjpeg

and copy it next to the NRO (sdmc:/switch/rainbowsix_shadow_vanguard_nx/
LOGO.mjpeg). Without it the engine starts straight away. Any button or a
touch skips the logo.