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

/* The touchpad centres and radius come from config.ini ([controls]); the
 * defaults are the phone's: the left nub under the screen's left edge, the
 * right one under the right edge, in the engine's 854x480 space. */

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
#define K_MENU 82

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

/* The Xperia Play's face buttons are the PlayStation cluster: X (cross) at
 * the bottom, O (circle) at the right, square at the left, triangle on top --
 * reported as BUTTON_A / B / X / Y. Two ways to put them on the Switch:
 *
 *   xperia   positions match the phone: Switch A (right) = O, B (bottom) =
 *            X, X (top) = triangle, Y (left) = square
 *   nintendo labels match: A = X, B = O, X = square, Y = triangle
 *
 * [controls] button_layout picks one; xperia is the faithful default.
 */
typedef struct {
  const u64 button;
  const int xperia, nintendo;
} KeyMap;

static const KeyMap k_keys[] = {
    {HidNpadButton_A, K_BUTTON_B, K_BUTTON_A},
    {HidNpadButton_B, K_BUTTON_A, K_BUTTON_B},
    {HidNpadButton_X, K_BUTTON_Y, K_BUTTON_X},
    {HidNpadButton_Y, K_BUTTON_X, K_BUTTON_Y},
    /* Shoulders and triggers both do the phone's L1/R1: those are the only
     * gamepad keys notifyKeyPressed knows (aim and fire). */
    {HidNpadButton_L, K_BUTTON_L1, K_BUTTON_L1},
    {HidNpadButton_R, K_BUTTON_R1, K_BUTTON_R1},
    {HidNpadButton_ZL, K_BUTTON_L1, K_BUTTON_L1},
    {HidNpadButton_ZR, K_BUTTON_R1, K_BUTTON_R1},
    {HidNpadButton_Up, K_DPAD_UP, K_DPAD_UP},
    {HidNpadButton_Down, K_DPAD_DOWN, K_DPAD_DOWN},
    {HidNpadButton_Left, K_DPAD_LEFT, K_DPAD_LEFT},
    {HidNpadButton_Right, K_DPAD_RIGHT, K_DPAD_RIGHT},
    {HidNpadButton_Plus, K_BUTTON_START, K_BUTTON_START},
    {HidNpadButton_Minus, K_BUTTON_SELECT, K_BUTTON_SELECT},
    {HidNpadButton_StickL, K_BACK, K_BACK},
    {HidNpadButton_StickR, K_MENU, K_MENU},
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

static void emit_key(int key, int down);

/* Two physical buttons can send the same key (L and ZL are both L1), so the
 * state is reference counted: the engine sees one press and one release. */
static int s_key_refs[256];

static void key_event(int key, int down) {
  if (key < 0 || key > 255)
    return;
  if (down) {
    if (s_key_refs[key]++ == 0)
      emit_key(key, 1);
  } else if (s_key_refs[key] > 0) {
    if (--s_key_refs[key] == 0)
      emit_key(key, 0);
  }
}

static void emit_key(int key, int down) {
  static unsigned seen;
  if (seen < 16) {
    seen++;
    debugPrintf("[input] key %d %s\n", key, down ? "down" : "up");
  }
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
 * Both sticks are the phone's touchpads: a touch with the touchpad flag set
 * (device_mode(0/1)), at pixel coordinates in the engine's 854x480 screen.
 *
 *   left  always "pad": the touch sits at centre + deflection * radius, so
 *         the engine reads an analog position, like the phone's nub.
 *   right "pad" as above, or "drag": the touch keeps moving while the stick
 *         is held (the engine reads motion), lifting and re-pressing at the
 *         opposite edge when it reaches one, so the camera turns for as long
 *         as the stick is held. */
typedef struct {
  int active;
  int x, y;
} PadSlot;

static PadSlot s_pads[2];
static float s_drag_x, s_drag_y; /* the drag cursor, engine pixels */

static int clamp_i(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void stick_move(float sx, float sy) {
  const int cx = g_r6_cfg.move_pad_x, cy = g_r6_cfg.move_pad_y;
  const int r = g_r6_cfg.pad_radius;
  PadSlot *p = &s_pads[0];
  if (sx * sx + sy * sy < g_r6_cfg.deadzone * g_r6_cfg.deadzone) {
    if (p->active) {
      p->active = 0;
      emit_touch(f_released, 0, p->x, p->y, 0);
    }
    return;
  }
  const int x = clamp_i(cx + (int)(sx * (float)r), 0, 853);
  const int y = clamp_i(cy - (int)(sy * (float)r), 0, 479);
  if (!p->active) {
    p->active = 1;
    p->x = x;
    p->y = y;
    debugPrintf("[input] move pad press at %d,%d (%.2f,%.2f)\n", x, y, sx, sy);
    emit_touch(f_pressed, 0, x, y, 0);
  } else if (x != p->x || y != p->y) {
    p->x = x;
    p->y = y;
    emit_touch(f_moved, 0, x, y, 0);
  }
}

static void stick_look(float sx, float sy) {
  const int cx = g_r6_cfg.look_pad_x, cy = g_r6_cfg.look_pad_y;
  const int r = g_r6_cfg.pad_radius;
  const float mag2 = sx * sx + sy * sy;
  PadSlot *p = &s_pads[1];
  if (g_r6_cfg.invert_y)
    sy = -sy;
  if (mag2 < g_r6_cfg.deadzone * g_r6_cfg.deadzone) {
    if (p->active) {
      p->active = 0;
      emit_touch(f_released, 1, p->x, p->y, 1);
    }
    return;
  }
  if (g_r6_cfg.look_mode) {
    /* pad: the position is the input */
    const int x = clamp_i(cx + (int)(sx * (float)r), 0, 853);
    const int y = clamp_i(cy - (int)(sy * (float)r), 0, 479);
    if (!p->active) {
      p->active = 1;
      p->x = x;
      p->y = y;
      debugPrintf("[input] look pad press at %d,%d (%.2f,%.2f)\n", x, y, sx, sy);
      emit_touch(f_pressed, 1, x, y, 1);
    } else if (x != p->x || y != p->y) {
      p->x = x;
      p->y = y;
      emit_touch(f_moved, 1, x, y, 1);
    }
    return;
  }
  /* drag: advance the cursor, re-pressing at the far edge on a wrap */
  const float step = 10.0f * g_r6_cfg.look_sensitivity;
  if (!p->active) {
    p->active = 1;
    s_drag_x = (float)cx;
    s_drag_y = (float)cy;
    p->x = cx;
    p->y = cy;
    debugPrintf("[input] look drag press at %d,%d\n", cx, cy);
    emit_touch(f_pressed, 1, cx, cy, 1);
    return;
  }
  s_drag_x += sx * step;
  s_drag_y -= sy * step;
  int wrapped = 0;
  if (s_drag_x > (float)(cx + r)) {
    s_drag_x = (float)(cx - r);
    wrapped = 1;
  } else if (s_drag_x < (float)(cx - r)) {
    s_drag_x = (float)(cx + r);
    wrapped = 1;
  }
  if (s_drag_y > (float)(cy + r)) {
    s_drag_y = (float)(cy - r);
    wrapped = 1;
  } else if (s_drag_y < (float)(cy - r)) {
    s_drag_y = (float)(cy + r);
    wrapped = 1;
  }
  const int x = clamp_i((int)s_drag_x, 0, 853);
  const int y = clamp_i((int)s_drag_y, 0, 479);
  if (wrapped) {
    /* a jump would read as one enormous swipe: lift and put it down again */
    emit_touch(f_released, 1, p->x, p->y, 1);
    emit_touch(f_pressed, 1, x, y, 1);
  } else {
    emit_touch(f_moved, 1, x, y, 1);
  }
  p->x = x;
  p->y = y;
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

/* The controller can be in player 1's slot (docked Pro Controller) or in the
 * handheld slot (the Joy-Cons on the console); rt_pad_slot(0) reads only the
 * first, so both are read and merged. This is the bug the sibling ports hit:
 * in handheld mode every button read 0. */
static void read_slot(int slot, u64 *buttons, float sticks[4]) {
  rt_pad_slot(&s_pad, slot);
  padUpdate(&s_pad);
  float st[4] = {0, 0, 0, 0};
  const u64 b = rt_pad_read(&s_pad, st);
  *buttons |= b;
  for (int i = 0; i < 4; i++)
    if (fabsf(st[i]) > fabsf(sticks[i]))
      sticks[i] = st[i];
}

void r6_input_poll(void) {
  if (s_pad_ready) {
    u64 buttons = 0;
    float sticks[4] = {0, 0, 0, 0};
    read_slot(0, &buttons, sticks);
    read_slot(RT_PAD_HANDHELD, &buttons, sticks);
    const u64 pressed = buttons & ~s_prev_buttons;
    const u64 released = ~buttons & s_prev_buttons;
    for (unsigned i = 0; i < sizeof k_keys / sizeof k_keys[0]; i++) {
      const int key = g_r6_cfg.button_layout ? k_keys[i].nintendo : k_keys[i].xperia;
      if (pressed & k_keys[i].button)
        key_event(key, 1);
      if (released & k_keys[i].button)
        key_event(key, 0);
    }
    s_prev_buttons = buttons;
    stick_move(sticks[0], sticks[1]);
    stick_look(sticks[2], sticks[3]);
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
