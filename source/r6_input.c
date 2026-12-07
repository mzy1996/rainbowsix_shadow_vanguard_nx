/* r6_input.c -- the controller mapped onto the Xperia Play's input paths.
 *
 * The 1.1.6 build is the Xperia Play release: its Java layer tells the engine
 * it has a slide-out gamepad and two touchpads, and the engine's keyboard
 * handler (notifyKeyPressed) understands exactly the Android codes the phone
 * sends:
 *
 *   19-22  DPAD_UP / DOWN / LEFT / RIGHT
 *   102    BUTTON_L1        103  BUTTON_R1
 *   4      BACK             82   MENU
 *
 * Touch is one path, not three. Java's onTouchEvent never calls the
 * nativeTouchPad* natives this build exports; it sets the device flags and
 * then calls Game.nativeTouchPressed/Moved/Released(x, y, pointerId) for
 * everything. notifyTouchPress() reads Game.nativeIsTouchPad's global first:
 *
 *   0  a screen touch -> the engine posts a mouse event (what the menus read)
 *   1  a touchpad     -> the in-game HUD path (movement, look)
 *
 * The side comes from Game.nativeIsLeftTouchPad / nativeIsRightTouchPad,
 * which Java sets from the touch's x before the event. So the port plays the
 * phone exactly:
 *
 *   touch screen  -> mode 0, pointer 15, window pixels -> engine pixels
 *   left stick    -> mode 1 / left, pointer 0, around (150, 360)
 *   right stick   -> mode 1 / right, pointer 1, around (704, 240)
 *
 * The two pad centres and the radius a full deflection covers are the port's
 * reading of where the phone's nubs sit in the 854x480 screen; they are the
 * constants to tune if the sticks feel wrong.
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
static fn_key f_key_down, f_key_up;
/* The "Is..." natives are setters: they store their argument into the global
 * notifyTouchPress() branches on. */
static fn_key f_pad_set, f_lpad_set, f_rpad_set;

typedef struct {
  int down;
  int x, y;
} Slot;

static Slot s_panel;
static PadState s_pad;
static int s_pad_ready;
static u64 s_prev_buttons;

typedef struct {
  const u64 button;
  const int key;
} KeyMap;

static const KeyMap k_keys[] = {
    {HidNpadButton_A, K_BUTTON_A},        {HidNpadButton_B, K_BUTTON_B},
    {HidNpadButton_X, K_BUTTON_X},        {HidNpadButton_Y, K_BUTTON_Y},
    {HidNpadButton_L, K_BUTTON_L1},       {HidNpadButton_R, K_BUTTON_R1},
    {HidNpadButton_ZL, K_BUTTON_L2},      {HidNpadButton_ZR, K_BUTTON_R1},
    {HidNpadButton_Up, K_DPAD_UP},        {HidNpadButton_Down, K_DPAD_DOWN},
    {HidNpadButton_Left, K_DPAD_LEFT},    {HidNpadButton_Right, K_DPAD_RIGHT},
    {HidNpadButton_Plus, K_BUTTON_START}, {HidNpadButton_Minus, K_BUTTON_SELECT},
    {HidNpadButton_StickL, K_BACK},
};

/* pad: -1 screen touch, 0 left touchpad, 1 right touchpad (Java's model). */
static void device_mode(int pad) {
  /* Java's order: mark the event's kind, clear both sides to -1, then set the
   * side the touch came from. */
  if (f_pad_set)
    f_pad_set(g_jni_env, g_r6_cls_game, pad >= 0 ? 1 : 0);
  if (f_lpad_set)
    f_lpad_set(g_jni_env, g_r6_cls_game, -1);
  if (f_rpad_set)
    f_rpad_set(g_jni_env, g_r6_cls_game, -1);
  if (pad == 0 && f_lpad_set)
    f_lpad_set(g_jni_env, g_r6_cls_game, 1);
  if (pad == 1 && f_rpad_set)
    f_rpad_set(g_jni_env, g_r6_cls_game, 1);
}

static void emit_key(int key, int down) {
  if (down && f_key_down)
    f_key_down(g_jni_env, g_r6_cls_game, key);
  else if (!down && f_key_up)
    f_key_up(g_jni_env, g_r6_cls_game, key);
}

static void emit_touch(fn_touch fn, int id, int x, int y, int pad) {
  if (!fn)
    return;
  device_mode(pad);
  static unsigned seen;
  if (seen < 12) {
    seen++;
    debugPrintf("[input] touch id=%d at %d,%d (pad mode %d)\n", id, x, y, pad);
  }
  fn(g_jni_env, g_r6_cls_game, x, y, id);
}

/* ------------------------------------------------------------- the panel */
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
    const int x = (int)(st.touches[0].x * sx);
    const int y = (int)(st.touches[0].y * sy);
    if (!s_panel.down) {
      s_panel.down = 1;
      emit_touch(f_pressed, 15, x, y, -1);
    } else if (s_panel.x != x || s_panel.y != y) {
      emit_touch(f_moved, 15, x, y, -1);
    }
    s_panel.x = x;
    s_panel.y = y;
  } else if (s_panel.down) {
    s_panel.down = 0;
    emit_touch(f_released, 15, s_panel.x, s_panel.y, -1);
  }
}

/* ---------------------------------------------------------------- sticks
 * One touchpad per stick, sent as a touch with the touchpad flag set -- what
 * the phone's Java does. A level beyond the dead zone presses at the centre
 * projected along the axis, moving is a move, returning is a release. */
typedef struct {
  int active;
  int x, y;
} PadSlot;

static PadSlot s_pads[2];

static void pad_stick(int pad, float sx, float sy, int cx, int cy, int id) {
  const float mag = sqrtf(sx * sx + sy * sy);
  const float dead = 0.18f;
  PadSlot *p = &s_pads[pad];
  if (mag < dead) {
    if (p->active) {
      p->active = 0;
      emit_touch(f_released, id, p->x, p->y, pad);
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
    emit_touch(f_pressed, id, x, y, pad);
  } else if (x != p->x || y != p->y) {
    p->x = x;
    p->y = y;
    emit_touch(f_moved, id, x, y, pad);
  }
}

void r6_input_init(void) {
  f_pressed = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchPressed");
  f_moved = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchMoved");
  f_released = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchReleased");
  f_key_down = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeSetOnKeyDown");
  f_key_up = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeSetOnKeyUp");
  f_pad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsTouchPad");
  f_lpad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsLeftTouchPad");
  f_rpad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsRightTouchPad");
  device_mode(-1);

  const Result rc = rt_pad_setup(1, 1);
  s_pad_ready = R_SUCCEEDED(rc);
  debugPrintf("[input] touch %s, keys %s, pad setup %s\n", f_pressed ? "ok" : "MISSING",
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
    pad_stick(0, sticks[0], sticks[1], LPAD_CX, LPAD_CY, 0);
    pad_stick(1, sticks[2], sticks[3], RPAD_CX, RPAD_CY, 1);
  }
  panel_poll();
}

void r6_input_shutdown(void) {
  if (s_panel.down) {
    s_panel.down = 0;
    emit_touch(f_released, 15, s_panel.x, s_panel.y, -1);
  }
  for (int i = 0; i < 2; i++)
    if (s_pads[i].active) {
      s_pads[i].active = 0;
      emit_touch(f_released, i, s_pads[i].x, s_pads[i].y, i);
    }
}
