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
    {"game", "language", "auto",
     "auto follows the console; otherwise en, de, fr, it, es, jp, ru or zh.",
     CFG_CHOICE, "auto,en,de,fr,it,es,jp,ru,zh", &s_language, 0, 0, 0, 0},
    {"game", "gpu_profile", "2",
     "What the Java Game.getGPUInfo() answers. 2 is the Adreno 2xx class the\n"
     "# Xperia Play belongs to (it selects the engine's ES 2 shader path); 0\n"
     "# is the generic device.", CFG_INT, "0,1,2,3", &g_r6_cfg.gpu_type, 0, 0, 0, 0},
    {"display", "swap_interval", "1",
     "0 presents immediately, 1 waits for vblank.", CFG_INT, "0,1",
     &g_r6_cfg.swap_interval, 0, 0, 0, 0},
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
  debugPrintf("[cfg] engine %dx%d, %d fps, language %d, gpu %d, scale %s, swap %d\n",
              g_r6_cfg.engine_w, g_r6_cfg.engine_h, g_r6_cfg.fps60, g_r6_cfg.language,
              g_r6_cfg.gpu_type, g_r6_cfg.scale_mode ? "aspect" : "stretch",
              g_r6_cfg.swap_interval);
}

/* main.c calls this before anything else. */
void dcr_config_load(void) {
  rt_config_load(&k_table);
  apply();
}
