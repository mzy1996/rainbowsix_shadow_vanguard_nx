/* r6_input.c -- the controller mapped onto the Xperia Play's two input paths.
 *
 * The 1.1.6 build is the Xperia Play release: its Java layer tells the engine
 * it has a slide-out gamepad and two touchpads (Game.onTouchEvent calls
 * nativeIsTouchPad / nativeIsLeftTouchPad / nativeIsRightTouchPad, and those
 * natives store their argument), and the engine's keyboard handler
 * (notifyKeyPressed) understands exactly the Android codes the phone sends:
 *
 *   19-22  DPAD_UP / DOWN / LEFT / RIGHT
 *   102    BUTTON_L1        103  BUTTON_R1
 *   4      BACK             82   MENU
 *
 * so the port plays the phone: buttons become those key codes, and the two
 * sticks become touchpad presses/moves/releases through
 * Game.nativeTouchPadPressed/Moved/Released, at the pad centres in the
 * engine's 854x480 space. The touch panel is passed through as ordinary
 * touches (Game.nativeTouchPressed/Moved/Released), scaled from the window to
 * the engine's space.
 *
 * The pad centres and radii are the port's best reading of the phone's
 * hardware (the nubs sit under the screen's left and right edges); they are
 * constants here so a first hardware run can tune them in one place.
 * MIT.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>

#include "jni.h"
#include "r6.h"
#include "rt_pad.h"
#include "util.h"

/* The engine's space the coordinates are given in. */
#define ENG_W 854
#define ENG_H 480

/* Touchpad centres (engine space) and the radius a full deflection covers. */
#define LPAD_CX 150
#define LPAD_CY 360
#define RPAD_CX 704
#define RPAD_CY 240
#define PAD_RADIUS 70

/* Android key codes. */
#define K_BACK 4
#define K_DPAD_UP 19
#define K_DPAD_DOWN 20
#define K_DPAD_LEFT 21
#define K_DPAD_RIGHT 22
#define K_BUTTON_A 96
#define K_BUTTON_B 97
#define K_BUTTON_X 99
#define K_BUTTON_Y 100
#define K_BUTTON_L1 102
#define K_BUTTON_R1 103
#define K_BUTTON_L2 104
#define K_BUTTON_R2 105
#define K_BUTTON_START 108
#define K_BUTTON_SELECT 109

typedef void (*fn_touch)(void *env, void *thiz, int x, int y, int id);
typedef void (*fn_key)(void *env, void *thiz, int keycode);

static fn_touch f_pressed, f_moved, f_released;
static fn_touch f_pad_pressed, f_pad_moved, f_pad_released;
static fn_key f_key_down, f_key_up;
/* The "Is..." natives are setters: Java calls them before every event to say
 * where the event comes from (nativeIsTouchPad(0) for a screen touch, 1 plus
 * a side for a touchpad). notifyTouchPress() branches on that global first
 * and, outside gameplay, drops a touch it believes is a touchpad one. */
static fn_key f_pad_set, f_lpad_set, f_rpad_set;

typedef struct {
  int down;
  int x, y;
} Slot;

static Slot s_touch[16];
static int s_touch_count;
static PadState s_pad;
static int s_pad_ready;
static u64 s_prev_buttons;

typedef struct {
  const u64 button;
  const int key;
} KeyMap;

static const KeyMap k_keys[] = {
    {HidNpadButton_A, K_BUTTON_A},         {HidNpadButton_B, K_BUTTON_B},
    {HidNpadButton_X, K_BUTTON_X},         {HidNpadButton_Y, K_BUTTON_Y},
    {HidNpadButton_L, K_BUTTON_L1},        {HidNpadButton_R, K_BUTTON_R1},
    {HidNpadButton_ZL, K_BUTTON_L2},       {HidNpadButton_ZR, K_BUTTON_R1},
    {HidNpadButton_Up, K_DPAD_UP},         {HidNpadButton_Down, K_DPAD_DOWN},
    {HidNpadButton_Left, K_DPAD_LEFT},     {HidNpadButton_Right, K_DPAD_RIGHT},
    {HidNpadButton_Plus, K_BUTTON_START},  {HidNpadButton_Minus, K_BUTTON_SELECT},
    {HidNpadButton_StickL, K_BACK},
};

static void emit_key(int key, int down) {
  if (down && f_key_down)
    f_key_down(g_jni_env, g_r6_cls_game, key);
  else if (!down && f_key_up)
    f_key_up(g_jni_env, g_r6_cls_game, key);
}

/* pad: -1 screen touch, 0 left touchpad, 1 right touchpad. */
static void device_mode(int pad) {
  if (f_pad_set)
    f_pad_set(g_jni_env, g_r6_cls_game, pad >= 0 ? 1 : 0);
  if (f_lpad_set)
    f_lpad_set(g_jni_env, g_r6_cls_game, pad < 0 ? -1 : (pad == 0 ? 1 : 0));
  if (f_rpad_set)
    f_rpad_set(g_jni_env, g_r6_cls_game, pad < 0 ? -1 : (pad == 1 ? 1 : 0));
}

static void emit_touch(fn_touch fn, int id, int x, int y) {
  /* Java's onTouchEvent passes (x, y, pointerId): the engine's native is
   * Game_nativeTouchPressed(int x, int y, int id), and its first two
   * arguments go straight into notifyTouchPress. */
  if (!fn)
    return;
  static unsigned seen;
  if (seen < 12) {
    seen++;
    debugPrintf("[input] touch id=%d at %d,%d\n", id, x, y);
  }
  device_mode(-1);
  fn(g_jni_env, g_r6_cls_game, x, y, id);
}

/* ------------------------------------------------------------- the touch
 * panel: window pixels -> engine pixels, then the touch slots are diffed
 * against the panel so only real changes are sent. */
static int s_panel_down;

static void panel_poll(void) {
  static HidTouchScreenState st;
  const int n = hidGetTouchScreenStates(&st, 1);
  const int down = n > 0 ? (int)st.count : 0;
  int ww = 1280, wh = 720;
  r6_gl_size(&ww, &wh);
  if (ww <= 0 || wh <= 0) {
    ww = 1280;
    wh = 720;
  }
  const double sx = (double)ENG_W / (double)ww, sy = (double)ENG_H / (double)wh;
  if (down > 0 && st.count > 0) {
    s_panel_down = 1;
    const int x = (int)(st.touches[0].x * sx);
    const int y = (int)(st.touches[0].y * sy);
    if (!s_touch[15].down) {
      s_touch[15].down = 1;
      emit_touch(f_pressed, 15, x, y);
    } else if (s_touch[15].x != x || s_touch[15].y != y) {
      emit_touch(f_moved, 15, x, y);
    }
    s_touch[15].x = x;
    s_touch[15].y = y;
  } else if (s_panel_down) {
    s_panel_down = 0;
    s_touch[15].down = 0;
    emit_touch(f_released, 15, s_touch[15].x, s_touch[15].y);
  }
}

/* ---------------------------------------------------------------- sticks
 * One touchpad per stick: a level beyond the dead zone presses at the centre
 * projected along the axis, moving is a move, returning is a release. */
typedef struct {
  int active;
  int x, y;
} PadSlot;

static PadSlot s_pads[2];

static void pad_stick(int pad, float sx, float sy, int cx, int cy) {
  const float mag = sqrtf(sx * sx + sy * sy);
  const float dead = 0.18f;
  PadSlot *p = &s_pads[pad];
  if (mag < dead) {
    if (p->active) {
      p->active = 0;
      device_mode(pad);
      if (f_pad_released)
        f_pad_released(g_jni_env, g_r6_cls_game, p->x, p->y, pad);
    }
    return;
  }
  const int x = cx + (int)(sx * PAD_RADIUS);
  const int y = cy - (int)(sy * PAD_RADIUS);
  if (!p->active) {
    p->active = 1;
    p->x = x;
    p->y = y;
    static unsigned seen;
    if (seen < 8) {
      seen++;
      debugPrintf("[input] pad %d pressed at %d,%d (stick %.2f,%.2f)\n", pad, x, y, sx, sy);
    }
    device_mode(pad);
    if (f_pad_pressed)
      f_pad_pressed(g_jni_env, g_r6_cls_game, x, y, pad);
  } else if (x != p->x || y != p->y) {
    p->x = x;
    p->y = y;
    device_mode(pad);
    if (f_pad_moved)
      f_pad_moved(g_jni_env, g_r6_cls_game, x, y, pad);
  }
}

void r6_input_init(void) {
  f_pressed = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchPressed");
  f_moved = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchMoved");
  f_released = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchReleased");
  f_pad_pressed = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchPadPressed");
  f_pad_moved = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchPadMoved");
  f_pad_released = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchPadReleased");
  f_key_down = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeSetOnKeyDown");
  f_key_up = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeSetOnKeyUp");
  f_pad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsTouchPad");
  f_lpad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsLeftTouchPad");
  f_rpad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsRightTouchPad");
  device_mode(-1);

  const Result rc = rt_pad_setup(1, 1);
  s_pad_ready = R_SUCCEEDED(rc);
  debugPrintf("[input] touch %s, touchpads %s, keys %s, pad setup %s\n",
              f_pressed ? "ok" : "MISSING", f_pad_pressed ? "ok" : "MISSING",
              f_key_down ? "ok" : "MISSING", s_pad_ready ? "ok" : "failed");
}

void r6_input_poll(void) {
  if (s_pad_ready) {
    rt_pad_slot(&s_pad, 0);
    padUpdate(&s_pad);
    float sticks[4] = {0, 0, 0, 0};
    const u64 buttons = rt_pad_read(&s_pad, sticks);
    const u64 pressed = buttons & ~s_prev_buttons;
    const u64 released = ~buttons & s_prev_buttons;
    for (unsigned i = 0; i < sizeof k_keys / sizeof k_keys[0]; i++) {
      if (pressed & k_keys[i].button)
        emit_key(k_keys[i].key, 1);
      if (released & k_keys[i].button)
        emit_key(k_keys[i].key, 0);
    }
    s_prev_buttons = buttons;
    pad_stick(0, sticks[0], sticks[1], LPAD_CX, LPAD_CY);
    pad_stick(1, sticks[2], sticks[3], RPAD_CX, RPAD_CY);
  }
  panel_poll();
}

void r6_input_shutdown(void) {
  for (int i = 0; i < 16; i++)
    if (s_touch[i].down) {
      s_touch[i].down = 0;
      emit_touch(f_released, i, s_touch[i].x, s_touch[i].y);
    }
  for (int i = 0; i < 2; i++)
    if (s_pads[i].active) {
      s_pads[i].active = 0;
      if (f_pad_released)
        f_pad_released(g_jni_env, g_r6_cls_game, s_pads[i].x, s_pads[i].y, i);
    }
}
