/* r6_input.c -- the Switch controller driving the phone's on-screen HUD.
 *
 * The Xperia Play build was played with the HUD you can see on screen: a
 * movement stick at the bottom left, a camera drag area in the middle, and
 * buttons at the corners (weapon top right, grenade on the right, crouch
 * bottom left, sprint bottom centre, scope bottom right). Its Java layer
 * forwarded every one of them as an ordinary screen touch, with the pointer
 * id the framework gave the finger.
 *
 * That pointer id is the important part: the engine keys its touch slots off
 * it, and a real MotionEvent numbers fingers from 0 up. The port allocates its
 * ids the same way -- the lowest free one, released when the touch lifts --
 * instead of giving each action a fixed id of its own. Fixed ids in the tens
 * were ignored by the engine, and touches sharing a slot trod on each other.
 *
 *   left stick        movement stick      (drag around stick_x/y)
 *   right stick       camera              (drag around camera_x/y)
 *   ZR                fire                (hold on the play area)
 *   ZL                aim / scope         (hold the bottom-right button)
 *   B                 sprint              (hold the bottom-centre button)
 *   A                 crouch              (tap the bottom-left button)
 *   Y                 reload              (tap the weapon icon, top right)
 *   R                 grenade throw       (tap the grenade icon)
 *   D-pad left/right  previous/next gun   (swipe the weapon icon)
 *   D-pad up/down     grenade up/down     (swipe the grenade icon)
 *
 * Every coordinate is in config.ini ([controls]), so a control that sits a few
 * pixels off is fixed without rebuilding. MIT.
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

/* The engines own screen, from config: the HUD is laid out in the games
 * 480x320 design space and scaled to this, so every touch coordinate is in
 * these pixels, not the windows. */
#define ENG_W g_r6_cfg.engine_w
#define ENG_H g_r6_cfg.engine_h
#define MAX_POINTERS 8

typedef void (*fn_touch)(void *env, void *thiz, int x, int y, int id);
typedef void (*fn_key)(void *env, void *thiz, int keycode);

static fn_touch f_pressed, f_moved, f_released;
/* The engine also has a touchpad entry: the Xperia Play had a touchpad under
 * the screen and these are what its HUD takes. A control that reacts to a
 * screen press but never acts (fire) may want them instead, so both are
 * resolved and [controls] fire_entry picks. */
static fn_touch f_pad_pressed, f_pad_moved, f_pad_released;
static fn_touch f_act_pressed, f_act_moved, f_act_released;
static fn_key f_pad_set, f_lpad_set, f_rpad_set;

static PadState s_pads[2];
static int s_pad_ready;
static u64 s_prev_buttons;

/* ------------------------------------------------------------- pointers
 * A touch is a pointer id plus where it is; the id is what the engine keys
 * its slots off, so it is allocated the way Android allocates one and given
 * back when the touch lifts. */
typedef struct {
  int live;
  int id;
  int x, y;
} Touch;

static int s_id_used[MAX_POINTERS];

/* The engine has two ways of taking a touch. With nativeIsTouchPad(0) it is a
 * plain screen press; with (1) it goes through the HUD, which hit-tests its
 * controls first and only then lets the movement stick claim the touch. The
 * bottom-left crouch button needs the second: at (25,448) it sits inside the
 * region the stick grabs, so a plain press drags the stick there instead of
 * pressing the button. The menu path needs the first, so the mode is per
 * event rather than global. */
static int s_pad_mode = -2;

static void set_pad(int mode) {
  if (!f_pad_set)
    return;
  if (s_pad_mode == mode)
    return;
  s_pad_mode = mode;
  f_pad_set(g_jni_env, g_r6_cls_game, mode);
}

static void set_screen_mode(int mode) {
  static int done;
  if (!done) {
    done = 1;
    if (f_lpad_set)
      f_lpad_set(g_jni_env, g_r6_cls_game, -1);
    if (f_rpad_set)
      f_rpad_set(g_jni_env, g_r6_cls_game, -1);
  }
  set_pad(mode);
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

static void touch_begin_pad(Touch *t, int x, int y, int mode);
static void touch_end_pad(Touch *t, int mode);

static void touch_begin(Touch *t, int x, int y) { touch_begin_pad(t, x, y, 0); }

static fn_touch g_entry_pressed, g_entry_moved, g_entry_released;

/* The engine's own HUD API. Poking the fire button with a touch has never
 * worked, but the engine exports what the button does: Gameplay::GetHud()
 * hands out the Hud, and Hud::PrepareShoot() is the trigger. Firing through
 * these needs no coordinates at all. */
typedef void *(*fn_get_hud)(void);
typedef void (*fn_hud_void)(void *);
static fn_get_hud g_get_hud;
static fn_hud_void g_prepare_shoot;
typedef void (*fn_hud_i)(void *, int);
typedef void (*fn_hud_iii)(void *, int, int, int);
typedef void (*fn_hud_name)(void *, const char *, int, int, int, int);
static fn_hud_iii g_update_action;
static fn_hud_name g_activate_by_name;
static fn_hud_i g_update_controls;
/* Application::isPressKeyFire is not a function: it is a one-byte flag in the
 * engine's .bss (0x62a7c4 in this build) that the shoot code reads every
 * frame. The phone's fire button set it; writing it is what firing is. */
static unsigned char *g_fire_flag;
static int g_log; /* [debug] input_log: trace every touch the port sends */
extern Touch s_fire; /* the hold in the button section below */

static void touch_begin_pad(Touch *t, int x, int y, int mode) {
  if (!f_pressed || t->live)
    return;
  const int id = id_alloc();
  if (id < 0)
    return;
  set_screen_mode(mode);
  t->live = 1;
  t->id = id;
  t->x = x;
  t->y = y;
  static unsigned seen;
  if (g_log || seen < 24) {
    seen++;
    debugPrintf("[touch] down id %d at %d,%d mode %d%s\n", id, x, y, mode,
                t == &s_fire ? " (fire)" : "");
  }
  if (t == &s_fire && g_entry_pressed)
    g_entry_pressed(g_jni_env, g_r6_cls_game, x, y, id);
  else
    f_pressed(g_jni_env, g_r6_cls_game, x, y, id);
}

static void touch_move(Touch *t, int x, int y) {
  if (!t->live || !f_moved || (x == t->x && y == t->y))
    return;
  if (g_log) {
    static unsigned mv;
    if ((mv++ & 7) == 0)
      debugPrintf("[touch] move id %d to %d,%d\n", t->id, x, y);
  }
  set_screen_mode(0);
  t->x = x;
  t->y = y;
  if (t == &s_fire && g_entry_moved)
    g_entry_moved(g_jni_env, g_r6_cls_game, x, y, t->id);
  else
    f_moved(g_jni_env, g_r6_cls_game, x, y, t->id);
}

static void touch_end(Touch *t) { touch_end_pad(t, 0); }

static void touch_end_pad(Touch *t, int mode) {
  if (!t->live)
    return;
  set_screen_mode(mode);
  if (g_log)
    debugPrintf("[touch] up   id %d at %d,%d mode %d%s\n", t->id, t->x, t->y, mode,
                t == &s_fire ? " (fire)" : "");
  if (t == &s_fire && g_entry_released)
    g_entry_released(g_jni_env, g_r6_cls_game, t->x, t->y, t->id);
  else if (f_released)
    f_released(g_jni_env, g_r6_cls_game, t->x, t->y, t->id);
  id_free(t->id);
  t->live = 0;
}

/* ------------------------------------------------------------- gestures
 * A tap or a swipe is a short scripted gesture: down, a few moves, up. The
 * engine resolves a tap on the release, so the up lands on the pressed point. */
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

/* --------------------------------------------------------------- sticks
 * The movement stick's base is fixed (the HUD draws it there): the touch
 * starts on the base and the deflection is the move that follows. The camera
 * walks a touch across its area and lifts and re-presses at the far edge, so
 * a long turn is a series of drags rather than one enormous swipe. */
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
  /* The engine walks forward when the touch sits below the stick's base and
   * the pad reports "pushed away" as a negative y, so the plain
   * base - sy * r lands below the base for a forward push. */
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

/* -------------------------------------------------------------- buttons
 * Held buttons keep their touch down while held. Fire is the exception: the
 * HUD's Fire control sits at the screen's centre (its record is a 90x90 box
 * at 410,250), the same place the camera drag starts, so a tap is the shot
 * and the drag is the look. ZR therefore taps, roughly eight times a second
 * while it is held, which is what an automatic weapon needs. */
Touch s_fire;
static Touch s_aim, s_sprint, s_crouch;
static int s_fire_ticks;

static void hold(Touch *t, int x, int y, int want) {
  if (want)
    touch_begin(t, x, y);
  else
    touch_end(t);
}

/* The bullet button reacts to a tap but does not shoot. A plain press leaves
 * the engine's own button handler waiting for motion, so the press is followed
 * by a one-pixel move: a tap then gets its click, a hold keeps firing, and one
 * pixel cannot drag the view. */
static int s_fire_nudged;

/* Fire sweep: the button exists (data/automat/menucontrols/sa_fire_button
 * .graphml is its state machine) but the port has not found its detect zone,
 * so [controls] fire_cycle walks a grid over the right side -- each press of
 * ZR tries the next point and logs it, and the one that shoots is the answer. */
static int fire_point(int *x, int *y) {
  /* The Fire record's own centre first, then its neighbours, then the whole
   * right side, the centre and the left side: the Java layer transformed touch
   * coordinates with Game.tx()/ty() before handing them to the engine, so the
   * zone may not be where the record says. */
  static const short grid[][2] = {
      {729, 375}, {729, 340}, {729, 410}, {780, 375}, {680, 375},
      {700, 300}, {760, 300}, {820, 300}, {640, 300}, {700, 360},
      {760, 360}, {820, 360}, {700, 420}, {760, 420}, {820, 420},
      {760, 240}, {820, 240}, {840, 400}, {840, 450}, {760, 450},
      {427, 240}, {500, 240}, {640, 240}, {600, 300}, {640, 360},
      {300, 300}, {150, 360}, {100, 240}, {250, 400}, {125, 418},
  };
  static unsigned pick;
  if (!g_r6_cfg.fire_cycle) {
    *x = g_r6_cfg.fire_x;
    *y = g_r6_cfg.fire_y;
    return 0;
  }
  const int n = (int)(sizeof(grid) / sizeof(grid[0]));
  const int idx = (int)(pick % n);
  *x = grid[idx][0];
  *y = grid[idx][1];
  pick++;
  return idx + 1;
}

static int g_fire_native;

static void fire_native(int want) {
  if (!g_fire_native)
    return;
  /* fire_native = 9 tries a different engine entry on each press, so one test
   * run covers them all; the log says which one this press used. */
  static int mode;
  if (want && g_fire_native == 9) {
    mode = (mode + 1) % 6;
    debugPrintf("[hud] fire strategy %d of 6\n", mode);
  }
  const int m = g_fire_native == 9 ? mode : g_fire_native - 1;
  void *hud = g_get_hud ? g_get_hud() : 0;

  switch (m) {
  case 0:
    if (g_fire_flag)
      *g_fire_flag = want ? 1 : 0;
    break;
  case 1:
    if (want && g_prepare_shoot && hud)
      g_prepare_shoot(hud);
    break;
  case 2:
    if (g_update_action && hud)
      g_update_action(hud, 0, want ? 1 : 0, 0);
    break;
  case 3:
    if (g_activate_by_name && hud)
      g_activate_by_name(hud, want ? "Fire" : "Fire", want ? 1 : 0, 0, 0, 0);
    break;
  case 4:
    if (g_update_controls && hud)
      g_update_controls(hud, want ? 1 : 0);
    break;
  default:
    if (g_activate_by_name && hud)
      g_activate_by_name(hud, "Fire2", want ? 1 : 0, 0, 1, 0);
    break;
  }
  static unsigned n;
  if (want && n < 20) {
    n++;
    debugPrintf("[hud] fire want=1 strategy %d (hud %p, mode %d)\n", m, hud, g_fire_native);
  }
}

static void fire_held(int want) {
  if (!want) {
    s_fire_nudged = 0;
    touch_end_pad(&s_fire, 1);
    return;
  }
  if (!s_fire.live) {
    int fx = g_r6_cfg.fire_x, fy = g_r6_cfg.fire_y;
    const int idx = fire_point(&fx, &fy);
    if (idx)
      debugPrintf("[sweep] fire point %d at %d,%d\n", idx, fx, fy);
    touch_begin_pad(&s_fire, fx, fy, 1);
    s_fire_nudged = 0;
    s_fire_ticks = 0;
    return;
  }
  if (!s_fire_nudged) {
    s_fire_nudged = 1;
    touch_move(&s_fire, s_fire.x + 1, s_fire.y);
  }
  /* While sweeping, each press is a tap: the fire button's own state machine
   * (sa_fire_button.graphml: Idle -> SelectSingleShoot -> Shooting -> EndFire)
   * resolves a single shot on the release. */
  if (g_r6_cfg.fire_cycle && ++s_fire_ticks >= 3) {
    s_fire_ticks = 0;
    s_fire_nudged = 0;
    touch_end_pad(&s_fire, 1);
  }
}

static void release_all(void) {
  touch_end(&s_move.t);
  touch_end(&s_cam.t);
  touch_end(&s_fire);
  touch_end(&s_crouch);
  touch_end(&s_aim);
  touch_end(&s_sprint);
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
      /* Calibration: say where the touch lands in the engine's own pixels and
       * send nothing, so a control can be measured without the game reacting.
       * A press is logged once; the [probe] line is what fire_x/fire_y (and
       * the rest) are filled from. */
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
  g_log = g_r6_cfg.input_log;
  g_fire_native = g_r6_cfg.fire_native;
  g_get_hud = (fn_get_hud)so_try_find_addr_rx(&g_r6_mod, "_ZN8Gameplay6GetHudEv");
  g_prepare_shoot = (fn_hud_void)so_try_find_addr_rx(&g_r6_mod, "_ZN3Hud12PrepareShootEv");
  g_update_action = (fn_hud_iii)so_try_find_addr_rx(&g_r6_mod, "_ZN3Hud18UpdateActionButtonEiii");
  g_activate_by_name = (fn_hud_name)so_try_find_addr_rx(&g_r6_mod, "_ZN3Hud20ActivateButtonByNameEPKcbbib");
  g_update_controls = (fn_hud_i)so_try_find_addr_rx(&g_r6_mod, "_ZN3Hud14UpdateControlsEib");
  {
    void *flag = (void *)so_try_find_addr_rx(&g_r6_mod, "_ZN11Application14isPressKeyFireE");
    if (!flag)
      flag = (void *)((uintptr_t)g_r6_mod.load_virtbase + 0x62a7c4u);
    g_fire_flag = (unsigned char *)flag;
  }
  debugPrintf("[hud] engine API: GetHud %s PrepareShoot %s UpdateActionButton %s",
              g_get_hud ? "ok" : "missing", g_prepare_shoot ? "ok" : "missing",
              g_update_action ? "ok" : "missing");
  debugPrintf(" ActivateButtonByName %s UpdateControls %s flag %p (mode %d)\n",
              g_activate_by_name ? "ok" : "missing", g_update_controls ? "ok" : "missing",
              (void *)g_fire_flag, g_fire_native);
  f_pad_pressed = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchPadPressed");
  f_pad_moved = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchPadMoved");
  f_pad_released = (fn_touch)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeTouchPadReleased");
  g_entry_pressed = f_pressed;
  g_entry_moved = f_moved;
  g_entry_released = f_released;
  if (g_r6_cfg.fire_entry == 1 && f_pad_pressed) {
    g_entry_pressed = f_pad_pressed;
    g_entry_moved = f_pad_moved;
    g_entry_released = f_pad_released;
  }
  debugPrintf("[input] fire entry: %s\n",
              g_r6_cfg.fire_entry == 1 && f_pad_pressed ? "nativeTouchPad*" : "nativeTouch*");
  f_pad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsTouchPad");
  f_lpad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsLeftTouchPad");
  f_rpad_set = (fn_key)so_try_find_addr_rx(&g_r6_mod, R6_PFX "Game_nativeIsRightTouchPad");
  set_screen_mode(0);

  const Result rc = rt_pad_setup(1, 1);
  s_pad_ready = R_SUCCEEDED(rc);
  debugPrintf("[input] touch %s, pad setup %s (HUD touches, pointer ids from 0)\n",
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
  int ht = g_r6_cfg.crouch_x, vt = g_r6_cfg.crouch_y;
  /* A gesture running when the game lost the focus would leave a touch down;
   * the pause menu is exactly that case. */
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
  s_prev_buttons = buttons;

  stick_move(sticks[0], sticks[1]);
  stick_look(sticks[2], sticks[3]);

  /* One button does both on this HUD: a tap fires, a hold aims. Fire wins
   * when both are down, otherwise ZL's hold would swallow ZR's tap (the
   * engine sees one finger on that button, and it scopes). */
  const int fire = !!(buttons & HidNpadButton_ZR);
  const int aim = !!(buttons & HidNpadButton_ZL) && !fire;
  if (g_log || fire)
    debugPrintf("[act] ZR fire=%d point %d,%d entry %s\n", fire, g_r6_cfg.fire_x,
                g_r6_cfg.fire_y, g_r6_cfg.fire_entry == 1 ? "touchPad" : "touch");
  fire_native(fire);
  if (!g_fire_native)
    fire_held(fire);
  if (g_log || aim)
    debugPrintf("[act] ZL aim=%d point %d,%d\n", aim, g_r6_cfg.aim_x, g_r6_cfg.aim_y);
  hold(&s_aim, g_r6_cfg.aim_x, g_r6_cfg.aim_y, aim);
  /* the bottom button is a working mapping -- leave it alone */
  {
    const int sp = !!(buttons & HidNpadButton_B);
    if (g_log || sp)
      debugPrintf("[act] B sprint=%d point %d,%d\n", sp, g_r6_cfg.sprint_x, g_r6_cfg.sprint_y);
    hold(&s_sprint, g_r6_cfg.sprint_x, g_r6_cfg.sprint_y, sp);
  }
  /* Crouch. The layout file's crouch record and the icon on screen disagree
   * by enough that both have missed, so [controls] crouch_cycle walks a list
   * of candidates: each press of A uses the next one and logs which, so the
   * one that actually crouches can be read off debug.log. */
  if (g_log && (pressed & HidNpadButton_A))
    debugPrintf("[act] A crouch point %d,%d%s\n", ht, vt,
                g_r6_cfg.crouch_cycle ? " (cycling)" : "");
  if (g_r6_cfg.crouch_cycle) {
    /* The first entry is the one that crouched in testing: the layout file's
     * positions are the control's top-left anchor, and the button's own centre
     * is that anchor plus half its size -- 25,448 plus about 35,18. The rest
     * are fallbacks so a single press still has a way to find it. */
    static const struct { short x, y; } cand[] = {
        {60, 466},  {25, 448},  {43, 437},  {25, 430},  {25, 466},  {60, 448},
        {60, 430},  {90, 455},  {132, 475}, {16, 450},  {150, 450}, {43, 470},
    };
    static unsigned pick;
    if (pressed & HidNpadButton_A) {
      const int n = (int)(sizeof(cand) / sizeof(cand[0]));
      debugPrintf("[crouch] candidate %u at %d,%d\n", pick, cand[pick % n].x,
                  cand[pick % n].y);
      pick++;
    }
    const int n = (int)(sizeof(cand) / sizeof(cand[0]));
    ht = cand[(pick ? pick - 1 : 0) % n].x;
    vt = cand[(pick ? pick - 1 : 0) % n].y;
  }
  {
    const int want = !!(buttons & HidNpadButton_A);
    if (want && !s_crouch.live)
      touch_begin(&s_crouch, ht, vt);
    else if (!want && s_crouch.live)
      touch_end(&s_crouch);
  }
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
