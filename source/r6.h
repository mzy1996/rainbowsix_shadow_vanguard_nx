/* r6.h -- shared state of the Rainbow Six: Shadow Vanguard port. MIT. */
#ifndef R6_H
#define R6_H

#include <stdint.h>

#include "jni.h"
#include "so_util.h"

typedef struct R6Config {
  int fps60;      /* 60 or 30 Hz present */
  int engine_w;   /* the size the engine believes it renders at (854x480) */
  int engine_h;
  int language;   /* 0 en, 1 de, 2 fr, 3 it, 4 es, 5 jp, 6 ru, 7 zh */
  int gpu_type;   /* what Java's Game.getGPUInfo() answers; 2 = Adreno class */
  int scale_mode; /* 0 stretch to the window, 1 keep 16:9 */
  int log_jni;
  int swap_interval;
  /* The on-screen HUD, as the Switch controller drives it (engine pixels,
   * 854x480). Every button is a touch at the HUD control it stands for. */
  float look_sensitivity;
  int invert_move_y;
  int touch_probe; /* log panel taps instead of sending them */
  int letterbox;   /* keep 3:2 proportions with side bars instead of filling */
  int fire_entry;  /* 0: Game_nativeTouch*, 1: Game_nativeTouchPad* for fire */
  int input_log;   /* trace every touch and every button mapping */
  int fire_cycle;  /* walk a grid of fire positions, logging each */
  int force_emulator; /* take the emulator-only runtime paths on hardware */
  int gl_shader_log;  /* dump the first rewritten shader sources */
  int fire_native;    /* fire through Hud::PrepareShoot instead of a touch */
  int crouch_cycle; /* walk crouch candidates, logging each */
  int invert_y;
  float deadzone;
  int stick_x, stick_y, stick_r;    /* the movement stick */
  int camera_x, camera_y, camera_r; /* the camera drag area */
  int fire_x, fire_y;   /* ZR   */
  int aim_x, aim_y;     /* ZL   */
  int sprint_x, sprint_y; /* B  */
  int crouch_x, crouch_y; /* A  */
  int weapon_x, weapon_y; /* Y, and D-pad left/right swipe */
  int grenade_x, grenade_y; /* R, and D-pad up/down swipe */
} R6Config;

extern R6Config g_r6_cfg;
extern so_module g_r6_mod;
extern int g_r6_frame_no;
extern int g_r6_engine_ready;

/* The engine's Java classes, made in port_run. */
extern JObj *g_r6_cls_game;
extern JObj *g_r6_cls_renderer;
extern JObj *g_r6_cls_view;
extern JObj *g_r6_cls_media;
extern JObj *g_r6_cls_res;
extern JObj *g_r6_cls_device;

/* r6_gl.c */
int r6_gl_init(void);
const char *r6_gl_error(void);
void r6_gl_swap(void);
void r6_gl_present(void);
void r6_intro_play(void);
void r6_gl_set_interval(int interval);
void r6_gl_size(int *w, int *h);
int r6_gl_is_es2(void);

/* r6_atc.c -- ATC texture blocks decoded to RGBA for glCompressedTexImage2D. */
int r6_atc_format(unsigned int gl_format);
void r6_atc_decode(unsigned int gl_format, int w, int h, const void *data, int len, void *out);

/* r6_input.c */
void r6_input_init(void);
void r6_input_poll(void);
void r6_input_shutdown(void);

/* r6_audio.c -- the GLMediaPlayer the engine calls */
void r6_audio_init(void);
void r6_audio_frame(void);
void r6_audio_shutdown(void);
void r6_audio_set_data_dir(const char *dir);
void r6_audio_register(int id, const char *name, int type);
int r6_audio_play(int id, float vol, int type);
void r6_audio_unload(int id);
int r6_audio_is_loaded(int id);
void r6_audio_stop_sound(int id);
int r6_audio_is_playing(int id);
void r6_audio_stop_all(void);
void r6_audio_pause_all(void);
void r6_audio_resume_all(void);
void r6_audio_set_volume(int id, float v);
float r6_audio_get_volume(int id);
void r6_audio_set_master(float v);
float r6_audio_master(void);
void r6_audio_set_emitter_volume(int handle, int idx, float v);
void r6_audio_set_emitter_pitch(int handle, int idx, float v);
void r6_audio_stop_emitter(int handle, int idx);
void r6_audio_pause_emitter(int handle, int idx);
void r6_audio_resume_emitter(int handle, int idx);
int r6_audio_is_emitter_playing(int handle, int idx);
int r6_audio_get_emitter(int handle);
void r6_audio_load_group(int id, int on);
void r6_audio_swap_pool(int idx);
void r6_audio_swap_all_pools(void);
void r6_audio_set_swap_timer(int on);
int r6_audio_track_min_buffer(int rate, int ch, int enc);
void r6_audio_track_open(int rate, int ch, int enc, int bufsize);
void r6_audio_track_close(void);
int r6_audio_track_write(const void *data, int bytes);

/* r6_jni.c -- the Java layer */
void r6_jni_classes(void);

/* Called by the JNI handlers when the game's Quit is chosen. */
void r6_request_exit(void);

#endif /* R6_H */
