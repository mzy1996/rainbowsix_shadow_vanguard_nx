/* r6_input.c -- Switch controller driving the game's on-screen HUD.
 *
 * Disassembling librainbowsix.so and parsing data/menus/HUD1.array resolved
 * the two long-standing HUD bugs:
 *
 *   1. Fire (ZR): the HUD's `Fire` button (pos480 = 410,250, circular detect
 *      zone diameter 90; turret HUD pos480 = 380,245, diameter 60) runs
 *      sa_fire_button.graphml, which emits HUD Event 0 on single tap and every
 *      frame while held for automatic weapons. In Hud::UpdateActions (0x28f150)
 *      the engine checks `nativeIsSlideEnable() == 0` before honouring Event 0
 *      (and likewise Event 71 for `run_button` at 0x28ec20): when the Xperia
 *      Play gamepad slider was marked open (1), Event 0 was discarded after the
 *      button animated. Keeping `nativeIsSlideEnable(0)` and `nativeIsTouchPad(0)`
 *      lets the native HUD Fire button handle both single shots and sustained
 *      automatic fire at (712,372), while ZL (`iron_sight_zone`, 828,461) stays
 *      independent so aiming down sights and shooting work simultaneously.
 *
 *   2. Crouch (A): in HUD1.array, `crouch` (child #26, pos480 = 24,291,
 *      resolved detect box 83x99 -> x [-17..65], y [242..340]) precedes
 *      `move_dead_zone` (child #28, pos480 = 70,250, size 140+150 -> resolved
 *      circular detect diameter 162 -> radius 81), which feeds `Thumbstick_move`.
 *      MenuControl::CollideTouchPoint (0x298638) iterates all children without
 *      breaking (`if (hit) result = hit`), so `move_dead_zone` steals every
 *      point within radius 81 of (70,250) -- including (25,448), (43,437), and
 *      (60,466) -- turning crouch presses into a bottom-left stick drag.
 *      Engine pixel (10,472) -> pos480 (5,314) lies well inside `crouch`'s box
 *      (|5-24|=19<=41, |314-291|=23<=49) and outside `move_dead_zone`
 *      (distance 91.2 > 81), so CollideCursor selects `crouch` 100% of the time.
 *
 * Every coordinate remains configurable in config.ini ([controls]). MIT.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <switch.h>

#include "jni.h"
#include "r6.h"
#include "rt_applet.h"
#include "rt_pad.h"
#include "util.h"

#define ENG_W g_r6_cfg.engine_w
#define ENG_H g_r6_cfg.engine_h
#define MAX_POINTERS 8

typedef void (*fn_touch)(void *env, void *thiz, int x, int y, int id);
typedef void (*fn_key)(void *env, void *thiz, int keycode);

static fn_touch f_pressed, f_moved, f_released;
static fn_key f_slide_en, f_slide_ch, f_pad_set, f_lpad_set, f_rpad_set;

static PadState s_pads[2];
static int s_pad_ready;
static u64 s_prev_buttons;
static int g_log;

/* ------------------------------------------------------------- pointers
 * Each active synthetic finger gets the lowest free pointer ID from 0 up,
 * matching Android MotionEvent pointer numbering. */
typedef struct {
  int live;
  int id;
  int x, y;
} Touch;

static int s_id_used[MAX_POINTERS];

static void set_screen_mode(void) {
  static int done;
  if (!done) {
    done = 1;
    if (f_slide_en)
      f_slide_en(g_jni_env, g_r6_cls_game, 0);
    if (f_slide_ch)
      f_slide_ch(g_jni_env, g_r6_cls_game, 0);
    if (f_lpad_set)
      f_lpad_set(g_jni_env, g_r6_cls_game, -1);
    if (f_rpad_set)
      f_rpad_set(g_jni_env, g_r6_cls_game, -1);
  }
  if (f_pad_set)
    f_pad_set(g_jni_env, g_r6_cls_game, 0);
}

static int id_alloc(void) {
  for (int i = 0; i < MAX_POINTERS; i++)
    if (!s_id_used[i]) {
      s_id_used[i] = 1;
      return i;
    }
  return -1;
}

static void id_free(int id) {
  if (id >= 0 && id < MAX_POINTERS)
    s_id_used[id] = 0;
}

static void touch_begin(Touch *t, int x, int y) {
  if (!f_pressed || t->live)
    return;
  const int id = id_alloc();
  if (id < 0)
    return;
  set_screen_mode();
  t->live = 1;
  t->id = id;
  t->x = x;
  t->y = y;
  static unsigned seen;
  if (g_log || seen < 24) {
    seen++;
    debugPrintf("[touch] down id %d at %d,%d\n", id, x, y);
  }
  f_pressed(g_jni_env, g_r6_cls_game, x, y, id);
}

static void touch_move(Touch *t, int x, int y) {
  if (!t->live || !f_moved || (x == t->x && y == t->y))
    return;
  if (g_log) {
    static unsigned mv;
    if ((mv++ & 15) == 0)
      debugPrintf("[touch] move id %d to %d,%d\n", t->id, x, y);
  }
  set_screen_mode();
  t->x = x;
  t->y = y;
  f_moved(g_jni_env, g_r6_cls_game, x, y, t->id);
}

static void touch_end(Touch *t) {
  if (!t->live)
    return;
  set_screen_mode();
  if (g_log)
    debugPrintf("[touch] up   id %d at %d,%d\n", t->id, t->x, t->y);
  if (f_released)
    f_released(g_jni_env, g_r6_cls_game, t->x, t->y, t->id);
  id_free(t->id);
  t->live = 0;
}

/* ------------------------------------------------------------- gestures */
typedef struct {
  Touch t;
  int kind; /* 1 tap, 2 swipe */
  int step, steps;
  int x0, y0, x1, y1;
} Tween;

#define NTWEEN 6
static Tween s_tw[NTWEEN];

static void tween_start(int kind, int x0, int y0, int x1, int y1, int steps) {
  for (int i = 0; i < NTWEEN; i++) {
    if (s_tw[i].kind)
      continue;
    s_tw[i].kind = kind;
    s_tw[i].step = 0;
    s_tw[i].steps = steps < 2 ? 2 : steps;
    s_tw[i].x0 = x0;
    s_tw[i].y0 = y0;
    s_tw[i].x1 = x1;
    s_tw[i].y1 = y1;
    return;
  }
}

static void tween_tick(void) {
  for (int i = 0; i < NTWEEN; i++) {
    Tween *w = &s_tw[i];
    if (!w->kind)
      continue;
    if (w->step == 0) {
      touch_begin(&w->t, w->x0, w->y0);
    } else if (w->step >= w->steps) {
      touch_end(&w->t);
      w->kind = 0;
      continue;
    } else if (w->kind == 2) {
      const float f = (float)w->step / (float)w->steps;
      touch_move(&w->t, (int)(w->x0 + (w->x1 - w->x0) * f), (int)(w->y0 + (w->y1 - w->y0) * f));
    }
    w->step++;
  }
}

static void tap(int x, int y) { tween_start(1, x, y, x, y, 4); }
static void swipe(int x, int y, int dx, int dy) { tween_start(2, x, y, x + dx, y + dy, 6); }

/* --------------------------------------------------------------- sticks */
typedef struct {
  Touch t;
  float fx, fy;
  int ramp;
} Drag;

static Drag s_move, s_cam;

static int clamp_i(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void stick_move(float sx, float sy) {
  Drag *d = &s_move;
  const float dz = g_r6_cfg.deadzone;
  const float off = dz * 0.7f;
  const float mag = sqrtf(sx * sx + sy * sy);
  if (g_r6_cfg.invert_move_y)
    sy = -sy;
  if (d->t.live ? mag < off : mag < dz) {
    if (d->t.live) {
      touch_end(&d->t);
      d->ramp = 0;
    }
    return;
  }
  const int tx = clamp_i(g_r6_cfg.stick_x + (int)(sx * (float)g_r6_cfg.stick_r), 0, ENG_W - 1);
  const int ty = clamp_i(g_r6_cfg.stick_y - (int)(sy * (float)g_r6_cfg.stick_r), 0, ENG_H - 1);
  if (!d->t.live) {
    d->fx = (float)g_r6_cfg.stick_x;
    d->fy = (float)g_r6_cfg.stick_y;
    touch_begin(&d->t, g_r6_cfg.stick_x, g_r6_cfg.stick_y);
    d->ramp = 3;
  }
  if (d->ramp > 0) {
    d->fx += ((float)tx - d->fx) / (float)d->ramp;
    d->fy += ((float)ty - d->fy) / (float)d->ramp;
    d->ramp--;
    touch_move(&d->t, clamp_i((int)d->fx, 0, ENG_W - 1), clamp_i((int)d->fy, 0, ENG_H - 1));
    if (d->ramp == 0)
      touch_move(&d->t, tx, ty);
  } else {
    touch_move(&d->t, tx, ty);
  }
}

static void stick_look(float sx, float sy) {
  Drag *d = &s_cam;
  const float dz = g_r6_cfg.deadzone;
  const float off = dz * 0.7f;
  const float mag = sqrtf(sx * sx + sy * sy);
  if (g_r6_cfg.invert_y)
    sy = -sy;
  if (d->t.live ? mag < off : mag < dz) {
    if (d->t.live)
      touch_end(&d->t);
    return;
  }
  const int cx = g_r6_cfg.camera_x, cy = g_r6_cfg.camera_y, r = g_r6_cfg.camera_r;
  if (!d->t.live) {
    d->fx = (float)cx;
    d->fy = (float)cy;
    touch_begin(&d->t, cx, cy);
    touch_move(&d->t, cx, cy);
  }
  const float step = 12.0f * g_r6_cfg.look_sensitivity;
  d->fx += sx * step;
  d->fy -= sy * step;
  int wrapped = 0;
  if (d->fx > (float)(cx + r)) { d->fx = (float)(cx - r); wrapped = 1; }
  else if (d->fx < (float)(cx - r)) { d->fx = (float)(cx + r); wrapped = 1; }
  if (d->fy > (float)(cy + r)) { d->fy = (float)(cy - r); wrapped = 1; }
  else if (d->fy < (float)(cy - r)) { d->fy = (float)(cy + r); wrapped = 1; }
  const int x = clamp_i((int)d->fx, 0, ENG_W - 1);
  const int y = clamp_i((int)d->fy, 0, ENG_H - 1);
  if (wrapped) {
    touch_end(&d->t);
    touch_begin(&d->t, x, y);
  } else {
    touch_move(&d->t, x, y);
  }
}

/* -------------------------------------------------------------- buttons */
static Touch s_fire, s_aim, s_sprint, s_crouch;

static void hold(Touch *t, int x, int y, int want) {
  if (want)
    touch_begin(t, x, y);
  else
    touch_end(t);
}

static void release_all(void) {
  touch_end(&s_move.t);
  touch_end(&s_cam.t);
  touch_end(&s_fire);
  touch_end(&s_aim);
  touch_end(&s_sprint);
  touch_end(&s_crouch);
  for (int i = 0; i < NTWEEN; i++)
    if (s_tw[i].kind) {
      touch_end(&s_tw[i].t);
      s_tw[i].kind = 0;
    }
  for (int i = 0; i < MAX_POINTERS; i++)
    s_id_used[i] = 0;
}

/* --------------------------------------------------------------- panel */
static Touch s_panel;
static int s_probe_down;

static void panel_poll(void) {
  static HidTouchScreenState st;
  const int n = hidGetTouchScreenStates(&st, 1);
  int ww = 1280, wh = 720;
  r6_gl_size(&ww, &wh);
  if (ww <= 0 || wh <= 0) {
    ww = 1280;
    wh = 720;
  }
  const double sx = (double)ENG_W / (double)ww, sy = (double)ENG_H / (double)wh;
  if (n > 0 && st.count > 0) {
    const int x = clamp_i((int)(st.touches[0].x * sx), 0, ENG_W - 1);
    const int y = clamp_i((int)(st.touches[0].y * sy), 0, ENG_H - 1);
    if (g_r6_cfg.touch_probe) {
      if (!s_probe_down) {
        s_probe_down = 1;
        debugPrintf("[probe] touch at engine %d,%d (window %d,%d, scale %.3f,%.3f)\n", x, y,
                    (int)st.touches[0].x, (int)st.touches[0].y, sx, sy);
      }
      return;
    }
    if (!s_panel.live) {
      touch_begin(&s_panel, x, y);
      s_panel.x = x;
      s_panel.y = y;
    } else {
      touch_move(&s_panel, x, y);
    }
  } else if (s_panel.live) {
    touch_end(&s_panel);
  }
  if (n <= 0 || st.count <= 0)
    s_probe_down = 0;
}

/* ------------------------------------------------------------------ api */
void r6_input_init(void) {
  f_pressed = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchPressed");
  f_moved = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchMoved");
  f_released = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchReleased");
  f_slide_en = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsSlideEnable");
  f_slide_ch = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsSlideChange");
  f_pad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsTouchPad");
  f_lpad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsLeftTouchPad");
  f_rpad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsRightTouchPad");
  g_log = g_r6_cfg.input_log;
  set_screen_mode();

  const Result rc = rt_pad_setup(1, 1);
  s_pad_ready = R_SUCCEEDED(rc);
  debugPrintf("[input] touch %s, pad setup %s (HUD touches, slide=0, fire=%d,%d crouch=%d,%d)\n",
              f_pressed ? "ok" : "MISSING", s_pad_ready ? "ok" : "failed", g_r6_cfg.fire_x,
              g_r6_cfg.fire_y, g_r6_cfg.crouch_x, g_r6_cfg.crouch_y);
}

static void read_slot(int which, int slot, u64 *buttons, float sticks[4]) {
  rt_pad_slot(&s_pads[which], slot);
  padUpdate(&s_pads[which]);
  float st[4] = {0, 0, 0, 0};
  const u64 b = rt_pad_read(&s_pads[which], st);
  *buttons |= b;
  for (int i = 0; i < 4; i++)
    if (fabsf(st[i]) > fabsf(sticks[i]))
      sticks[i] = st[i];
}

void r6_input_poll(void) {
  static int was_focused = 1;
  if (rt_focused() != was_focused) {
    was_focused = rt_focused();
    release_all();
    s_prev_buttons = 0;
  }

  u64 buttons = 0;
  float sticks[4] = {0, 0, 0, 0};
  if (s_pad_ready) {
    read_slot(0, 0, &buttons, sticks);
    read_slot(1, RT_PAD_HANDHELD, &buttons, sticks);
  }
  const u64 pressed = buttons & ~s_prev_buttons;
  const u64 changed = buttons ^ s_prev_buttons;
  s_prev_buttons = buttons;

  stick_move(sticks[0], sticks[1]);
  stick_look(sticks[2], sticks[3]);

  const int fire = !!(buttons & HidNpadButton_ZR);
  const int aim = !!(buttons & HidNpadButton_ZL);
  const int sprint = !!(buttons & HidNpadButton_B);
  const int crouch = !!(buttons & HidNpadButton_A);

  if (g_log && (changed & (HidNpadButton_ZR | HidNpadButton_ZL | HidNpadButton_B | HidNpadButton_A))) {
    debugPrintf("[act] ZR=%d (%d,%d) ZL=%d (%d,%d) B=%d (%d,%d) A=%d (%d,%d)\n", fire,
                g_r6_cfg.fire_x, g_r6_cfg.fire_y, aim, g_r6_cfg.aim_x, g_r6_cfg.aim_y, sprint,
                g_r6_cfg.sprint_x, g_r6_cfg.sprint_y, crouch, g_r6_cfg.crouch_x, g_r6_cfg.crouch_y);
  }

  hold(&s_fire, g_r6_cfg.fire_x, g_r6_cfg.fire_y, fire);
  hold(&s_aim, g_r6_cfg.aim_x, g_r6_cfg.aim_y, aim);
  hold(&s_sprint, g_r6_cfg.sprint_x, g_r6_cfg.sprint_y, sprint);
  hold(&s_crouch, g_r6_cfg.crouch_x, g_r6_cfg.crouch_y, crouch);

  if (pressed & HidNpadButton_Y)
    tap(g_r6_cfg.weapon_x, g_r6_cfg.weapon_y);
  if (pressed & HidNpadButton_R)
    tap(g_r6_cfg.grenade_x, g_r6_cfg.grenade_y);
  if (pressed & HidNpadButton_Left)
    swipe(g_r6_cfg.weapon_x, g_r6_cfg.weapon_y, -40, 0);
  if (pressed & HidNpadButton_Right)
    swipe(g_r6_cfg.weapon_x, g_r6_cfg.weapon_y, 40, 0);
  if (pressed & HidNpadButton_Up)
    swipe(g_r6_cfg.grenade_x, g_r6_cfg.grenade_y, 0, -40);
  if (pressed & HidNpadButton_Down)
    swipe(g_r6_cfg.grenade_x, g_r6_cfg.grenade_y, 0, 40);

  tween_tick();
  panel_poll();
}

void r6_input_shutdown(void) { release_all(); }
