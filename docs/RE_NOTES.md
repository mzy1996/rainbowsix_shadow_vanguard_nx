# Reverse-engineering notes — Rainbow Six: Shadow Vanguard (Xperia Play)

Everything here was read out of the APK and its engine library; no hardware
run is behind it yet. Addresses are file offsets / virtual addresses into
`lib/armeabi-v7a/librainbowsix.so` (6466208 bytes, ELF32 ARM, SONAME
`libgame.so`, GCC 4.4.3, not stripped — 23912 dynamic symbols).

## The APK

`Rainbow Six [1.1.6].apk` — package `com.gameloft.android.ANMP.GloftR6HP`,
version 1.1.6, the Sony Ericsson Xperia Play release (`res/raw/infoversion.txt`
= 1.1.6; `res/raw/data.txt` names
`.../RainbowSix_Sony_Ericsson_Xperia_Play_R800i_Ver205_ATC.zip`).

| entry | |
|---|---|
| `lib/armeabi-v7a/librainbowsix.so` | 6466208 bytes — the engine (SONAME `libgame.so`) |
| `lib/armeabi-v7a/libStormGLOFT.so` | 809680 bytes — Gameloft's texture overlay (ATC/PVRTC/S3TC/ETC decoders) |
| `classes.dex` | 125 classes; the Java layer the engine talks to |
| `assets/data.save`, `assets/testasset.txt` | the only assets (the game data is on the SD card) |
| `res/raw/raw_000.ogg`, `res/raw/sound_0000.ogg` | the two `getSoundRaw` resources |

The Java layer loads both libraries, in this order:

```
System.loadLibrary("rainbowsix");   // librainbowsix.so
System.loadLibrary("StormGLOFT");   // the overlay hooks the engine's GL imports
```

## The Java side (classes.dex)

`GameRenderer.onSurfaceCreated` is the boot sequence, in order:

```
GameRenderer.nativeInit()                 // caches the JNIEnv
GLResLoader.init()  -> nativeInit()
GLMediaPlayer.init() -> nativeGetTotalSounds()      (= 635)
                        nativeGetTotalSoundsOfSameInstance() (= 2)
                        init(w, h) -> nativeInit()
Game.nativeInit()                         // caches ~20 static method ids
GameRenderer.nativeStart(1, w, h, Game.d) // -> appInit(w, h, lang)
```

`Game.d` is `Game.getLanguage(manufacturer, model)` (0 en … 7 zh), and
`appInit(854, 480, lang)` stores the first two as the `dimension2d` handed to
`glitch::createDevice`, so the engine believes it renders at 854x480.

Per frame: `GameRenderer.nativeRender()` (`appRender`), with
`GameGLSurfaceView.nativePause()` / `nativeResume()` around it (they set a flag
and call `appPause`).

`GameRenderer.nativeResize(w, h)` is `bx lr` in this build (a no-op);
`onSurfaceChanged` does the `glViewport` itself on the phone.

`onDrawFrame` first calls `MyVideoView.isVideoCompleted()` and, when not
completed, starts the `MyVideoView` activity with the Gameloft logo
(`data/video/LOGO_Gameloft_320x480.mp4`) and finishes the game activity. The
port does not recreate that detour: the engine's own first frame comes up
instead (see KNOWN_ISSUES in the README).

## The natives (all `Java_com_gameloft_android_ANMP_GloftR6HP_*`)

`Game`: `nativeInit`, `nativeEnd`, `nativeSetOnKeyDown/Up(I)`,
`nativeTouchPressed/Moved/Released(III)`, `nativeTouchPadPressed/Moved/Released(III)`,
`nativeOnTouchGame(IIII)`, `nativeIsTouchPad(I)`, `nativeIsLeftTouchPad(I)`,
`nativeIsRightTouchPad(I)`, `nativeIsSlideEnable(I)`, `nativeIsSlideChange(I)`,
`nativeAccelerometer(FFF)`, `nativeGyro(FFF)`, `nativeOrientation(FFF)`,
`nativeCanInterrupt()I`.

`GameRenderer`: `nativeInit`, `nativeStart(IIII)`, `nativeResize(II)`,
`nativeRender`, `nativeDestroy`, `onKeyboardFinish`.

`GLMediaPlayer`: `nativeInit`, `nativeGetTotalSounds()I`,
`nativeGetTotalSoundsOfSameInstance()I`, `nativeSetStopOnMusic(I)`.

`GLResLoader`: `nativeInit`. `GLUtils$Device`: `nativeInit` (empty).
`GLiveMain`: `nativeInit`.

The `nativeIs*` functions are **setters** despite the name: they store their
argument into a global (verified in the disassembly at 0x273064–0x2730c4).
Java calls them from `onTouchEvent`/`onConfigurationChanged` to tell the engine
whether the device has touchpads and how the slider sits.

## The method ids the engine caches

`GLResLoader_nativeInit` (0x272744) does `NewGlobalRef` then 7
`GetStaticMethodID`; `Game_nativeInit` (0x272c15) does about twenty;
`GLMediaPlayer_nativeInit` (0x273661) the audio set. The names sit in a string
table at 0x56ae90:

```
GLResLoader:    getKeyboardText ()[B, setKeyboard (ILjava/lang/String;I)V,
                isKeyboardRequired ()I, swapEGLBuffers ()V,
                getResourceFull (Ljava/lang/String;)[B / (I)[B,
                getResourceBytes (Ljava/lang/String;II)[B,
                getResourceLength (Ljava/lang/String;)I,
                getSoundRaw (I)[B, getResourceLengthSoundRaw (I)I

GLMediaPlayer:  isLoaded, unload, registerSoundFile (ILjava/lang/String;I)V,
                play (IFI)I / (IFIF)I, pauseAll, resumeAll, stop,
                setVolume (FI)V, getVolume (I)F, setMasterVolume,
                getMasterVolume, stopAll, onRecoverAudio, recoverAudio, reinit,
                isRecoveringAudio, isPlaying, isEmitterPlaying,
                setEmitterVolume (IIF)V, setEmitterPitch (IIF)V,
                setEmitterParams (IIFF)V, stopEmitter, pauseEmitter,
                resumeEmitter, getEmitter, loadSoundGroup (IZ)V, swapPool,
                swapAllPools, setSwapTimer

Game:           sendAppToBackground, openBrowser, IsWifiEnabled,
                GetPhoneLanguage, GetManufacturer, GetModel, launchGetGames,
                launchGLLive (I)V, notifyTrophy, launchIGP (I)V,
                SetReorientation, ShowSpinner, DismissSpinner, isMoveMC,
                getMoveCamera_X/Y/Flexible_X/Y, getGPUInfo,
                SetDeviceMute, setProcessPositionEvents (Z)V, getHostName,
                getUserAgent, IsWifiEnable
```

The engine asks for them with `GetStaticMethodID(env, class, name, sig)` on
the `jclass` its native was handed — the port's JNI table answers by name.

## `getGPUInfo` and `customizeSoure`

`appInit` calls `getGPUType()` (0x2734e4), which calls the Java static
`Game.getGPUInfo()`; the Java side answers 0..3 from a device database parsed
out of an XML resource. `customizeSoure(type)` (0x274844) flips two booleans
when the answer is 2 (the Adreno class), which is almost certainly the
ES 2 shader path — the engine imports `glCreateProgram`/`glUniform*` and ships
76 `.glsl` files in its data. The port answers 2 by default
(`[game] gpu_profile`).

## Data layout

The engine gives its Java side `/sdcard/gameloft/games/GloftR6HP` (string at
0x56b658) and reads relative to a working directory it sets itself
(`chdir`, imported). The archives it opens by name:

```
data/Res.array          data/2d.zip        data/texts.zip
data/3d_tga.zip         data/audio.zip     (absolute: .../GloftR6HP/data/audio.zip)
data/Constants.bin      data/*.array, data/pack3D.info, data/3d/, data/2d/, ...
```

`CFileSystem::open` (strings at 0x585d00..0x585d44) builds a `tmpPath` from
`sdcard/` + the path and logs it, so both relative and absolute shapes appear
at run time; `r6_main.c`'s `port_path_fixup` rewrites the doubled ones.

The SD folder in this workspace is already laid out exactly as the engine
expects (`gameloft/games/GloftR6HP/`), which is also what the runtime's
`RT_PATH_SD_SUBDIRS "gameloft"` maps.

## Textures: ATC

The data set is the ATC profile (the URL in `res/raw/data.txt` says so).
`libStormGLOFT.so` is the overlay that made this work on the phone: it hooks
`glCompressedTexImage2D` and decodes ATC/PVRTC/S3TC/ETC. The port does not
load it — `r6_gl.c` advertises `GL_AMD_compressed_ATC_texture` in
`glGetString(GL_EXTENSIONS)` and decodes the blocks itself (`r6_atc.c`, the
same decoder nova2_nx validated against the game's own font atlas; the alpha
block comes first in the RGBA variants).

## Audio

`GLMediaPlayer.registerSoundFile(id, "name.wav", type)` — the Java layer
rewrites `.wav` to `.ogg` and reads
`/sdcard/gameloft/games/GloftR6HP/sounds/<name>`. The Xperia Play data set
instead ships `data/audio.zip`: 1668 **WAV** files with exactly those names
(`sfx_e_hk45_shot.wav`, …), so the port reads the zip, decodes WAV or Ogg and
mixes it on audout. `nativeGetTotalSounds()` = 635 is the size of the engine's
sound-id table.

## Input

`notifyKeyPressed` (0x275320) compares the key code against exactly:
19/20/21/22 (D-pad), 102 (`BUTTON_L1`), 103 (`BUTTON_R1`), 225, 4 (`BACK`),
82 (`MENU`), 80. Java's `onKeyDown` forwards the Android key code (mapping
scan code 305 to 225, and dropping 24/25/27). The Xperia Play's sticks are the
two **touchpads**; `onTouchEvent` marks the device with the `nativeIs*`
setters and sends ordinary touch events. The port sends key codes for the
buttons and touchpad press/move/release for the sticks (centres in
`r6_input.c`).

## Open questions (for the first hardware run)

1. **GL context version.** The port makes an ES 2 context. If the engine's
   `customizeSoure` path turns out to be the fixed-function one, the log's
   first `[gl]` errors will say so; `[display] gpu_profile` switches it.
2. **Viewport.** The engine is told 854x480 and the port scales
   `glViewport`/`glScissor` on framebuffer 0 by 1.5 to fill 1280x720. If the
   HUD ends up misplaced, `[display] engine_width/height` can be set to
   1280x720 instead (the engine then lays out at the window size).
3. **Touchpad coordinates.** The two pad centres (`r6_input.c`) are a guess at
   where the phone's nubs project onto the screen; two constants to tune.
4. **Sound names.** `registerSoundFile` may pass names with or without an
   extension; the zip lookup tries both, and logs the ids it cannot find.
5. **The intro video.** The Java layer detours through `MyVideoView` before
   the engine starts; the port goes straight to the engine. If the engine
   waits for `isVideoCompleted`, the first frame will show it.
6. **The licence check.** `Game_nativeInit` ends with
   `ALicenseCheck_SetRMS_PATH("/data/data/…")` and
   `ALicenseCheck_InitLicense(env, class)`; on the phone it reads the RMS and
   asks the Java side for device data. The port answers the device methods
   it knows (`GetManufacturer` = Sony Ericsson, `GetModel` = R800i) and writes
   under `<root>/data/`; if the check refuses, its message will be in the log
   before the first frame.


## Layouts and the resolution the engine believes it has

glViewport(0,0,854,480) on the first frame is the engine's own idea of its
screen, and nothing in the APK changes it. data/Res.array carries two menu
layouts and the engine picks between them by that width:

| resource key | file | SWF stage | screen it is for |
|---|---|---|---|
| hud_854_swf | data/android/menu/hud_854.swf | 569x320 | 854x480, scaled x1.5 |
| hud960_swf | data/android/menu/HUD960.swf | 480x320 | 960x640, scaled x2.0 |
| mainmenu_854_swf | data/android/menu/mainmenu_854.swf | 569x320 | as above |
| mainmenu960_swf | data/android/menu/mainmenu960.swf | 480x320 | as above |

data/menus/flash/ holds two more alternates (533x320 and 540x320) that the
table does not name. The in-game HUD is not a SWF: HUD1.array is authored in
**480x320** and the engine stretches it to the screen on each axis separately,
so on 854x480 it is scaled by 1.779 in x and 1.500 in y -- which is why every
HUD circle looks slightly wide, on the phone as well.

	ools/check_layouts.py reports which of those files a data set has, with the
stage size read out of each SWF; 	ools/check_data.py walks the whole resource
table (6929 entries) and resolves each path as a loose file or as an entry in
2d.zip / 3d.zip / 3d_tga.zip / 	exts.zip / udio.zip, which is the
check worth running after a base APK is swapped.
