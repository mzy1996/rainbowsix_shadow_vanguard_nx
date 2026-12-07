/* r6_intro.c -- the Gameloft logo, played by the port itself.
 *
 * The engine has no video decoder of its own: on the phone the logo
 * (data/video/LOGO_Gameloft_480x800.mp4) was played by the platform's
 * MediaPlayer, from the Java layer's MyVideoView activity, *before* the game
 * activity started the engine. This port carries its own player instead: it
 * reads LOGO.mjpeg (built from the video the player already owns by
 * tools/make_intro.py) and draws the frames itself, before the engine's first
 * entry point -- which is exactly where the Gameloft logo belongs.
 *
 * The file format is the one tools/make_intro.py writes:
 *
 *   "MJPG"  u32 version  u32 count  u32 width  u32 height
 *   u32 fps_num  u32 fps_den  u32 audio_offset  u32 audio_bytes
 *   count x (u32 offset, u32 size)          -- into the data section
 *   count x JPEG frame
 *   raw s16le stereo 48 kHz audio
 *
 * Decoding is stb_image; drawing is GLES 2 with one shader and one quad,
 * letterboxed to keep the video's aspect. Any button or a touch skips it, as
 * on the phone. The player (source/mc2_intro.c of the MC2BP_NX port) is the
 * same shape; this one reads the port's own screen size and presents through
 * r6_gl_present().
 * MIT.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include <GLES2/gl2.h>

#include "dcr_boost.h"
#include "dcr_path.h"
#include "r6.h"
#include "rt_applet.h"
#include "rt_audout.h"
#include "rt_pad.h"
#include "util.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "stb_image.h"

typedef struct {
  uint32_t magic, version, count, width, height, fps_num, fps_den;
  uint32_t audio_offset, audio_bytes; /* s16le stereo 48 kHz, after the frames */
} MjpgHeader;

static GLuint s_tex, s_prog, s_vbo;
static int s_attr_pos, s_attr_uv, s_uni_tex, s_uni_rect;

static const char *k_vs =
    "attribute vec2 a_pos;\n"
    "attribute vec2 a_uv;\n"
    "varying vec2 v_uv;\n"
    "uniform vec4 u_rect;\n" /* x, y, w, h in clip space */
    "void main() {\n"
    "  v_uv = a_uv;\n"
    "  gl_Position = vec4(u_rect.x + a_pos.x * u_rect.z, u_rect.y + a_pos.y * u_rect.w, 0.0, 1.0);\n"
    "}\n";

static const char *k_fs =
    "precision mediump float;\n"
    "varying vec2 v_uv;\n"
    "uniform sampler2D u_tex;\n"
    "void main() { gl_FragColor = texture2D(u_tex, v_uv); }\n";

static GLuint compile(GLenum type, const char *src) {
  GLuint s = glCreateShader(type);
  glShaderSource(s, 1, &src, NULL);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char log[256];
    glGetShaderInfoLog(s, sizeof log, NULL, log);
    debugPrintf("[intro] shader failed: %s\n", log);
    glDeleteShader(s);
    return 0;
  }
  return s;
}

static int gfx_init(int w, int h) {
  GLuint vs = compile(GL_VERTEX_SHADER, k_vs), fs = compile(GL_FRAGMENT_SHADER, k_fs);
  if (!vs || !fs)
    return -1;
  s_prog = glCreateProgram();
  glAttachShader(s_prog, vs);
  glAttachShader(s_prog, fs);
  glLinkProgram(s_prog);
  GLint ok = 0;
  glGetProgramiv(s_prog, GL_LINK_STATUS, &ok);
  if (!ok) {
    debugPrintf("[intro] program link failed\n");
    return -1;
  }
  s_attr_pos = glGetAttribLocation(s_prog, "a_pos");
  s_attr_uv = glGetAttribLocation(s_prog, "a_uv");
  s_uni_tex = glGetUniformLocation(s_prog, "u_tex");
  s_uni_rect = glGetUniformLocation(s_prog, "u_rect");
  static const float quad[] = {
      -1.0f, -1.0f, 0.0f, 1.0f, 1.0f, -1.0f, 1.0f, 1.0f,
      -1.0f, 1.0f,  0.0f, 0.0f, 1.0f, 1.0f,  1.0f, 0.0f,
  };
  glGenBuffers(1, &s_vbo);
  glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof quad, quad, GL_STATIC_DRAW);

  glGenTextures(1, &s_tex);
  glBindTexture(GL_TEXTURE_2D, s_tex);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  debugPrintf("[intro] GL ready, texture %dx%d\n", w, h);
  return 0;
}

static void draw_frame(float cx, float cy, float sw, float sh) {
  glUseProgram(s_prog);
  glActiveTexture(GL_TEXTURE0);
  glBindTexture(GL_TEXTURE_2D, s_tex);
  glUniform1i(s_uni_tex, 0);
  glUniform4f(s_uni_rect, cx, cy, sw, sh);
  glBindBuffer(GL_ARRAY_BUFFER, s_vbo);
  glEnableVertexAttribArray((GLuint)s_attr_pos);
  glVertexAttribPointer((GLuint)s_attr_pos, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void *)0);
  if (s_attr_uv >= 0) {
    glEnableVertexAttribArray((GLuint)s_attr_uv);
    glVertexAttribPointer((GLuint)s_attr_uv, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float),
                          (void *)(2 * sizeof(float)));
  }
  glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

/* The sound track, streamed by the audout pump: 48 kHz stereo s16, exactly
 * the format the device wants, so a copy per buffer is all it takes. */
static const int16_t *s_pcm;
static size_t s_pcm_frames, s_pcm_pos;

static void intro_audio_fill(int16_t *out, int frames, void *ud) {
  (void)ud;
  size_t left = s_pcm_frames - s_pcm_pos;
  size_t n = (size_t)frames < left ? (size_t)frames : left;
  if (n)
    memcpy(out, s_pcm + s_pcm_pos * 2, n * 4);
  if (n < (size_t)frames)
    memset(out + n * 2, 0, ((size_t)frames - n) * 4);
  s_pcm_pos += n;
}

/* Any button or the panel skips, as on the phone. The pad has to be set up
 * here: the port's input layer only starts hid once the engine runs, which is
 * after this video. Both the player slot and the handheld slot are read --
 * in handheld mode the Joy-Cons are the latter. */
static int wants_skip(void) {
  static PadState pad;
  static int ready;
  if (!ready) {
    rt_pad_setup(8, 1);
    u64 mask = BITL(HidNpadIdType_Handheld);
    for (int i = 0; i < 8; i++)
      mask |= BITL((u32)i);
    padInitializeWithMask(&pad, mask);
    ready = 1;
  }
  padUpdate(&pad);
  if (padGetButtons(&pad) != 0)
    return 1;
  HidTouchScreenState ts;
  memset(&ts, 0, sizeof ts);
  if (hidGetTouchScreenStates(&ts, 1) && ts.count > 0)
    return 1;
  return 0;
}

static int play_one(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f) {
    debugPrintf("[intro] no %s: skipping the logo\n", path);
    return 0;
  }
  MjpgHeader h;
  if (fread(&h, sizeof h, 1, f) != 1 || memcmp(&h.magic, "MJPG", 4) != 0 || h.count == 0 ||
      h.width == 0 || h.height == 0) {
    debugPrintf("[intro] %s is not an MJPG intro\n", path);
    fclose(f);
    return -1;
  }
  debugPrintf("[intro] %s: %u frames, %ux%u at %u/%u fps\n", path, h.count, h.width, h.height,
              h.fps_num, h.fps_den ? h.fps_den : 1);

  uint32_t *index = malloc((size_t)h.count * 2 * sizeof(uint32_t));
  if (!index || fread(index, 2 * sizeof(uint32_t), h.count, f) != h.count) {
    free(index);
    fclose(f);
    return -1;
  }
  uint32_t biggest = 0;
  for (uint32_t i = 0; i < h.count; i++)
    if (index[i * 2 + 1] > biggest)
      biggest = index[i * 2 + 1];
  unsigned char *jpeg = malloc(biggest);
  if (!jpeg) {
    free(index);
    fclose(f);
    return -1;
  }

  int rc = gfx_init((int)h.width, (int)h.height);
  if (rc != 0) {
    free(jpeg);
    free(index);
    fclose(f);
    return rc;
  }

  const int64_t period = 1000000000LL * h.fps_den / (h.fps_num ? h.fps_num : 24);

  /* The sound track, if the file carries one. */
  int16_t *pcm = NULL;
  int audio_on = 0;
  if (h.audio_bytes >= 4 * 1024) {
    pcm = malloc(h.audio_bytes);
    if (pcm && fseek(f, (long)h.audio_offset, SEEK_SET) == 0 &&
        fread(pcm, 1, h.audio_bytes, f) == h.audio_bytes) {
      s_pcm = pcm;
      s_pcm_frames = h.audio_bytes / 4;
      s_pcm_pos = 0;
      if (rt_audout_open() == 0 &&
          rt_audout_pump_start(intro_audio_fill, NULL, 0x2A, -2) == 0) {
        audio_on = 1;
        debugPrintf("[intro] audio %u frames\n", (unsigned)s_pcm_frames);
      }
    } else {
      free(pcm);
      pcm = NULL;
    }
  }
  const float aspect = (float)h.width / (float)h.height;
  int out_w = 1280, out_h = 720;
  r6_gl_size(&out_w, &out_h);
  float sw = 1.0f, sh = 1.0f;
  if ((float)out_w / (float)out_h > aspect)
    sw = aspect / ((float)out_w / (float)out_h);
  else
    sh = ((float)out_w / (float)out_h) / aspect;

  glViewport(0, 0, out_w, out_h);
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_BLEND);

  int64_t t0 = armGetSystemTick();
  for (uint32_t i = 0; i < h.count; i++) {
    if (!appletMainLoop() || !rt_focused() || wants_skip())
      break;
    if (fseek(f, (long)index[i * 2], SEEK_SET) != 0)
      break;
    if (fread(jpeg, 1, index[i * 2 + 1], f) != index[i * 2 + 1])
      break;
    int w = 0, ht = 0, comp = 0;
    unsigned char *px = stbi_load_from_memory(jpeg, (int)index[i * 2 + 1], &w, &ht, &comp, 4);
    if (!px)
      continue;
    glBindTexture(GL_TEXTURE_2D, s_tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, ht, GL_RGBA, GL_UNSIGNED_BYTE, px);
    stbi_image_free(px);

    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    draw_frame(0.0f, 0.0f, sw, sh);
    r6_gl_present();

    /* Hold the frame until it is due. */
    int64_t due = period * (int64_t)(i + 1);
    int64_t elapsed = armTicksToNs(armGetSystemTick() - t0);
    if (elapsed < due)
      svcSleepThread(due - elapsed);
  }
  if (audio_on)
    rt_audout_pump_stop();
  free(pcm);
  debugPrintf("[intro] done\n");
  glDeleteTextures(1, &s_tex);
  glDeleteBuffers(1, &s_vbo);
  glDeleteProgram(s_prog);
  free(jpeg);
  free(index);
  fclose(f);
  return 0;
}

/* LOGO.mjpeg, or the lower-case name some builds' instructions use. */
void r6_intro_play(void) {
  static const char *const names[] = {"LOGO.mjpeg", "logo.mjpeg"};
  int played = 0;
  for (unsigned i = 0; i < sizeof names / sizeof names[0]; i++) {
    char path[DCR_PATH_MAX];
    snprintf(path, sizeof path, "%s/%s", dcr_game_root(), names[i]);
    FILE *f = fopen(path, "rb");
    if (!f)
      continue;
    fclose(f);
    if (play_one(path) == 0)
      played++;
    break;
  }
  if (!played)
    debugPrintf("[intro] no LOGO.mjpeg in the game folder (the engine starts straight away)\n");
}
