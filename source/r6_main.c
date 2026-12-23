/* r6_main.c -- Rainbow Six: Shadow Vanguard (Xperia Play, 1.1.6) on the
 * android32/dcr32 runtime: from the player's APK to the engine's frame loop.
 *
 * What the game's own Java layer does, read out of classes.dex
 * (Game.<clinit>, GameRenderer.onSurfaceCreated / onSurfaceChanged /
 * onDrawFrame / onKeyDown):
 *
 *   Game.<clinit>                 System.loadLibrary("rainbowsix")
 *                                 System.loadLibrary("StormGLOFT")
 *                                 -> the engine's constructors
 *   GameRenderer.onSurfaceCreated GameRenderer.nativeInit()        (caches env)
 *                                 GLResLoader.init()   -> nativeInit()
 *                                 GLMediaPlayer.init() -> nativeGetTotalSounds()
 *                                                         nativeGetTotalSoundsOfSameInstance()
 *                                                         init(w, h) -> nativeInit()
 *                                 Game.nativeInit()
 *                                 GameRenderer.nativeStart(1, w, h, Game.d)
 *                                                         -> appInit(w, h, lang)
 *   GameRenderer.onSurfaceChanged GameRenderer.nativeResize(w, h)
 *   GameRenderer.onDrawFrame      GameRenderer.nativeRender()      one frame
 *                                 (nativePause/nativeResume around it when the
 *                                  Java side asks)
 *   Game.onTouchEvent             Game.nativeTouchPressed/Moved/Released
 *   Game.onKeyDown / onKeyUp      Game.nativeSetOnKeyDown/Up(keyCode)
 *
 * The engine links no EGL: on Android the activity's GameGLSurfaceView gave
 * it a current OpenGL ES 2 context. The port makes that context itself
 * (r6_gl.c) before any of the above, runs the engine's constructors, answers
 * its JNI_OnLoad, and then calls the same natives in the same order.
 *
 * libStormGLOFT.so is Gameloft's injected texture overlay (it hooks the
 * engine's glCompressedTexImage2D to decode ATC blocks). The port does not
 * load it: r6_atc.c decodes the same blocks in the port's GL layer, which is
 * the approach nova2_nx took for the same overlay.
 *
 * The engine's data is opened relative to gameloft/games/GloftR6HP (it
 * chdir()s there), which is exactly where the Xperia Play SD data lives.
 * MIT.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <switch.h>

#include "dcr_boost.h"
#include "dcr_path.h"
#include "dcr_setup.h"
#include "error.h"
#include "jni.h"
#include "port_config.h"
#include "r6.h"
#include "rt_applet.h"
#include "rt_apkfind.h"
#include "rt_boot.h"
#include "rt_cfg.h"
#include "rt_pad.h"
#include "rt_window.h"
#include "so_util.h"
#include "util.h"

so_module g_r6_mod;
const char *g_r6_data_dir;
int g_r6_frame_no;
int g_r6_engine_ready;

JObj *g_r6_cls_game;
JObj *g_r6_cls_renderer;
JObj *g_r6_cls_view;
JObj *g_r6_cls_media;
JObj *g_r6_cls_res;
JObj *g_r6_cls_device;

static const char *const k_libs[] = {R6_LIB};

/* Nothing to make out of the APK: the engine's data set is the 754 MB the
 * player copies to the SD card, and the audio is read out of its audio.zip at
 * play time (r6_audio.c). The plan is only the engine library. */
const RtSetupPlan port_setup_plan = {
    .libs = k_libs,
    .nlibs = 1,
    .libs_what = "Unpacking the game's engine",
    .apk_requirement = "Rainbow Six: Shadow Vanguard for armeabi-v7a (Xperia Play)",
    .libs_p0 = 0,
    .libs_p1 = 900,
    .classes_p0 = 900,
    .classes_p1 = 1000,
    .steps = NULL,
    .nsteps = 0,
};

const char *port_apk_help(void) {
  return "Copy the game's APK (the Xperia Play 1.1.6 build) to\n"
         "/switch/" PORT_NAME "/ (any name; it must contain\n"
         "lib/armeabi-v7a/" R6_LIB "), and the game's data to\n"
         "/switch/" PORT_NAME "/gameloft/games/GloftR6HP/\n"
         "(data/Constants.bin, data/Res.array, data/2d.zip, data/3d.zip,\n"
         " data/3d_tga.zip, data/texts.zip, data/audio.zip, ...).";
}

int port_after_apk_find(void) { return 0; }

static int has_file(const char *dir, const char *name) {
  char path[DCR_PATH_MAX];
  snprintf(path, sizeof path, "%s/%s/%s", dcr_game_root(), dir, name);
  return rt_file_size(path) > 0;
}

/* The Android data folder: <root>/gameloft/games/GloftR6HP. The engine reads
 * it relative to its own chdir() and the runtime maps the absolute form, so
 * the name has to stay this one. */
static void pick_data_dir(void) {
  static const char *const dirs[] = {
      "gameloft/games/GloftR6HP",
      "gameloft/games/gloftr6hp",
      "GloftR6HP",
  };
  for (unsigned i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
    if (has_file(dirs[i], "data/Res.array") && has_file(dirs[i], "data/3d_tga.zip") &&
        has_file(dirs[i], "data/audio.zip")) {
      g_r6_data_dir = dirs[i];
      debugPrintf("[r6] data: %s\n", g_r6_data_dir);
      r6_audio_set_data_dir(g_r6_data_dir);
      return;
    }
  }
  fatal_error("The game's data is missing or incomplete. It needs at least\n"
              "data/Res.array, data/3d_tga.zip and data/audio.zip under\n"
              "  %s/gameloft/games/GloftR6HP/\n\n%s",
              dcr_game_root(), port_apk_help());
}

/* --------------------------------------------------------------- paths
 * The engine's CFileSystem asks for "sdcard/gameloft/games/GloftR6HP/..."
 * with the working directory already inside that folder, and for the archive
 * prefix in a couple of shapes. The runtime's rules turn the absolute forms
 * into <root>/gameloft/..., but a relative one that carries the whole
 * "sdcard/gameloft/..." prefix lands under the folder again. Rewrite those --
 * and only when the rewrite is a file that exists, so a legitimate path is
 * never changed. */
static int g_path_fixups;

const char *port_path_fixup(const char *real, char *out, size_t cap) {
  if (!real || !out || !cap)
    return real;
  const char *root = dcr_game_root();
  const size_t rl = strlen(root);
  static const char *const stamps[] = {"/sdcard/gameloft/", "/storage/emulated/0/gameloft/",
                                       "/mnt/sdcard/gameloft/"};
  for (unsigned i = 0; i < sizeof stamps / sizeof stamps[0]; i++) {
    const char *hit = strstr(real, stamps[i]);
    if (hit) {
      char cand[DCR_PATH_MAX];
      snprintf(cand, sizeof cand, "%s/gameloft/%s", root, hit + strlen(stamps[i]));
      if (rt_file_size(cand) > 0) {
        if (g_path_fixups < 24) {
          g_path_fixups++;
          debugPrintf("[path] fixup %s -> %s\n", real, cand);
        }
        snprintf(out, cap, "%s", cand);
        return out;
      }
    }
  }
  /* "<cwd>/sdcard/<x>" (a relative "sdcard/..."): try <root>/<x>. */
  if (!strncmp(real, root, rl)) {
    const char *p = strstr(real + rl, "/sdcard/");
    if (p) {
      char cand[DCR_PATH_MAX];
      snprintf(cand, sizeof cand, "%s/%s", root, p + 8);
      if (rt_file_size(cand) > 0) {
        if (g_path_fixups < 24) {
          g_path_fixups++;
          debugPrintf("[path] fixup %s -> %s\n", real, cand);
        }
        snprintf(out, cap, "%s", cand);
        return out;
      }
    }
  }
  /* "//data/..." from a "/" cwd: <data dir>/... */
  if (real[0] == '/' && real[1] == '/' && g_r6_data_dir) {
    char cand[DCR_PATH_MAX];
    snprintf(cand, sizeof cand, "%s/%s/%s", root, g_r6_data_dir, real[3] ? real + 2 : "");
    if (rt_file_size(cand) > 0) {
      snprintf(out, cap, "%s", cand);
      return out;
    }
  }
  return real;
}

/* ------------------------------------------------------------- the engine */
typedef void (*fn_env_cls)(void *, void *);
typedef void (*fn_start)(void *, void *, int, int, int, int);
typedef void (*fn_resize)(void *, void *, int, int);
typedef void (*fn_keyset)(void *, void *, int);
typedef void (*fn_touch)(void *, void *, int, int, int);

static fn_env_cls f_render, f_pause, f_resume, f_destroy;
static fn_resize f_resize;

static void *lookup(const char *name) {
  char sym[192];
  snprintf(sym, sizeof sym, "%s%s", R6_PFX, name);
  return (void *)so_try_find_addr_rx(&g_r6_mod, sym);
}

static void *need(const char *name) {
  void *p = lookup(name);
  if (!p)
    fatal_error("%s has no %s: not a Rainbow Six 1.1.6 engine build?", R6_LIB, name);
  return p;
}

/* The engine's static initialisers run before JNI_OnLoad on Android: the
 * dynamic linker runs them at System.loadLibrary, and the JVM calls
 * JNI_OnLoad afterwards. VoxSetJavaVM / NVThreadInit in it are what make the
 * engine's own threads able to attach. */
static void run_jni_onload(void) {
  void *onload = (void *)so_try_find_addr_rx(&g_r6_mod, "JNI_OnLoad");
  if (!onload) {
    debugPrintf("[r6] no JNI_OnLoad (fine: the natives are called directly)\n");
    return;
  }
  int (*fn)(void *) = (int (*)(void *))onload;
  int v = fn(g_jni_vm);
  debugPrintf("[r6] JNI_OnLoad -> 0x%x (%s)\n", (unsigned)v,
              v == JNI_VERSION_1_6 ? "JNI 1.6" : "other version");
}

int port_load(const char *apk) {
  dcr_setup_from_apk(apk);

  char path[DCR_PATH_MAX];
  rt_root_path(path, sizeof path, R6_LIB);
  if (so_load(&g_r6_mod, path, NULL, PORT_SO_REGION_BYTES) != 0)
    fatal_error("Could not load %s.", path);
  so_relocate(&g_r6_mod);
  int missing = so_resolve(&g_r6_mod, NULL, 0, 1);
  if (missing > 0)
    debugPrintf("[r6] WARNING: %d unresolved imports (see the lines above)\n", missing);
  so_fix_kuser_helpers(&g_r6_mod);
  so_map_writable(&g_r6_mod);
  so_finalize(&g_r6_mod);

  unsigned long size = (unsigned long)rt_file_size(path);
  debugPrintf("[r6] %s (%lu bytes) mapped at %p\n", R6_LIB, size, g_r6_mod.load_virtbase);
  if (size != R6_LIB_SIZE)
    debugPrintf("[r6] WARNING: expected %lu bytes (Xperia Play 1.1.6); this may be another build\n",
                (unsigned long)R6_LIB_SIZE);

  pick_data_dir();

  /* The engine opens "data/Res.array" and the archive names relative to its
   * own Android working directory, which it sets with chdir() itself -- but
   * only once appInit runs. If anything of its static initialisers (or a
   * first frame) reads a file before that, the runtime resolves the relative
   * path through the guest cwd; point it at the phone's folder now, so both
   * orders find the data. The engine's own chdir(), if it happens, replaces
   * this with the same path. */
  {
    extern int b_chdir(const char *path);
    char phone_path[192];
    snprintf(phone_path, sizeof phone_path, "/sdcard/%s", g_r6_data_dir);
    if (b_chdir(phone_path) != 0)
      debugPrintf("[r6] WARNING: could not set the guest cwd to %s\n", phone_path);
    else
      debugPrintf("[r6] guest cwd: %s\n", phone_path);
  }
  return 0;
}

void port_run(void) {
  /* v2 test aid: run the emulator-only paths on hardware, so what an emulator
   * does (no service pause, different timing) can be reproduced here. */
  if (g_r6_cfg.force_emulator) {
    dcr_set_emulator();
    debugPrintf("[r6] emulator paths forced by [debug] force_emulator\n");
  }
  jni_init();
  g_jni_log = g_r6_cfg.log_jni;

  /* The classes the engine's natives belong to. It never calls FindClass; it
   * caches method ids from the jclass it is handed, so these objects are what
   * every GetStaticMethodID below resolves against. */
  static const char *const pkg = "com/gameloft/android/ANMP/GloftR6HP/";
  char cls[192];
  snprintf(cls, sizeof cls, "%sGame", pkg);
  g_r6_cls_game = jni_class(cls)->obj;
  snprintf(cls, sizeof cls, "%sGameRenderer", pkg);
  g_r6_cls_renderer = jni_class(cls)->obj;
  snprintf(cls, sizeof cls, "%sGameGLSurfaceView", pkg);
  g_r6_cls_view = jni_class(cls)->obj;
  snprintf(cls, sizeof cls, "%sGLMediaPlayer", pkg);
  g_r6_cls_media = jni_class(cls)->obj;
  snprintf(cls, sizeof cls, "%sGLResLoader", pkg);
  g_r6_cls_res = jni_class(cls)->obj;
  snprintf(cls, sizeof cls, "%sGLUtils$Device", pkg);
  g_r6_cls_device = jni_class(cls)->obj;
  if (!g_r6_cls_game || !g_r6_cls_renderer || !g_r6_cls_view || !g_r6_cls_media ||
      !g_r6_cls_res || !g_r6_cls_device)
    fatal_error("The game's JNI classes could not be created.");
  debugPrintf("[r6] JNI classes ready\n");

  debugPrintf("[r6] running the engine's constructors\n");
  so_execute_init_array(&g_r6_mod);
  debugPrintf("[r6] constructors done\n");
  run_jni_onload();

  /* Java creates the GL context before onSurfaceCreated, and the engine's
   * nativeStart() issues GL calls through it. */
  if (r6_gl_init() != 0)
    fatal_error("The graphics could not start:\n%s\n\n(debug.log has the EGL details.)",
                r6_gl_error());
  r6_gl_set_interval(g_r6_cfg.swap_interval);

  /* The Gameloft logo, where the phone's Java played it: before the engine's
   * first entry point. Any button or a touch skips it; without LOGO.mjpeg the
   * engine starts straight away. */
  r6_intro_play();
  r6_gl_set_interval(g_r6_cfg.swap_interval);

  r6_audio_init();
  r6_input_init();

  fn_env_cls renderer_init = (fn_env_cls)need("GameRenderer_nativeInit");
  fn_env_cls res_init = (fn_env_cls)need("GLResLoader_nativeInit");
  fn_env_cls media_init = (fn_env_cls)need("GLMediaPlayer_nativeInit");
  fn_env_cls game_init = (fn_env_cls)need("Game_nativeInit");
  fn_start start = (fn_start)need("GameRenderer_nativeStart");
  f_render = (fn_env_cls)need("GameRenderer_nativeRender");
  f_resize = (fn_resize)lookup("GameRenderer_nativeResize");
  f_pause = (fn_env_cls)lookup("GameGLSurfaceView_nativePause");
  f_resume = (fn_env_cls)lookup("GameGLSurfaceView_nativeResume");
  f_destroy = (fn_env_cls)lookup("GameRenderer_nativeDestroy");

  /* What Java's Game.getGPUInfo() answers before appInit runs: the value
   * picks the engine's shader path (customizeSoure). */
  debugPrintf("[r6] GPU profile %d, language %d\n", g_r6_cfg.gpu_type, g_r6_cfg.language);

  renderer_init(g_jni_env, g_r6_cls_renderer);
  debugPrintf("[r6] GameRenderer.nativeInit done (env cached)\n");
  res_init(g_jni_env, g_r6_cls_res);
  debugPrintf("[r6] GLResLoader.nativeInit done\n");
  media_init(g_jni_env, g_r6_cls_media);
  debugPrintf("[r6] GLMediaPlayer.nativeInit done\n");
  game_init(g_jni_env, g_r6_cls_game);
  debugPrintf("[r6] Game.nativeInit done\n");

  /* The device state: Xperia Play with its gamepad slider CLOSED
   * (nativeIsSlideEnable = 0), so the engine runs its pure on-screen HUD
   * touch controls. Leaving slide_en at 1 caused Hud::UpdateActions to
   * discard Event 0 (the on-screen Fire button) and Event 71 (run_button). */
  {
    fn_keyset slide_en = (fn_keyset)lookup("Game_nativeIsSlideEnable");
    fn_keyset slide_ch = (fn_keyset)lookup("Game_nativeIsSlideChange");
    fn_keyset pad = (fn_keyset)lookup("Game_nativeIsTouchPad");
    fn_keyset lpad = (fn_keyset)lookup("Game_nativeIsLeftTouchPad");
    fn_keyset rpad = (fn_keyset)lookup("Game_nativeIsRightTouchPad");
    /* Every event the port sends from here on is an ordinary screen touch
     * (what the phone's Java forwarded for its on-screen HUD); r6_input.c
     * keeps these set that way. */
    if (slide_en) slide_en(g_jni_env, g_r6_cls_game, 0);
    if (slide_ch) slide_ch(g_jni_env, g_r6_cls_game, 0);
    if (pad) pad(g_jni_env, g_r6_cls_game, 0);
    if (lpad) lpad(g_jni_env, g_r6_cls_game, -1);
    if (rpad) rpad(g_jni_env, g_r6_cls_game, -1);
    debugPrintf("[r6] device: screen touches only (slide closed, on-screen HUD enabled)\n");
  }

  debugPrintf("[r6] GameRenderer.nativeStart(1, %d, %d, %d)\n", g_r6_cfg.engine_w,
              g_r6_cfg.engine_h, g_r6_cfg.language);
  start(g_jni_env, g_r6_cls_renderer, 1, g_r6_cfg.engine_w, g_r6_cfg.engine_h,
        g_r6_cfg.language);
  debugPrintf("[r6] engine started\n");

  if (f_resize) {
    f_resize(g_jni_env, g_r6_cls_renderer, g_r6_cfg.engine_w, g_r6_cfg.engine_h);
    debugPrintf("[r6] nativeResize(%dx%d)\n", g_r6_cfg.engine_w, g_r6_cfg.engine_h);
  }
  if (f_resume)
    f_resume(g_jni_env, g_r6_cls_view);

  uint64_t frame = 0;
  while (!rt_exit_requested() && appletMainLoop()) {
    rt_applet_poll();
    if (!rt_focused()) {
      svcSleepThread(50000000LL);
      continue;
    }
    dcr_boost_frame_begin();
    r6_input_poll();
    f_render(g_jni_env, g_r6_cls_renderer);
    r6_gl_swap();
    r6_audio_frame();
    g_r6_frame_no = (int)++frame;
    dcr_boost_frame_end(frame);
    if (frame <= 3)
      debugPrintf("[r6] frame %llu presented\n", (unsigned long long)frame);
    static u64 hb_last;
    static u64 hb_frames;
    u64 now = armGetSystemTick();
    if (!hb_last) {
      hb_last = now;
      hb_frames = frame;
    } else if (armTicksToNs(now - hb_last) >= 10000000000ull) {
      double secs = (double)armTicksToNs(now - hb_last) / 1e9;
      debugPrintf("[r6] %llu frames, %.1f fps\n", (unsigned long long)frame,
                  secs > 0.0 ? (double)(frame - hb_frames) / secs : 0.0);
      hb_last = now;
      hb_frames = frame;
    }
  }
  debugPrintf("[r6] exit after %llu frames\n", (unsigned long long)frame);
  r6_audio_shutdown();
  r6_input_shutdown();
  rt_applet_stop();
  log_flush_ring();
}

void port_focus_lost(void) {
  if (f_pause && g_r6_cls_view)
    f_pause(g_jni_env, g_r6_cls_view);
}

void port_focus_gaining(void) {}

void port_focus_gained(void) {
  if (f_resume && g_r6_cls_view)
    f_resume(g_jni_env, g_r6_cls_view);
}

void r6_request_exit(void) { rt_request_exit(); }
