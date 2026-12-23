# Changelog

## 1.0.1 — 2026-12-08

* **Purple foliage/prop models fixed (`texture` uniform binding).** Renaming
  `uniform lowp sampler2D texture;` in `glShaderSource` caused Glitch Engine's
  `CGLSLShaderHandler` (`glGetActiveUniform` / `glGetUniformLocation`) to miss
  the `"texture"` material parameter used by `AlphaTestFS.glsl`,
  `UnlitTexturedAlphaTestFP.glsl`, and `default_pixel_shader.glsl`, falling
  back to the engine's solid-magenta dummy texture on trees, hedges, and
  statues. Mesa now compiles the original GLSL ES 1.00 shaders untouched, and
  the `DCR_GL_DKGL` path uses a same-length 7-char alias (`_r6_tex`), translates
  both `glGetUniformLocation` and `glGetActiveUniform` back to `"texture"`, and
  normalises `varying MAXP` to `varying highp` so `ProfileCOMMON_emul` keeps
  `vTexCoord0..2`.

* **Fire and crouch solved from ARM disassembly and HUD1.array hit-zone parsing.**
  1. **Fire (ZR):** `r6_main.c` and `r6_jni.c` still reported `nativeIsSlideEnable = 1`
     ("Xperia Play gamepad slider open"). In `Hud::UpdateActions` (`0x28f150`),
     the engine checks `nativeIsSlideEnable() == 0` before honouring HUD Event 0
     from `sa_fire_button.graphml` (and likewise Event 71 for `run_button` at
     `0x28ec20`), so the Fire icon animated on touch and then discarded Event 0
     without shooting. Setting `nativeIsSlideEnable(0)` and holding a normal
     touch (`mode = 0`) at `(712,372)` makes both single shots and sustained
     automatic fire work natively across on-foot (`HUD1.array`) and turret
     (`hud_turret.array`) HUDs, while keeping ZL (`828,461`) independent so
     aiming down sights and shooting work simultaneously.
  2. **Crouch (A):** parsing `HUD1.array` and `MenuControl::Load` (`0x296468`)
     showed that `move_dead_zone` (child #28, `pos480 = 70,250`, size `140 + 150`
     -> resolved circular detect radius `81`, delegated to `Thumbstick_move`)
     is evaluated after `crouch` (child #26, `pos480 = 24,291`, resolved box
     `83x99`) in `MenuControl::CollideTouchPoint` (`0x298638`), where later
     children overwrite earlier hits. Previous points `(25,448)`, `(43,437)`,
     and `(60,466)` all lay inside radius 81 of `(70,250)` and dragged the left
     stick bottom-left. Moving crouch to `(10,472)` (`pos480 = 5,314`, distance
     `91.2 > 81`) hits `crouch` exclusively without ever moving the stick.
  3. Config v17 resets stale diagnostic/960x640 settings and turns per-frame
     `input_log` spam off by default.

* **Six ways to fire, one per press.** isPressKeyFire is written but the shoot
  code ignores it, so [controls] fire_native = 9 now walks the engine's other
  HUD entry points on successive presses of ZR -- Hud::PrepareShoot(),
  Hud::UpdateActionButton(id, state, 0), Hud::ActivateButtonByName("Fire",
  ..), Hud::UpdateControls(..) and the same by-name call on Fire2 -- logging
  [hud] fire strategy N of 6 each time. Whichever press fires names the entry
  to keep. A fixed number (0..5) pins one.

* **Fire, found in the engine instead of on the screen.** `Application::
  isPressKeyFire` is not a method: it is a **one-byte flag in the engine's
  `.bss`** (`0x62a7c4` in this build, next to `isPressKeyUpDown` at `0x62a7c5`
  and `isPressKey_C` at `0x62a7e8`). The shoot code reads it every frame, and
  the phone's fire button is what set it -- which is why no screen position ever
  worked: the port was pressing a button whose only job is to set this flag.
  `[controls] fire_native = 1` (the default) now writes it straight from ZR;
  `2` calls `Hud::PrepareShoot()` instead, `0` returns to pressing
  `fire_x` / `fire_y` on screen. The boot log prints the flag's address and the
  mode.

* **The shader rename had to stop at a word boundary.** The first version
  matched the prefix `texture` of `texture2D(` and `textureCube(` and renamed
  those built-ins too, which turned every draw into the pink wireframe fallback
  (`error: no function with name 'dkgl_tex2D'`). Only an identifier `texture`
  now, with a non-word character on both sides. The port also logs each
  `glGetShaderInfoLog` as `[gl] error N (context ...)`, and config version 14
  repairs the values the 960x640 experiment left behind (stick_x 137 -> 122 and
  the rest), which the log had been reporting as out of range.

* **dkgl 3D fixed: the engine shadows an ES 3 built-in.** Its fragment shaders
  declare `uniform sampler2D texture;` and then call `texture(texture, vCoord0)`.
  Mesa resolves the call to the built-in and compiles; uam, the compiler inside
  dkgl32, resolves the name to the sampler and fails with "no function with name
  'texture'" -- which left the 3D path drawing pink wireframe and recompiling
  the failing shader every frame. The port now wraps `glShaderSource` and
  renames only the *variable* (an identifier not followed by `(`) to `dkgl_tex`,
  so the call still reads the built-in. `[debug] gl_shader_log` dumps the
  rewritten source. The rename is harmless under Mesa.

* **deko3d build (dkgl32 v0.1.0).** ./package_dkgl.sh builds the same port on
  deko3d and packs it as a second SD zip; the NSO is 1.76 MB against Mesa's
  3.68 MB. It links, but the engine imports 38 GLES 1 fixed-function names
  dkgl32 does not implement (glMatrixMode, glVertexPointer, glTexEnvi, the light
  and fog calls ...); they resolve at load time rather than at link time, so
  what they do to the 2D path is what the package is for testing.
  	ools/check_dkgl.py prints the list, and Mesa stays the default.

* **Fire, still.** The Java layer transformed touch coordinates through
  Game.tx() / Game.ty() before handing them to the engine (both are
  piecewise maps with breakpoints at 190/380/770), so the engine's detect zones
  need not sit where the layout record says. [controls] fire_cycle therefore
  walks a 30-point grid -- the Fire record's own centre and its neighbours
  first, then the right side, the middle and the left -- and each press is a
  tap, since the button's state machine resolves a single shot on release.
  [sweep] fire point N at x,y in debug.log says which point was used; the
  [audio] play ... line right after it names the shot.

* **Everything of runtime v2.0.0 except the NRO output is wired up**
  ([docs/RUNTIME.md](RUNTIME.md)): SaltyNX gets the port's FPS and resolution
  for Status Monitor, the log reaches the SD card every five seconds during
  play, the C++ exception table is the runtime's new `dcr32.ld`, and
  `PORT_GL=dkgl` is available for when dkgl32 is published. `[debug]
  force_emulator` exposes v2's `dcr_set_emulator()` so an emulator-only bug can
  be reproduced on hardware. `./build.sh nro` is the one thing that does not
  work yet: devkitPro's `elf2nro` accepts AArch64 only, and switch-tools
  1.13.1 is the newest available.

* **android32 runtime updated to v2.0.0.** The vendored 
untime/ is that
  tag now. Nothing in the port had to change for the ExeFS build to keep
  working, but v2 brings a second way to ship: ./build.sh nro makes the port
  a 32-bit NRO that hbl32 (in sphaira) starts directly -- no launcher NRO and
  no xefs.nsp override, with + and - held for a second to close the game.
  It also adds an optional deko3d renderer (PORT_GL = dkgl), SaltyNX status
  output, the C++ exception table fix in dcr32.ld, and a log that reaches the
  SD card every five seconds during play.

* **960x640 is reverted.** Running the engine at 960 made it lay the menu and
  the briefing screens out for a stage the data does not hold -- they came out
  offset and squashed -- so ngine_width/height are back to 854x480, the size
  this build's layouts are authored for, and every control goes back to the
  matching coordinates (config version 13).
* **[debug] input_log** traces what the port actually sends: a [touch] line
  for every press, move and release with the pointer id, the point and the
  touchpad mode, and an [act] line for every Switch button with the point it
  presses. On by default in this build.

* **Why 960x640 did not take effect at first:** the migration converted the
  [controls] coordinates but not [display] engine_width/engine_height, so
  config.ini still said 854x480 and 
ativeResize kept handing the engine the
  old size. Both are migrated now (config version 12) and every control was
  re-measured off a screenshot: stick (150,504), fire (820,500), aim (932,615),
  sprint (598,615), crouch (67,621), weapon (896,29), grenade (869,157).
* **Fire: [controls] fire_entry picks the native.** The bullet button reacts to
  a screen press but never shoots, so the press can now be sent through
  Game_nativeTouchPad* instead of Game_nativeTouch*; the start-up log says
  which one is in use.

* **The engine runs at 960x640 now**, and the GPU scales that to the 1280x720
  window. GameRenderer.nativeResize is what the Java layer used to tell the
  engine its surface size; the port calls it with ngine_width/height from
  config, so setting 960x640 makes the engine adopt the 960-wide layout family
  -- the 480x320 design scaled by exactly 2.0 on both axes, instead of the
  854-wide family's 1.779 x 1.500 stretch. Every HUD control keeps its
  proportions, and the touch coordinates follow the same conversion.
  [display] letterbox fills the window by default; true keeps the 3:2
  proportions with bars instead, at the cost of the picture not filling.

* **Touch pointer ids are allocated like Android's.** Each action had a fixed
  id (fire 10, aim 11, sprint 12 ...) and the engine keys its touch slots off
  that id, while a real MotionEvent numbers fingers from 0. Those touches were
  ignored, and the ones that landed were read against another control. Ids now
  come from the lowest free slot and are released on lift.
* **Fire and aim are two different buttons**, and both were being pressed on
  one point: the bullet-marked button on the right is fire (engine 729,375),
  the ring of arrows around a dot at the bottom right is aim (828,461). Fire
  had been aimed because the aim hold swallowed the tap.
* **Crouch** moved to the HUD layout file's own crouch record, converted from
  its 480x320 space to this screen: engine 43,437.
* **`[debug] touch_probe`** for calibration: with it on, a touch is logged as
  `[probe] touch at engine X,Y` and sent nowhere, so a control's real pixel can
  be read off debug.log instead of guessed.
* The bottom button (B) is untouched: it works.
## 1.0.1 — 2026-12-08

* **Touch pointer ids are allocated like Android's.** The port gave each
  action a fixed id (fire 10, aim 11, sprint 12 ...). The engine keys its
  touch slots off the pointer id and a real MotionEvent numbers fingers from
  0, so those touches were ignored -- and the ones that did land were read
  against another control (pressing B nudged the movement stick instead of
  sprinting). Ids now come from the lowest free slot and are given back on
  lift, so a held button and a moving stick get 0 and 1 exactly as two fingers
  would.
* **Fire.** The big control at the bottom right is the fire button -- the same
  one that scopes when held -- and the port had been tapping an empty part of
  the play area. Fire is a tap on that control now, repeated while ZR is held;
  ZL holds it to aim. The crosshair is only the view.
* **Crouch.** A four-frame tap was too short for the engine to see as a press;
  A holds the bottom-left control now.
* The other bottom buttons (sprint, scope) are unchanged.

## 1.0.0 — 2026-12-07

First release. The port runs the Xperia Play build end to end on hardware:
boot, menus, gameplay at 60 fps, textures, the logo video, sound, and every
control mapped onto the game's own on-screen HUD.

## 0.0.1 — 2026-12-07

* **Black screen on the first hardware run.** The port's `glViewport` /
  `glScissor` wrappers looked their "real" entry point up with
  `dcr_gl_lookup()`, which answers with the *wrapper* (that is what
  `port_gl_wrap` is for), so the first viewport the engine's GLES2 driver set
  called itself until the stack died. The real pointers are now captured in
  `port_gl_wrap` and every wrapper refuses to call itself; the same hardening
  covers `glBindFramebuffer`, `glGetString` and `glCompressedTexImage2D`.
* `Game.db()` / `Game.dc()` — the device id the licence check hashes through
  `GLUtils.Device.a()` — now answer a fixed, phone-shaped id. Before, the
  method was unhandled, the engine got a NULL array and threw
  `ArrayIndexOutOfBoundsException` from `GetByteArrayRegion`.
* **Touch input did nothing.** `Game.nativeTouchPressed/Moved/Released` take
  `(x, y, pointerId)` — Java's `onTouchEvent` builds them as `(tx(x), ty(y),
  getPointerId())` — but the port sent `(id, x, y)`, so every touch landed on
  a point near the top-left corner with a huge id. The touch panel and both
  touchpads now send `(x, y, id)`, scaled from the window to the engine's
  854x480.
* **One ATC upload failed with GL_INVALID_ENUM.** The engine allocates some
  compressed textures with a NULL data pointer (then fills them with
  `glCompressedTexSubImage2D`); Mesa refuses that for the ATC format and the
  texture stays unallocated. A NULL-data ATC allocation now uploads a zeroed
  RGBA image, and `glCompressedTexSubImage2D` is wrapped too: the 4x4 blocks
  the rectangle touches are decoded and the sub-rectangle is uploaded as
  RGBA. (The green rectangle on the "press any key" screen is the texture
  this left unallocated; it should be gone or black now.) `glGetString`, `glViewport` and `glBindFramebuffer`
  written to `debug.log` for the next bring-up round.
