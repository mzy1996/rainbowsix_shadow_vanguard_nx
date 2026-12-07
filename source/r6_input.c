/* r6_input.c -- the Switch controller driving the phone's on-screen HUD.
 *
 * The Xperia Play build was played with the HUD you can see on screen: a
 * movement stick at the bottom left, a camera drag area in the middle, and
 * buttons at the corners (weapon at the top right, grenade on the right,
 * crouch bottom left, sprint bottom centre, aim bottom right). Its Java layer
 * forwarded every one of them as an ordinary screen touch
 * (Game.nativeTouchPressed/Moved/Released(x, y, pointerId), with
 * Game.nativeIsTouchPad cleared), which the engine turns into a mouse event
 * the HUD handles.
 *
 * So the port does the same: every Switch button becomes a touch at the HUD
 * control it stands for, in the engine's 854x480 pixels. No key codes and no
 * touchpad flags are sent any more -- this build's on-screen HUD is the
 * whole interface.
 *
 *   left stick        movement stick      (drag around STICK_X/Y)
 *   right stick       camera              (drag around CAMERA_X/Y)
 *   ZR                fire                (hold on the gameplay area)
 *   ZL                aim / scope         (hold the bottom-right button)
 *   B                 sprint              (hold the bottom-centre button)
 *   A                 crouch              (tap the bottom-left button)
 *   Y                 reload              (tap the weapon icon, top right)
 *   R                 grenade throw       (tap the grenade icon)
 *   D-pad left/right  previous/next gun   (swipe the weapon icon)
 *   D-pad up/down     grenade up/down     (swipe the grenade icon)
 *
 * The coordinates come from the HUD layout and are all in config.ini
 * ([controls]), so a control that sits a few pixels off can be fixed without
 * rebuilding. MIT.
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

/* The engine's space. */
#define ENG_W 854
#define ENG_H 480

/* Touch ids: the phone used the MotionEvent pointer id, and the engine keys
 * its touch slots off it, so each gesture keeps its own. */
enum { ID_STICK = 0, ID_CAMERA = 1, ID_PANEL = 9, ID_FIRE = 10, ID_AIM = 11,
       ID_SPRINT = 12, ID_WEAPON = 13, ID_GRENADE = 14, ID_CROUCH = 15, ID_SWIPE = 16 };

typedef void (*fn_touch)(void *env, void *thiz, int x, int y, int id);
typedef void (*fn_key)(void *env, void *thiz, int keycode);
static fn_touch f_pressed, f_moved, f_released;
/* Clears the touchpad flag: every event here is an ordinary screen touch. */
static fn_key f_pad_set, f_lpad_set, f_rpad_set;

/* One PadState per slot: re-initialising a single one twice a frame made the
 * second read come back empty, so the sticks flickered between "deflected"
 * and "centred" and re-pressed the HUD every other frame. */
static PadState s_pads[2];
static int s_pad_ready;
static u64 s_prev_buttons;

/* ------------------------------------------------------------ touch out */
static int s_live[32]; /* which ids are down, so nothing is sent blind */

static void t_move(int id, int x, int y);

static void set_screen_mode(void) {
  static int done;
  if (done)
    return;
  done = 1;
  if (f_pad_set)
    f_pad_set(g_jni_env, g_r6_cls_game, 0);
  if (f_lpad_set)
    f_lpad_set(g_jni_env, g_r6_cls_game, -1);
  if (f_rpad_set)
    f_rpad_set(g_jni_env, g_r6_cls_game, -1);
}

static void t_down(int id, int x, int y) {
  if (!f_pressed)
    return;
  if (s_live[id & 31]) { /* already down: this is a move, not a new press */
    t_move(id, x, y);
    return;
  }
  set_screen_mode();
  s_live[id & 31] = 1;
  static unsigned seen;
  if (seen < 24) {
    seen++;
    debugPrintf("[input] touch %d down at %d,%d\n", id, x, y);
  }
  f_pressed(g_jni_env, g_r6_cls_game, x, y, id);
}

static void t_move(int id, int x, int y) {
  if (!f_moved || !s_live[id & 31])
    return;
  set_screen_mode();
  f_moved(g_jni_env, g_r6_cls_game, x, y, id);
}

static void t_up(int id, int x, int y) {
  if (!f_released || !s_live[id & 31])
    return;
  set_screen_mode();
  s_live[id & 31] = 0;
  f_released(g_jni_env, g_r6_cls_game, x, y, id);
}

/* ------------------------------------------------------------- tweens
 * A tap or a swipe is a short scripted gesture: down, a few moves, up. The
 * engine resolves a tap on the release, so the up has to land on the point
 * that was pressed. */
typedef struct {
  int active;
  int id, kind; /* 1 tap, 2 swipe */
  int t, total;
  int x0, y0, x1, y1;
} Tween;

#define NTWEEN 6
static Tween s_tw[NTWEEN];

static void tween_start(int id, int kind, int x0, int y0, int x1, int y1, int frames) {
  for (int i = 0; i < NTWEEN; i++)
    if (!s_tw[i].active) {
      s_tw[i].active = 1;
      s_tw[i].id = id;
      s_tw[i].kind = kind;
      s_tw[i].t = 0;
      s_tw[i].total = frames < 2 ? 2 : frames;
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
    if (!w->active)
      continue;
    if (w->t == 0) {
      t_down(w->id, w->x0, w->y0);
    } else if (w->t >= w->total) {
      t_up(w->id, w->x1, w->y1);
      w->active = 0;
      continue;
    } else if (w->kind == 2) {
      const float f = (float)w->t / (float)w->total;
      t_move(w->id, (int)(w->x0 + (w->x1 - w->x0) * f), (int)(w->y0 + (w->y1 - w->y0) * f));
    }
    w->t++;
  }
}

static void tap(int id, int x, int y) { tween_start(id, 1, x, y, x, y, 4); }
static void swipe(int id, int x, int y, int dx, int dy) {
  tween_start(id, 2, x, y, x + dx, y + dy, 6);
}

/* -------------------------------------------------------------- sticks
 * Both sticks are drags. The left one holds a touch inside the movement
 * circle; the right one walks a touch across the camera area and lifts and
 * re-presses at the far edge (a jump would read as one enormous swipe). */
typedef struct {
  int active;
  int x, y;
  int ramp; /* movement stick: frames left of the ramp to the target */
  float fx, fy; /* the float cursor */
} Drag;

static Drag s_move, s_cam;

static int clamp_i(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void stick_move(float sx, float sy) {
  Drag *d = &s_move;
  const float dz = g_r6_cfg.deadzone;
  /* The engine walks forward when the touch sits BELOW the stick's base, and
   * the pad reports "pushed away" as a negative y, so the plain
   * ty = base - sy * r already lands below the base for a forward push.
   * [controls] invert_move_y exists to flip it on a pad that reports the
   * axis the other way round; it is off by default. */
  const float raw_sy = sy;
  if (g_r6_cfg.invert_move_y)
    sy = -sy;
  const float mag = sqrtf(sx * sx + sy * sy);
  /* Release a little below the engage threshold: a stick resting on the edge
   * would otherwise chatter between press and release every frame. */
  const float off = dz * 0.7f;
  /* The HUD's stick floats: the engine puts its base where the finger lands
   * (the screenshot shows the base following the press), so the press has to
   * be at the base and the deflection is the move that follows it. Pressing
   * at the deflected point made the base land there and the delta came out
   * zero -- the character never walked. */
  if (d->active ? mag < off : mag < dz) {
    if (d->active) {
      d->active = 0;
      t_up(ID_STICK, d->x, d->y);
    }
    return;
  }
  const int tx = clamp_i(g_r6_cfg.stick_x + (int)(sx * (float)g_r6_cfg.stick_r), 0, ENG_W - 1);
  const int ty = clamp_i(g_r6_cfg.stick_y - (int)(sy * (float)g_r6_cfg.stick_r), 0, ENG_H - 1);
  {
    static unsigned n;
    if ((n++ % 30) == 0)
      debugPrintf("[stick] axes %.2f,%.2f (raw %.2f) -> move %d,%d (base %d,%d)\n", (double)sx, (double)sy, (double)raw_sy, tx,
                  ty, g_r6_cfg.stick_x, g_r6_cfg.stick_y);
  }
  if (!d->active) {
    d->active = 1;
    /* down at the base, then walk to the deflection: the engine reads the
     * motion of the touch, so one jump can be missed where a short ramp is
     * not. */
    d->x = g_r6_cfg.stick_x;
    d->y = g_r6_cfg.stick_y;
    d->fx = (float)d->x;
    d->fy = (float)d->y;
    t_down(ID_STICK, d->x, d->y);
    d->ramp = 3;
  }
  if (d->ramp > 0) {
    d->fx += ((float)tx - d->fx) / (float)d->ramp;
    d->fy += ((float)ty - d->fy) / (float)d->ramp;
    d->ramp--;
    const int rx = clamp_i((int)d->fx, 0, ENG_W - 1);
    const int ry = clamp_i((int)d->fy, 0, ENG_H - 1);
    if (rx != d->x || ry != d->y) {
      d->x = rx;
      d->y = ry;
      t_move(ID_STICK, rx, ry);
    }
    if (d->ramp == 0) {
      d->x = tx;
      d->y = ty;
      t_move(ID_STICK, tx, ty);
    }
  } else if (tx != d->x || ty != d->y) {
    d->x = tx;
    d->y = ty;
    t_move(ID_STICK, tx, ty);
  }
}

static void stick_look(float sx, float sy) {
  Drag *d = &s_cam;
  const float dz = g_r6_cfg.deadzone;
  if (g_r6_cfg.invert_y)
    sy = -sy;
  const float mag = sqrtf(sx * sx + sy * sy);
  const float off = dz * 0.7f;
  if (d->active ? mag < off : mag < dz) {
    if (d->active) {
      d->active = 0;
      t_up(ID_CAMERA, d->x, d->y);
    }
    return;
  }
  const int cx = g_r6_cfg.camera_x, cy = g_r6_cfg.camera_y, r = g_r6_cfg.camera_r;
  if (!d->active) {
    d->active = 1;
    d->fx = (float)cx;
    d->fy = (float)cy;
    d->x = cx;
    d->y = cy;
    t_down(ID_CAMERA, cx, cy);
    /* The press itself must be followed by motion, or a fast flick is lost. */
    t_move(ID_CAMERA, cx, cy);
  }
  const float step = 12.0f * g_r6_cfg.look_sensitivity;
  d->fx += sx * step;
  d->fy -= sy * step;
  int wrapped = 0;
  if (d->fx > (float)(cx + r)) {
    d->fx = (float)(cx - r);
    wrapped = 1;
  } else if (d->fx < (float)(cx - r)) {
    d->fx = (float)(cx + r);
    wrapped = 1;
  }
  if (d->fy > (float)(cy + r)) {
    d->fy = (float)(cy - r);
    wrapped = 1;
  } else if (d->fy < (float)(cy - r)) {
    d->fy = (float)(cy + r);
    wrapped = 1;
  }
  const int x = clamp_i((int)d->fx, 0, ENG_W - 1);
  const int y = clamp_i((int)d->fy, 0, ENG_H - 1);
  if (wrapped) {
    t_up(ID_CAMERA, d->x, d->y);
    t_down(ID_CAMERA, x, y);
  } else if (x != d->x || y != d->y) {
    t_move(ID_CAMERA, x, y);
  }
  d->x = x;
  d->y = y;
}

/* -------------------------------------------------------------- buttons
 * Held buttons keep a touch down for as long as they are held; the rest are
 * taps or swipes fired on the press edge. */
typedef struct {
  int id;
  int down;
  int x, y;
} Hold;

static Hold s_holds[4]; /* fire, aim, sprint, and one spare */

static void hold_set(Hold *h, int id, int x, int y, int want) {
  if (want && !h->down) {
    h->down = 1;
    h->id = id;
    h->x = x;
    h->y = y;
    t_down(id, x, y);
  } else if (!want && h->down) {
    h->down = 0;
    t_up(h->id, h->x, h->y);
  }
}

static void release_all(void) {
  for (int i = 0; i < 32; i++)
    if (s_live[i])
      t_up(i, 0, 0);
  memset(&s_move, 0, sizeof s_move);
  memset(&s_cam, 0, sizeof s_cam);
  for (unsigned i = 0; i < sizeof s_holds / sizeof s_holds[0]; i++)
    s_holds[i].down = 0;
  for (int i = 0; i < NTWEEN; i++)
    s_tw[i].active = 0;
}

/* --------------------------------------------------------------- panel */
static int s_panel_down, s_panel_x, s_panel_y;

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
    if (!s_panel_down) {
      s_panel_down = 1;
      t_down(ID_PANEL, x, y);
    } else if (x != s_panel_x || y != s_panel_y) {
      t_move(ID_PANEL, x, y);
    }
    s_panel_x = x;
    s_panel_y = y;
  } else if (s_panel_down) {
    s_panel_down = 0;
    t_up(ID_PANEL, s_panel_x, s_panel_y);
  }
}

/* ------------------------------------------------------------------ api */
void r6_input_init(void) {
  f_pressed = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchPressed");
  f_moved = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchMoved");
  f_released = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchReleased");
  f_pad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsTouchPad");
  f_lpad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsLeftTouchPad");
  f_rpad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsRightTouchPad");
  set_screen_mode();

  const Result rc = rt_pad_setup(1, 1);
  s_pad_ready = R_SUCCEEDED(rc);
  debugPrintf("[input] touch %s, pad setup %s (HUD touches, no key codes)\n",
              f_pressed ? "ok" : "MISSING", s_pad_ready ? "ok" : "failed");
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
  /* A gesture that was running when the game lost the focus would leave a
   * touch down forever; the pause menu is exactly that case. */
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
  const u64 released = ~buttons & s_prev_buttons;
  s_prev_buttons = buttons;

  /* Sliders first, so the camera gets its motion this frame. */
  stick_move(sticks[0], sticks[1]);
  stick_look(sticks[2], sticks[3]);

  hold_set(&s_holds[0], ID_FIRE, g_r6_cfg.fire_x, g_r6_cfg.fire_y,
           !!(buttons & HidNpadButton_ZR));
  hold_set(&s_holds[1], ID_AIM, g_r6_cfg.aim_x, g_r6_cfg.aim_y, !!(buttons & HidNpadButton_ZL));
  hold_set(&s_holds[2], ID_SPRINT, g_r6_cfg.sprint_x, g_r6_cfg.sprint_y,
           !!(buttons & HidNpadButton_B));

  if (pressed & HidNpadButton_A)
    tap(ID_CROUCH, g_r6_cfg.crouch_x, g_r6_cfg.crouch_y);
  if (pressed & HidNpadButton_Y)
    tap(ID_WEAPON, g_r6_cfg.weapon_x, g_r6_cfg.weapon_y);
  if (pressed & HidNpadButton_R)
    tap(ID_GRENADE, g_r6_cfg.grenade_x, g_r6_cfg.grenade_y);
  if (pressed & HidNpadButton_Left)
    swipe(ID_SWIPE, g_r6_cfg.weapon_x, g_r6_cfg.weapon_y, -40, 0);
  if (pressed & HidNpadButton_Right)
    swipe(ID_SWIPE, g_r6_cfg.weapon_x, g_r6_cfg.weapon_y, 40, 0);
  if (pressed & HidNpadButton_Up)
    swipe(ID_SWIPE, g_r6_cfg.grenade_x, g_r6_cfg.grenade_y, 0, -40);
  if (pressed & HidNpadButton_Down)
    swipe(ID_SWIPE, g_r6_cfg.grenade_x, g_r6_cfg.grenade_y, 0, 40);
  (void)released;

  tween_tick();
  panel_poll();
}

void r6_input_shutdown(void) { release_all(); }
