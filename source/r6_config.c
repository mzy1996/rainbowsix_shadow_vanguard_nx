/* r6_config.c -- config.ini for the Rainbow Six port. MIT. */
#include <stdio.h>
#include <string.h>

#include <switch.h>

#include "r6.h"
#include "rt_cfg.h"
#include "rt_settings.h"
#include "util.h"

R6Config g_r6_cfg = {
    .fps60 = 1,
    .engine_w = 854,
    .engine_h = 480,
    .language = 0,
    .gpu_type = 2,
    .scale_mode = 0,
    .log_jni = 0,
    .swap_interval = 1,
    .look_mode = 1, /* 1 = pad, 0 = drag */
    .look_sensitivity = 1.0f,
    .invert_y = 0,
    .deadzone = 0.18f,
    .move_pad_x = 170,
    .move_pad_y = 360,
    .look_pad_x = 640,
    .look_pad_y = 240,
    .pad_radius = 120,
    .button_layout = 1,
};

static int s_fps = 60;
static int s_language = 0; /* 0 auto, 1 en, 2 de, ... 8 zh */
static int s_scale = 0;

static const CfgOpt k_opts[] = {
    CFG_ROW_RESOLUTION("auto", CFG_HELP_RESOLUTION),
    {"display", "fps", "60", "Frame rate: 60 or 30.", CFG_INT, "60,30", &s_fps, 0, 0, 0, 0},
    {"display", "engine_width", "854",
     "Width the engine believes it renders at. 854x480 is the Xperia Play's\n"
     "# screen and the size this data set was authored for; the GPU scales the\n"
     "# result to the window (854x480 and 1280x720 are both 16:9).",
     CFG_INT, "854,960,1280", &g_r6_cfg.engine_w, 0, 0, 0, 0},
    {"display", "engine_height", "480",
     "Height the engine believes it renders at.",
     CFG_INT, "480,540,720", &g_r6_cfg.engine_h, 0, 0, 0, 0},
    {"display", "scale_mode", "stretch",
     "stretch fills the whole window; aspect keeps the engine's shape with\n"
     "# black bars at the sides.",
     CFG_CHOICE, "stretch,aspect", &s_scale, 0, 0, 0, 0},
    {"display", "swap_interval", "1",
     "0 presents immediately, 1 waits for vblank.", CFG_INT, "0,1",
     &g_r6_cfg.swap_interval, 0, 0, 0, 0},
    {"game", "language", "auto",
     "auto follows the console; otherwise en, de, fr, it, es, jp, ru or zh.",
     CFG_CHOICE, "auto,en,de,fr,it,es,jp,ru,zh", &s_language, 0, 0, 0, 0},
    {"game", "gpu_profile", "2",
     "What the Java Game.getGPUInfo() answers. 2 is the Adreno 2xx class the\n"
     "# Xperia Play belongs to (it selects the engine's ES 2 shader path); 0\n"
     "# is the generic device.", CFG_INT, "0,1,2,3", &g_r6_cfg.gpu_type, 0, 0, 0, 0},

    /* The Xperia Play's two touchpads, as the right/left stick. The engine
     * gets them the way the phone's Java did: a touch with the touchpad flag
     * set, at pixel coordinates in its own 854x480 screen. */
    {"controls", "look_mode", "pad",
     "How the right stick drives the camera:\n"
     "#   pad  - holds a touch at a position around a centre, like the phone's\n"
     "#          touchpad nub (the engine reads the position)\n"
     "#   drag - moves a touch across the screen as the stick is held (the\n"
     "#          engine reads the motion)",
     CFG_CHOICE, "pad,drag", &g_r6_cfg.look_mode, 0, 0, 0, 0},
    {"controls", "look_sensitivity", "1.00",
     "Camera speed multiplier for the right stick (0.25 to 4.00).", CFG_FLOAT,
     NULL, &g_r6_cfg.look_sensitivity, 0.25f, 4.0f, 0, 0},
    {"controls", "invert_y", "false", "Invert the right stick's up/down axis.",
     CFG_BOOL, NULL, &g_r6_cfg.invert_y, 0, 0, 0, 0},
    {"controls", "deadzone", "0.18",
     "Stick dead zone, 0.00 to 0.50 of full deflection.", CFG_FLOAT, NULL,
     &g_r6_cfg.deadzone, 0.0f, 0.5f, 0, 0},
    {"controls", "pad_radius", "120",
     "How far a full deflection moves the synthetic touch from its centre\n"
     "# (engine pixels, 854x480 screen).", CFG_INT, "40,60,80,100,120,150,180",
     &g_r6_cfg.pad_radius, 0, 0, 0, 0},
    {"controls", "move_pad_x", "170",
     "Centre of the left stick's touch, in engine pixels. The phone's left\n"
     "# touchpad sits under the screen's left edge.", CFG_INT, NULL,
     &g_r6_cfg.move_pad_x, 0, 854, 0, 0},
    {"controls", "move_pad_y", "360", "Centre of the left stick's touch, y.",
     CFG_INT, NULL, &g_r6_cfg.move_pad_y, 0, 480, 0, 0},
    {"controls", "look_pad_x", "640",
     "Centre of the right stick's touch, in engine pixels (the phone's right\n"
     "# touchpad sits under the screen's right edge).", CFG_INT, NULL,
     &g_r6_cfg.look_pad_x, 0, 854, 0, 0},
    {"controls", "look_pad_y", "240", "Centre of the right stick's touch, y.",
     CFG_INT, NULL, &g_r6_cfg.look_pad_y, 0, 480, 0, 0},

    {"controls", "button_layout", "nintendo",
     "Which phone key each face button sends:\n"
     "#   nintendo - the Switch's own labels: A=X (96), B=O (97), X=square\n"
     "#              (99), Y=triangle (100)\n"
     "#   xperia   - the phone's positions instead: A=O, B=X, X=triangle,\n"
     "#              Y=square (for muscle memory from the Xperia Play)",
     CFG_CHOICE, "xperia,nintendo", &g_r6_cfg.button_layout, 0, 0, 0, 0},
    CFG_ROW_BOOST(CFG_HELP_BOOST, NULL),
    CFG_ROW_GL_SELFTEST(NULL),
    CFG_ROW_BOOT_LOG(CFG_HELP_BOOT_LOG, NULL),
    CFG_ROW_LOG_JNI(CFG_HELP_LOG_JNI, &g_r6_cfg.log_jni),
};

static const CfgTable k_table = {
    .opts = k_opts,
    .nopts = CFG_COUNT(k_opts),
    .version = 1,
};

/* The engine's language index: what Game.getLanguage() would return for the
 * console's language (0 en, 1 de, 2 fr, 3 it, 4 es, 5 jp, 6 ru, 7 zh). */
static int console_language(void) {
  u64 code = 0;
  if (R_FAILED(appletGetDesiredLanguage(&code)))
    return 0;
  switch ((SetLanguage)code) {
  case SetLanguage_JA: return 5;
  case SetLanguage_DE: return 1;
  case SetLanguage_FR:
  case SetLanguage_FRCA: return 2;
  case SetLanguage_IT: return 3;
  case SetLanguage_ES:
  case SetLanguage_ES419: return 4;
  case SetLanguage_RU: return 6;
  case SetLanguage_ZHCN:
  case SetLanguage_ZHTW:
  case SetLanguage_ZHHANS:
  case SetLanguage_ZHHANT: return 7;
  default: return 0;
  }
}

static void apply(void) {
  g_r6_cfg.fps60 = s_fps >= 60;
  g_r6_cfg.language = s_language > 0 ? s_language - 1 : console_language();
  g_r6_cfg.scale_mode = s_scale;
  g_r6_cfg.log_jni = rt_config()->log_jni;
  if (g_r6_cfg.pad_radius < 40)
    g_r6_cfg.pad_radius = 40;
  if (g_r6_cfg.pad_radius > 200)
    g_r6_cfg.pad_radius = 200;
  debugPrintf("[cfg] engine %dx%d, %d fps, language %d, gpu %d, scale %s, swap %d\n",
              g_r6_cfg.engine_w, g_r6_cfg.engine_h, g_r6_cfg.fps60, g_r6_cfg.language,
              g_r6_cfg.gpu_type, g_r6_cfg.scale_mode ? "aspect" : "stretch",
              g_r6_cfg.swap_interval);
  debugPrintf("[cfg] controls: look %s, sens %.2f, invert %d, dead %.2f, move %d,%d, look %d,%d, r %d\n",
              g_r6_cfg.look_mode ? "pad" : "drag", (double)g_r6_cfg.look_sensitivity,
              g_r6_cfg.invert_y, (double)g_r6_cfg.deadzone, g_r6_cfg.move_pad_x,
              g_r6_cfg.move_pad_y, g_r6_cfg.look_pad_x, g_r6_cfg.look_pad_y,
              g_r6_cfg.pad_radius);
  debugPrintf("[cfg] buttons: %s layout\n",
              g_r6_cfg.button_layout ? "nintendo" : "xperia");
}

/* main.c calls this before anything else. */
void dcr_config_load(void) {
  rt_config_load(&k_table);
  apply();
}
