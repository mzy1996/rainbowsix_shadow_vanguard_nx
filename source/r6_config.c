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
    .look_sensitivity = 1.0f,
    .invert_move_y = 0,
    .touch_probe = 0,
    .letterbox = 0,
    .fire_entry = 0,
    .input_log = 0,
    .fire_cycle = 0,
    .force_emulator = 0,
    .gl_shader_log = 0,
    .fire_native = 0,
    .crouch_cycle = 0,
    .invert_y = 0,
    .deadzone = 0.18f,
    /* The HUD, read off the game's own 854x480 layout. */
    .stick_x = 122,
    .stick_y = 376,
    .stick_r = 48,
    .camera_x = 427,
    .camera_y = 240,
    .camera_r = 150,
    .fire_x = 712,
    .fire_y = 372,
    .aim_x = 828,
    .aim_y = 461,
    .sprint_x = 532,
    .sprint_y = 461,
    .crouch_x = 10,
    .crouch_y = 472,
    .weapon_x = 798,
    .weapon_y = 21,
    .grenade_x = 774,
    .grenade_y = 117,
};

static int s_fps = 60;
static int s_language = 0; /* 0 auto, 1 en, 2 de, ... 8 zh */
static int s_scale = 0;

static const CfgOpt k_opts[] = {
    CFG_ROW_RESOLUTION("auto", CFG_HELP_RESOLUTION),
    {"display", "fps", "60", "Frame rate: 60 or 30.", CFG_INT, "60,30", &s_fps, 0, 0, 0, 0},
    {"display", "engine_width", "854",
     "Width the engine believes it renders at. 854x480 matches the shipping\n"
     "# 16:9 menu and briefing layouts; the GPU scales it 1.5x to 1280x720.",
     CFG_INT, "854,960,1280", &g_r6_cfg.engine_w, 0, 0, 0, 0},
    {"display", "engine_height", "480",
     "Height the engine believes it renders at.",
     CFG_INT, "480,540,640,720", &g_r6_cfg.engine_h, 0, 0, 0, 0},
    {"display", "scale_mode", "stretch",
     "stretch fills the whole window; aspect keeps the engine's shape with\n"
     "# black bars at the sides.",
     CFG_CHOICE, "stretch,aspect", &s_scale, 0, 0, 0, 0},
    {"display", "swap_interval", "1",
     "0 presents immediately, 1 waits for vblank.", CFG_INT, "0,1",
     &g_r6_cfg.swap_interval, 0, 0, 0, 0},
    {"display", "letterbox", "false",
     "The engine renders 960x640 (3:2) into a 1280x720 (16:9) window. False\n"
     "# fills it, scaling each axis by its own ratio -- the GPU does that for\n"
     "# free, but the picture comes out 1.185x wide. True keeps the proportions\n"
     "# and leaves bars at the sides.",
     CFG_BOOL, NULL, &g_r6_cfg.letterbox, 0, 0, 0, 0},
    {"game", "language", "auto",
     "auto follows the console; otherwise en, de, fr, it, es, jp, ru or zh.",
     CFG_CHOICE, "auto,en,de,fr,it,es,jp,ru,zh", &s_language, 0, 0, 0, 0},
    {"game", "gpu_profile", "2",
     "What the Java Game.getGPUInfo() answers. 2 is the Adreno 2xx class the\n"
     "# Xperia Play belongs to (it selects the engine's ES 2 shader path); 0\n"
     "# is the generic device.", CFG_INT, "0,1,2,3", &g_r6_cfg.gpu_type, 0, 0, 0, 0},

    /* ------------------------------------------------------------ controls
     * The game is played on its own on-screen HUD, and every Switch button
     * is a touch at the HUD control it stands for, in the engine's 854x480
     * pixels. The defaults are the layout of the shipping HUD; if a control
     * sits a few pixels off on screen, correct it here. */
    {"controls", "look_sensitivity", "1.00",
     "Camera speed for the right stick (0.25 to 4.00).", CFG_FLOAT, NULL,
     &g_r6_cfg.look_sensitivity, 0.25f, 4.0f, 0, 0},
    {"controls", "invert_move_y", "false",
     "Flip the movement stick's up/down. Off is right for the standard pad:\n"
     "# pushing the stick away already lands the touch below the stick's base,\n"
     "# which is what this engine reads as walking forward. Set true if your\n"
     "# stick walks backwards.",
     CFG_BOOL, NULL, &g_r6_cfg.invert_move_y, 0, 0, 0, 0},
    {"debug", "gl_shader_log", "false",
     "Dump the shader sources the port rewrites. The engine names a sampler\n"
     "# uniform `texture`, which shadows an ES 3 built-in and makes dkgl32's\n"
     "# compiler reject the shader, so the port renames the variable; this\n"
     "# prints the rewritten source for the first two.",
     CFG_BOOL, NULL, &g_r6_cfg.gl_shader_log, 0, 0, 0, 0},
    {"debug", "input_log", "false",
     "Trace every touch the port sends and every button it maps: [touch]\n"
     "# down/move/up carries the pointer id and point, and [act] logs button\n"
     "# edges with the coordinates pressed. Off during normal play; turn on\n"
     "# to read when a control does the wrong thing.",
     CFG_BOOL, NULL, &g_r6_cfg.input_log, 0, 0, 0, 0},
    {"debug", "force_emulator", "false",
     "Take the runtime's emulator-only paths on real hardware. They skip the\n"
     "# service pause and the timing an emulator cannot provide, so this is how\n"
     "# to reproduce an emulator's behaviour on the console (android32 v2's\n"
     "# dcr_set_emulator).",
     CFG_BOOL, NULL, &g_r6_cfg.force_emulator, 0, 0, 0, 0},
    {"debug", "touch_probe", "false",
     "Calibration. With this on, a touch on the screen is logged as\n"
     "# \"[probe] touch at engine X,Y\" and not sent to the game -- tap the\n"
     "# control you want to locate, read debug.log, put the numbers into\n"
     "# [controls], then turn it off again.",
     CFG_BOOL, NULL, &g_r6_cfg.touch_probe, 0, 0, 0, 0},
    {"controls", "fire_native", "0",
     "Legacy option kept for config compatibility (0 = native HUD Fire touch).",
     CFG_INT, "0", &g_r6_cfg.fire_native, 0, 10, 0, 0},
    {"controls", "fire_entry", "0",
     "Legacy option kept for config compatibility (0 = Game_nativeTouch*).",
     CFG_INT, "0,1", &g_r6_cfg.fire_entry, 0, 1, 0, 0},
    {"controls", "fire_cycle", "false",
     "Legacy diagnostic sweep option (off).",
     CFG_BOOL, NULL, &g_r6_cfg.fire_cycle, 0, 0, 0, 0},
    {"controls", "crouch_cycle", "false",
     "Legacy diagnostic sweep option (off).",
     CFG_BOOL, NULL, &g_r6_cfg.crouch_cycle, 0, 0, 0, 0},
    {"controls", "invert_y", "false", "Invert the right stick's up/down axis.",
     CFG_BOOL, NULL, &g_r6_cfg.invert_y, 0, 0, 0, 0},
    {"controls", "deadzone", "0.18", "Stick dead zone, 0.00 to 0.50.",
     CFG_FLOAT, NULL, &g_r6_cfg.deadzone, 0.0f, 0.5f, 0, 0},

    {"controls", "stick_x", "122", "Movement stick centre, x.", CFG_INT, NULL,
     &g_r6_cfg.stick_x, 0, 854, 0, 0},
    {"controls", "stick_y", "376", "Movement stick centre, y.", CFG_INT, NULL,
     &g_r6_cfg.stick_y, 0, 480, 0, 0},
    {"controls", "stick_r", "48",
     "How far a full deflection moves the touch from the base, in engine\n"
     "# pixels. Measured off a screenshot: the HUD's stick ring has a radius of\n"
     "# about 48, so this reaches the rim at a full push. Lower it if the knob\n"
     "# runs past the ring; raise it if a full push only half fills it.",
     CFG_INT, "35,42,48,55,70", &g_r6_cfg.stick_r, 0, 0, 0, 0},
    {"controls", "camera_x", "427", "Camera drag centre, x.", CFG_INT, NULL,
     &g_r6_cfg.camera_x, 0, 854, 0, 0},
    {"controls", "camera_y", "240", "Camera drag centre, y.", CFG_INT, NULL,
     &g_r6_cfg.camera_y, 0, 480, 0, 0},
    {"controls", "camera_r", "150", "How far the camera drag may travel before it wraps.",
     CFG_INT, "80,120,150,200", &g_r6_cfg.camera_r, 0, 0, 0, 0},

    {"controls", "fire_x", "712",
     "ZR: fire. Inside the Fire detect circle in both HUD1.array (on foot,\n"
     "# 410,250 r=45) and hud_turret.array (turret, 380,245 r=30).",
     CFG_INT, NULL, &g_r6_cfg.fire_x, 0, 854, 0, 0},
    {"controls", "fire_y", "372", "ZR: fire, y.", CFG_INT, NULL, &g_r6_cfg.fire_y, 0, 480, 0, 0},
    {"controls", "aim_x", "828", "ZL: aim / scope, x.", CFG_INT, NULL, &g_r6_cfg.aim_x, 0, 854, 0, 0},
    {"controls", "aim_y", "461", "ZL: aim / scope, y.", CFG_INT, NULL, &g_r6_cfg.aim_y, 0, 480, 0, 0},
    {"controls", "sprint_x", "532", "B: sprint, x.", CFG_INT, NULL, &g_r6_cfg.sprint_x, 0, 854, 0, 0},
    {"controls", "sprint_y", "461", "B: sprint, y.", CFG_INT, NULL, &g_r6_cfg.sprint_y, 0, 480, 0, 0},
    {"controls", "crouch_x", "10",
     "A: crouch, x. Inside crouch's detect box and outside move_dead_zone's\n"
     "# circle (which steals touches closer to the movement stick).",
     CFG_INT, NULL, &g_r6_cfg.crouch_x, 0, 854, 0, 0},
    {"controls", "crouch_y", "472", "A: crouch, y.", CFG_INT, NULL, &g_r6_cfg.crouch_y, 0, 480, 0, 0},
    {"controls", "weapon_x", "798",
     "Y: reload (a tap) and D-pad left/right: change weapon (a swipe), x.",
     CFG_INT, NULL, &g_r6_cfg.weapon_x, 0, 854, 0, 0},
    {"controls", "weapon_y", "21", "The weapon icon, y.", CFG_INT, NULL,
     &g_r6_cfg.weapon_y, 0, 480, 0, 0},
    {"controls", "grenade_x", "774",
     "R: throw (a tap) and D-pad up/down: choose (a swipe), x.", CFG_INT, NULL,
     &g_r6_cfg.grenade_x, 0, 854, 0, 0},
    {"controls", "grenade_y", "117", "The grenade icon, y.", CFG_INT, NULL,
     &g_r6_cfg.grenade_y, 0, 480, 0, 0},

    CFG_ROW_BOOST(CFG_HELP_BOOST, NULL),
    CFG_ROW_GL_SELFTEST(NULL),
    CFG_ROW_BOOT_LOG(CFG_HELP_BOOT_LOG, NULL),
    CFG_ROW_LOG_JNI(CFG_HELP_LOG_JNI, &g_r6_cfg.log_jni),
};

/* A file written by an earlier build keeps what it has, so a default that
 * changes has to be migrated: build 202612070604 wrote stick_r = 52, which
 * sits on the rim of the HUD's stick disc (the engine drops a deflection that
 * leaves it, which is why walking forward did nothing while walking back,
 * clamped to the screen edge, still worked). */
static const CfgMigrate k_migrate[] = {
    {"controls", "stick_r", "52", "34", 3},
    {"controls", "stick_r", "35", "34", 3},
    {"controls", "stick_x", "159", "122", 3},
    {"controls", "stick_y", "427", "376", 3},
    {"controls", "aim_x", "832", "828", 3},
    {"controls", "aim_y", "460", "461", 3},
    {"controls", "sprint_x", "540", "532", 3},
    {"controls", "sprint_y", "460", "461", 3},
    {"controls", "crouch_x", "23", "25", 3},
    {"controls", "crouch_y", "452", "448", 3},
    {"controls", "crouch_x", "43", "25", 10},
    {"controls", "crouch_y", "437", "448", 10},
    {"controls", "weapon_x", "800", "798", 3},
    {"controls", "weapon_y", "30", "21", 3},
    {"controls", "grenade_x", "770", "774", 3},
    {"controls", "grenade_y", "115", "117", 3},
    {"controls", "invert_move_y", "true", "false", 5},
    {"controls", "fire_x", "700", "729", 9},
    {"controls", "fire_x", "828", "729", 9},
    {"controls", "fire_x", "410", "729", 9},
    {"controls", "fire_y", "300", "375", 9},
    {"controls", "fire_y", "461", "375", 9},
    {"controls", "fire_y", "250", "375", 9},
    {"controls", "stick_r", "35", "48", 6},
    {"controls", "stick_r", "34", "48", 6},
    {"controls", "stick_x", "122", "137", 11},
    {"controls", "stick_y", "376", "501", 11},
    {"controls", "stick_r", "48", "64", 11},
    {"controls", "camera_x", "427", "480", 11},
    {"controls", "camera_y", "240", "320", 11},
    {"controls", "camera_r", "150", "200", 11},
    {"controls", "fire_x", "780", "877", 11},
    {"controls", "fire_y", "420", "560", 11},
    {"controls", "aim_x", "828", "931", 11},
    {"controls", "aim_y", "461", "615", 11},
    {"controls", "sprint_x", "532", "598", 11},
    {"controls", "sprint_y", "461", "615", 11},
    {"controls", "crouch_x", "60", "67", 11},
    {"controls", "crouch_y", "466", "621", 11},
    {"controls", "weapon_x", "798", "897", 11},
    {"controls", "weapon_y", "21", "28", 11},
    {"controls", "grenade_x", "774", "870", 11},
    {"controls", "grenade_y", "117", "156", 11},
    {"display", "engine_width", "854", "960", 12},
    {"display", "engine_height", "480", "640", 12},
    {"controls", "stick_x", "122", "150", 12},
    {"controls", "stick_y", "376", "504", 12},
    {"controls", "stick_r", "48", "64", 12},
    {"controls", "camera_x", "427", "480", 12},
    {"controls", "camera_y", "240", "320", 12},
    {"controls", "camera_r", "150", "200", 12},
    {"controls", "fire_x", "729", "820", 12},
    {"controls", "fire_x", "877", "820", 12},
    {"controls", "fire_y", "375", "500", 12},
    {"controls", "fire_y", "560", "500", 12},
    {"controls", "aim_x", "828", "932", 12},
    {"controls", "aim_y", "461", "615", 12},
    {"controls", "sprint_x", "532", "598", 12},
    {"controls", "sprint_y", "461", "615", 12},
    {"controls", "crouch_x", "24", "67", 12},
    {"controls", "crouch_y", "448", "621", 12},
    {"controls", "crouch_x", "25", "67", 12},
    {"controls", "crouch_y", "466", "621", 12},
    {"controls", "weapon_x", "798", "896", 12},
    {"controls", "weapon_y", "21", "29", 12},
    {"controls", "grenade_x", "774", "869", 12},
    {"controls", "grenade_y", "117", "157", 12},
    {"display", "engine_width", "960", "854", 13},
    {"display", "engine_height", "640", "480", 13},
    {"controls", "stick_x", "150", "122", 13},
    {"controls", "stick_y", "504", "376", 13},
    {"controls", "stick_r", "64", "48", 13},
    {"controls", "camera_x", "480", "427", 13},
    {"controls", "camera_y", "320", "240", 13},
    {"controls", "camera_r", "200", "150", 13},
    {"controls", "fire_x", "820", "729", 13},
    {"controls", "fire_y", "500", "375", 13},
    {"controls", "aim_x", "931", "828", 13},
    {"controls", "aim_y", "615", "461", 13},
    {"controls", "sprint_x", "598", "532", 13},
    {"controls", "sprint_y", "615", "461", 13},
    {"controls", "crouch_x", "67", "60", 13},
    {"controls", "crouch_y", "621", "466", 13},
    {"controls", "weapon_x", "896", "798", 13},
    {"controls", "weapon_y", "29", "21", 13},
    {"controls", "grenade_x", "869", "774", 13},
    {"controls", "grenade_y", "157", "117", 13},
    {"controls", "stick_x", "137", "122", 14},
    {"controls", "stick_y", "504", "376", 14},
    {"controls", "stick_r", "64", "48", 14},
    {"controls", "camera_x", "480", "427", 14},
    {"controls", "camera_y", "320", "240", 14},
    {"controls", "camera_r", "200", "150", 14},
    {"controls", "fire_x", "820", "729", 14},
    {"controls", "fire_y", "500", "375", 14},
    {"controls", "aim_x", "932", "828", 14},
    {"controls", "aim_y", "615", "461", 14},
    {"controls", "sprint_x", "598", "532", 14},
    {"controls", "sprint_y", "615", "461", 14},
    {"controls", "crouch_x", "67", "60", 14},
    {"controls", "crouch_y", "621", "466", 14},
    {"controls", "weapon_x", "896", "798", 14},
    {"controls", "weapon_y", "29", "21", 14},
    {"controls", "grenade_x", "869", "774", 14},
    {"controls", "grenade_y", "157", "117", 14},
    /* Earlier releases left fire_native at a touch/flag experiment. Use the
     * actual Xperia Play fire-key path (Game.nativeSetOnKeyDown/Up, key 225)
     * on existing installs too. */
    {"controls", "fire_native", "0", "10", 15},
    {"controls", "fire_native", "1", "10", 15},
    {"controls", "fire_native", "2", "10", 15},
    {"controls", "fire_native", "3", "10", 15},
    {"controls", "fire_native", "4", "10", 15},
    {"controls", "fire_native", "5", "10", 15},
    {"controls", "fire_native", "6", "10", 15},
    {"controls", "fire_native", "7", "10", 15},
    {"controls", "fire_native", "8", "10", 15},
    {"controls", "fire_native", "9", "10", 15},
    {"controls", "fire_cycle", "true", "false", 15},
    {"controls", "crouch_cycle", "true", "false", 15},
    /* v15 configs may already contain the old diagnostic selection (usually
     * 1, the flag which did not shoot). Re-migrate at v16 to the key event. */
    {"controls", "fire_native", "0", "10", 16},
    {"controls", "fire_native", "1", "10", 16},
    {"controls", "fire_native", "2", "10", 16},
    {"controls", "fire_native", "3", "10", 16},
    {"controls", "fire_native", "4", "10", 16},
    {"controls", "fire_native", "5", "10", 16},
    {"controls", "fire_native", "6", "10", 16},
    {"controls", "fire_native", "7", "10", 16},
    {"controls", "fire_native", "8", "10", 16},
    {"controls", "fire_native", "9", "10", 16},
    {"controls", "fire_cycle", "true", "false", 16},
    {"controls", "crouch_cycle", "true", "false", 16},
    /* v17: reset any leftover 960x640 or diagnostic coordinates to the exact
     * 854x480 HUD hit zones proven against MenuEngine::CollideCursor. */
    {"display", "engine_width", NULL, "854", 17},
    {"display", "engine_height", NULL, "480", 17},
    {"debug", "input_log", "true", "false", 17},
    {"controls", "fire_native", NULL, "0", 17},
    {"controls", "fire_entry", NULL, "0", 17},
    {"controls", "fire_cycle", NULL, "false", 17},
    {"controls", "crouch_cycle", NULL, "false", 17},
    {"controls", "stick_x", NULL, "122", 17},
    {"controls", "stick_y", NULL, "376", 17},
    {"controls", "stick_r", NULL, "48", 17},
    {"controls", "camera_x", NULL, "427", 17},
    {"controls", "camera_y", NULL, "240", 17},
    {"controls", "camera_r", NULL, "150", 17},
    {"controls", "fire_x", NULL, "712", 17},
    {"controls", "fire_y", NULL, "372", 17},
    {"controls", "aim_x", NULL, "828", 17},
    {"controls", "aim_y", NULL, "461", 17},
    {"controls", "sprint_x", NULL, "532", 17},
    {"controls", "sprint_y", NULL, "461", 17},
    {"controls", "crouch_x", NULL, "10", 17},
    {"controls", "crouch_y", NULL, "472", 17},
    {"controls", "weapon_x", NULL, "798", 17},
    {"controls", "weapon_y", NULL, "21", 17},
    {"controls", "grenade_x", NULL, "774", 17},
    {"controls", "grenade_y", NULL, "117", 17},
};

static const CfgTable k_table = {
    .opts = k_opts,
    .nopts = CFG_COUNT(k_opts),
    .migrate = k_migrate,
    .nmigrate = CFG_COUNT(k_migrate),
    .version = 17,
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
  if (g_r6_cfg.stick_r < 20)
    g_r6_cfg.stick_r = 20;
  if (g_r6_cfg.camera_r < 40)
    g_r6_cfg.camera_r = 40;
  debugPrintf("[cfg] engine %dx%d, %d fps, language %d, gpu %d, scale %s, swap %d\n",
              g_r6_cfg.engine_w, g_r6_cfg.engine_h, g_r6_cfg.fps60, g_r6_cfg.language,
              g_r6_cfg.gpu_type, g_r6_cfg.scale_mode ? "aspect" : "stretch",
              g_r6_cfg.swap_interval);
  debugPrintf("[cfg] hud: stick %d,%d r%d  camera %d,%d r%d  fire %d,%d  aim %d,%d\n",
              g_r6_cfg.stick_x, g_r6_cfg.stick_y, g_r6_cfg.stick_r, g_r6_cfg.camera_x,
              g_r6_cfg.camera_y, g_r6_cfg.camera_r, g_r6_cfg.fire_x, g_r6_cfg.fire_y,
              g_r6_cfg.aim_x, g_r6_cfg.aim_y);
  debugPrintf("[cfg] move_y: invert %d (forward pushes the touch %s), look invert %d\n",
              g_r6_cfg.invert_move_y, g_r6_cfg.invert_move_y ? "up" : "down", g_r6_cfg.invert_y);
  debugPrintf("[cfg] hud: sprint %d,%d  crouch %d,%d  weapon %d,%d  grenade %d,%d\n",
              g_r6_cfg.sprint_x, g_r6_cfg.sprint_y, g_r6_cfg.crouch_x, g_r6_cfg.crouch_y,
              g_r6_cfg.weapon_x, g_r6_cfg.weapon_y, g_r6_cfg.grenade_x, g_r6_cfg.grenade_y);
}

/* main.c calls this before anything else. */
void dcr_config_load(void) {
  rt_config_load(&k_table);
  apply();
}
