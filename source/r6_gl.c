/* r6_gl.c -- the GL context the game's Java side would have made, and the
 * three things the engine expects from the Adreno 220 it was built for.
 *
 * librainbowsix.so links no EGL: on Android the activity's GameGLSurfaceView
 * owned the context and the engine only ever made GL calls. The port makes an
 * OpenGL ES 2 context on the default window (the engine's renderer is the
 * shader path: it imports glCreateProgram / glUniform* and loads .glsl files
 * from its data), before anything of the engine runs its first frame.
 *
 * Three differences from the phone are answered here, all through the
 * runtime's port_gl_wrap():
 *
 *   1. The engine lays its 854x480 screen out with glViewport(0,0,854,480),
 *      which on a 1280x720 window would draw into the bottom-left corner.
 *      The viewport and scissor of the default framebuffer are scaled to the
 *      window -- 854x480 and 1280x720 are both 16:9, so the picture fills it
 *      without changing shape. Render targets (bound framebuffers) are left
 *      exactly as the engine asked.
 *   2. The engine asks glGetString(GL_EXTENSIONS) which texture compression
 *      the device has and only asks for the ATC data set when "ATC" is in it.
 *      The extension is added to the string and the blocks are decoded in
 *      r6_atc.c.
 *   3. glCompressedTexImage2D carries the ATC blocks; they are decoded to
 *      RGBA and uploaded with glTexImage2D.
 * MIT.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>

#include <switch.h>

#include "dcr_boost.h"
#include "dcr_path.h"
#include "gl_layer.h"
#include "r6.h"
#include "rt_window.h"
#include "util.h"

typedef int32_t EGLint;

/* [debug] gl_shader_log: dump the first shader sources the port rewrites.
 * Declared here because the context creation sets it and the shader wrapper
 * reads it. */
static int s_shader_log;
typedef uint32_t EGLBoolean;
#define EGL_SUCCESS 0x3000
#define EGL_ALPHA_SIZE 0x3021
#define EGL_BLUE_SIZE 0x3022
#define EGL_GREEN_SIZE 0x3023
#define EGL_RED_SIZE 0x3024
#define EGL_DEPTH_SIZE 0x3025
#define EGL_STENCIL_SIZE 0x3026
#define EGL_SURFACE_TYPE 0x3033
#define EGL_NONE 0x3038
#define EGL_RENDERABLE_TYPE 0x3040
#define EGL_CONTEXT_CLIENT_VERSION 0x3098
#define EGL_WINDOW_BIT 0x0004
#define EGL_OPENGL_ES_BIT 0x0001
#define EGL_OPENGL_ES2_BIT 0x0004

void *b_eglGetDisplay(void *native);
EGLBoolean b_eglInitialize(void *dpy, EGLint *major, EGLint *minor);
EGLint b_eglGetError(void);
EGLBoolean b_eglChooseConfig(void *dpy, const EGLint *attrs, void **configs, EGLint cap,
                             EGLint *num);
void *b_eglCreateWindowSurface(void *dpy, void *cfg, void *win, const EGLint *attrs);
void *b_eglCreateContext(void *dpy, void *cfg, void *share, const EGLint *attrs);
EGLBoolean b_eglMakeCurrent(void *dpy, void *draw, void *read, void *ctx);
EGLBoolean b_eglSwapInterval(void *dpy, EGLint interval);
EGLBoolean b_eglSwapBuffers(void *dpy, void *surface);

/* GLES 2 constants the wrappers need. */
#define GL_FRAMEBUFFER 0x8D40
#define GL_EXTENSIONS 0x1F03
#define GL_RGBA 0x1908
#define GL_UNSIGNED_BYTE 0x1401
#define GL_TEXTURE_2D 0x0DE1

static void *s_dpy, *s_surf, *s_ctx;
static int s_w, s_h;
static int s_es2 = 1;
static char s_err[128];

const char *r6_gl_error(void) { return s_err[0] ? s_err : "unknown"; }
int r6_gl_is_es2(void) { return s_es2; }

void r6_gl_size(int *w, int *h) {
  if (w)
    *w = s_w;
  if (h)
    *h = s_h;
}

static void set_shader_cache_dir(void) {
  static char dir[192];
  snprintf(dir, sizeof dir, "%s/mesa_cache", dcr_game_root());
  mkdir(dir, 0777);
  setenv("MESA_GLSL_CACHE_DISABLE", "0", 1);
  setenv("MESA_GLSL_CACHE_DIR", dir, 1);
}

static void probe(const char *when) {
  typedef const unsigned char *(*get_str_fn)(unsigned);
  get_str_fn get_str = (get_str_fn)dcr_gl_lookup("glGetString");
  if (get_str) {
    debugPrintf("[egl] %s: vendor %s | renderer %s | version %s\n", when,
                (const char *)get_str(0x1F00), (const char *)get_str(0x1F01),
                (const char *)get_str(0x1F02));
  }
}

int r6_gl_init(void) {
  set_shader_cache_dir();
  probe("before a context");

  s_dpy = b_eglGetDisplay(NULL);
  if (!s_dpy || !b_eglInitialize(s_dpy, NULL, NULL)) {
    snprintf(s_err, sizeof s_err, "no EGL display, error 0x%x", (unsigned)b_eglGetError());
    debugPrintf("[egl] %s\n", s_err);
    return -1;
  }

  /* The Adreno 220 the data was built for: RGBA8888 + D24S8; the depth-only
   * fallback is there for drivers that refuse the stencil. */
  static const EGLint cfg_es2[] = {
      EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
      EGL_RED_SIZE,        8,                  EGL_GREEN_SIZE,   8,
      EGL_BLUE_SIZE,       8,                  EGL_ALPHA_SIZE,   8,
      EGL_DEPTH_SIZE,      24,                 EGL_STENCIL_SIZE, 8,
      EGL_NONE};
  static const EGLint cfg_es2_d16[] = {
      EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
      EGL_RED_SIZE,        8,                  EGL_GREEN_SIZE,   8,
      EGL_BLUE_SIZE,       8,                  EGL_DEPTH_SIZE,   16,
      EGL_NONE};

  void *cfg = NULL;
  EGLint n = 0;
  if (!(b_eglChooseConfig(s_dpy, cfg_es2, &cfg, 1, &n) && n >= 1) &&
      !(b_eglChooseConfig(s_dpy, cfg_es2_d16, &cfg, 1, &n) && n >= 1)) {
    snprintf(s_err, sizeof s_err, "no usable window config (last error 0x%x)",
             (unsigned)b_eglGetError());
    debugPrintf("[egl] %s\n", s_err);
    return -1;
  }

  s_surf = b_eglCreateWindowSurface(s_dpy, cfg, nwindowGetDefault(), NULL);
  if (!s_surf) {
    snprintf(s_err, sizeof s_err, "no window surface, error 0x%x", (unsigned)b_eglGetError());
    debugPrintf("[egl] %s\n", s_err);
    return -1;
  }

  static const EGLint ctx2[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
  s_ctx = b_eglCreateContext(s_dpy, cfg, NULL, ctx2);
  if (!s_ctx || !b_eglMakeCurrent(s_dpy, s_surf, s_surf, s_ctx)) {
    snprintf(s_err, sizeof s_err, "no GLES 2 context, error 0x%x", (unsigned)b_eglGetError());
    debugPrintf("[egl] %s\n", s_err);
    return -1;
  }
  probe("with the context");

  int w = 0, h = 0;
  dcr_window_size(&w, &h);
  s_w = w;
  s_h = h;
  s_shader_log = g_r6_cfg.gl_shader_log;
  debugPrintf("[egl] GLES 2 context, window %dx%d, engine %dx%d%s\n", w, h, g_r6_cfg.engine_w,
              g_r6_cfg.engine_h,
              DCR_GL_DKGL ? " (deko3d)" : (DCR_GL_MESA ? "" : " (null renderer: nothing is drawn)"));
  return 0;
}

void r6_gl_set_interval(int interval) {
  if (s_dpy)
    b_eglSwapInterval(s_dpy, interval);
}

/* A plain present, for the intro (no frame hooks, no boost bookkeeping). */
void r6_gl_present(void) {
  static int first = 1;
  if (first) {
    first = 0;
    dcr_boost_first_picture();
  }
  if (s_dpy && s_surf)
    b_eglSwapBuffers(s_dpy, s_surf);
}

void r6_gl_swap(void) {
  static int first = 1;
  if (first) {
    first = 0;
    dcr_boost_first_picture();
  }
  if (s_dpy && s_surf)
    b_eglSwapBuffers(s_dpy, s_surf);
  dcr_boost_launch_tick();
}

/* ------------------------------------------------------- GL interception
 * The engine resolves every gl* import through dcr_gl_lookup, which asks
 * port_gl_wrap for a wrapper. The real function pointers are fetched lazily
 * (the import may be resolved before a context exists, and eglGetProcAddress
 * may answer differently then). */
static void (*real_teximage2d)(unsigned, int, int, int, int, int, unsigned, unsigned,
                               const void *);
static void (*real_texsubimage2d)(unsigned, int, int, int, int, int, unsigned, unsigned,
                                  const void *);
static void (*real_compressed)(unsigned, int, unsigned, int, int, int, int, const void *);
static void (*real_compressed_sub)(unsigned, int, int, int, int, int, unsigned, int,
                                   const void *);
static void (*real_viewport)(int, int, int, int);
static void (*real_scissor)(int, int, int, int);
static void (*real_bind_fb)(unsigned, unsigned);
static const unsigned char *(*real_get_string)(unsigned);

static unsigned g_fbo; /* the framebuffer the engine last bound (0 = window) */

/* The real entry point behind a wrapped name. dcr_gl_lookup("glX") answers
 * the *wrapper* (port_gl_wrap is what it asks), so calling it from inside a
 * wrapper would recurse into itself. The pointer is captured when the engine
 * resolves the import (port_gl_wrap's `real`); this resolves it lazily if
 * that happened before the driver had one, and refuses to return ourselves. */
static void *resolve_real(const char *name, void *self) {
  uintptr_t p = dcr_gl_lookup(name);
  return p == (uintptr_t)self ? NULL : (void *)p;
}

static void my_glViewport(int x, int y, int w, int h) {
  if (!real_viewport) {
    dcr_gl_lookup("glViewport"); /* port_gl_wrap stores the real one */
    if (!real_viewport)
      real_viewport = (void (*)(int, int, int, int))resolve_real("glViewport", &my_glViewport);
  }
  if (!real_viewport)
    return;
  const int ox = x, oy = y, ow = w, oh = h;
  /* Only a rectangle inside the engine's own screen is scaled: a pass that
   * already asks for the window (or an odd larger rect) is left alone. */
  if (g_fbo == 0 && s_w > 0 && s_h > 0 && g_r6_cfg.engine_w > 0 && g_r6_cfg.engine_h > 0 &&
      w <= g_r6_cfg.engine_w && h <= g_r6_cfg.engine_h) {
    /* The engine renders 960x640 (3:2) into a 1280x720 (16:9) window. Filling
     * it means scaling each axis by its own ratio, which the GPU does for free
     * but stretches the picture horizontally by 1.185; letterboxing keeps the
     * proportions and leaves bars at the sides. */
    double sx = (double)s_w / (double)g_r6_cfg.engine_w;
    double sy = (double)s_h / (double)g_r6_cfg.engine_h;
    int ox = 0, oy = 0;
    if (g_r6_cfg.letterbox) {
      const double sc = sx < sy ? sx : sy;
      sx = sy = sc;
      ox = (int)(((double)s_w - (double)g_r6_cfg.engine_w * sc) * 0.5 + 0.5);
      oy = (int)(((double)s_h - (double)g_r6_cfg.engine_h * sc) * 0.5 + 0.5);
    }
    x = ox + (int)(x * sx + 0.5);
    y = oy + (int)(y * sy + 0.5);
    w = (int)(w * sx + 0.5);
    h = (int)(h * sy + 0.5);
  }
  {
    static unsigned seen;
    if (seen < 12) {
      seen++;
      debugPrintf("[gl] glViewport(%d,%d,%d,%d) fbo %u -> (%d,%d,%d,%d)\n", ox, oy, ow, oh,
                  g_fbo, x, y, w, h);
    }
  }
  real_viewport(x, y, w, h);
}

static void my_glScissor(int x, int y, int w, int h) {
  if (!real_scissor) {
    dcr_gl_lookup("glScissor");
    if (!real_scissor)
      real_scissor = (void (*)(int, int, int, int))resolve_real("glScissor", &my_glScissor);
  }
  if (!real_scissor)
    return;
  if (g_fbo == 0 && s_w > 0 && s_h > 0 && g_r6_cfg.engine_w > 0 && g_r6_cfg.engine_h > 0 &&
      w <= g_r6_cfg.engine_w && h <= g_r6_cfg.engine_h) {
    /* The engine renders 960x640 (3:2) into a 1280x720 (16:9) window. Filling
     * it means scaling each axis by its own ratio, which the GPU does for free
     * but stretches the picture horizontally by 1.185; letterboxing keeps the
     * proportions and leaves bars at the sides. */
    double sx = (double)s_w / (double)g_r6_cfg.engine_w;
    double sy = (double)s_h / (double)g_r6_cfg.engine_h;
    int ox = 0, oy = 0;
    if (g_r6_cfg.letterbox) {
      const double sc = sx < sy ? sx : sy;
      sx = sy = sc;
      ox = (int)(((double)s_w - (double)g_r6_cfg.engine_w * sc) * 0.5 + 0.5);
      oy = (int)(((double)s_h - (double)g_r6_cfg.engine_h * sc) * 0.5 + 0.5);
    }
    x = ox + (int)(x * sx + 0.5);
    y = oy + (int)(y * sy + 0.5);
    w = (int)(w * sx + 0.5);
    h = (int)(h * sy + 0.5);
  }
  real_scissor(x, y, w, h);
}

static void my_glBindFramebuffer(unsigned target, unsigned fb) {
  if (!real_bind_fb) {
    dcr_gl_lookup("glBindFramebuffer");
    if (!real_bind_fb)
      real_bind_fb =
          (void (*)(unsigned, unsigned))resolve_real("glBindFramebuffer", &my_glBindFramebuffer);
    if (!real_bind_fb) {
      dcr_gl_lookup("glBindFramebufferOES");
      if (!real_bind_fb)
        real_bind_fb =
            (void (*)(unsigned, unsigned))resolve_real("glBindFramebufferOES", &my_glBindFramebuffer);
    }
  }
  g_fbo = fb;
  {
    static unsigned seen;
    if (seen < 8) {
      seen++;
      debugPrintf("[gl] glBindFramebuffer(0x%x, %u) real %p\n", target, fb, (void *)real_bind_fb);
    }
  }
  if (real_bind_fb)
    real_bind_fb(target, fb);
}

static const unsigned char *my_glGetString(unsigned name) {
  if (!real_get_string) {
    dcr_gl_lookup("glGetString");
    if (!real_get_string)
      real_get_string =
          (const unsigned char *(*)(unsigned))resolve_real("glGetString", &my_glGetString);
  }
  if (!real_get_string)
    return (const unsigned char *)"";
  {
    static unsigned seen;
    if (seen < 8) {
      seen++;
      debugPrintf("[gl] glGetString(0x%x)\n", name);
    }
  }
  if (name != GL_EXTENSIONS)
    return real_get_string(name);
  static char ext[4096];
  static int built;
  if (!built) {
    built = 1;
    const char *base = (const char *)real_get_string(GL_EXTENSIONS);
    if (!base)
      base = "";
    snprintf(ext, sizeof ext, "%s GL_AMD_compressed_ATC_texture GL_AMD_compressed_3DC_texture",
             base);
    debugPrintf("[gl] extensions: ATC advertised (%d chars, engine may pick the ATC data set)\n",
                (int)strlen(ext));
  }
  return (const unsigned char *)ext;
}

/* ATC -> RGBA, then a plain upload. Mip levels are decoded one by one.
 * A call with no data is legal for a compressed allocation on some drivers
 * (the engine then fills it with glCompressedTexSubImage2D); Mesa refuses it
 * with GL_INVALID_ENUM and the texture stays unallocated, so the port
 * allocates a zeroed RGBA image instead. */
static void my_glCompressedTexImage2D(unsigned target, int level, unsigned ifmt, int w, int h,
                                      int border, int image_size, const void *data) {
  if (!real_teximage2d)
    real_teximage2d =
        (void (*)(unsigned, int, int, int, int, int, unsigned, unsigned, const void *))resolve_real(
            "glTexImage2D", &my_glCompressedTexImage2D);
  if (!real_compressed)
    real_compressed =
        (void (*)(unsigned, int, unsigned, int, int, int, int, const void *))resolve_real(
            "glCompressedTexImage2D", &my_glCompressedTexImage2D);
  const int kind = r6_atc_format(ifmt);
  if (kind && w > 0 && h > 0 && real_teximage2d) {
    const size_t sz = (size_t)w * (size_t)h * 4u;
    uint8_t *rgba = calloc(sz, 1);
    if (!rgba) {
      if (real_compressed)
        real_compressed(target, level, ifmt, w, h, border, image_size, data);
      return;
    }
    if (data)
      r6_atc_decode(ifmt, w, h, data, image_size, rgba);
    real_teximage2d(target, level, GL_RGBA, w, h, border, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    free(rgba);
    static int logged, nulls;
    if (!data && nulls < 4) {
      nulls++;
      debugPrintf("[gl] ATC %dx%d fmt 0x%x: no data (allocated empty RGBA)\n", w, h, ifmt);
    }
    if (data && logged < 8) {
      logged++;
      debugPrintf("[gl] ATC %dx%d fmt 0x%x decoded to RGBA\n", w, h, ifmt);
    }
    return;
  }
  {
    static int seen;
    if (seen < 8) {
      seen++;
      debugPrintf("[gl] compressed fmt 0x%x %dx%d border %d data %p -> driver (kind %d, tex %p)\n",
                  ifmt, w, h, border, data, kind, (void *)real_teximage2d);
    }
  }
  if (real_compressed)
    real_compressed(target, level, ifmt, w, h, border, image_size, data);
}

/* The partial update: the engine allocates an ATC level and fills it in
 * pieces. Decode the 4x4 blocks the rectangle touches, then upload only the
 * requested sub-rectangle as RGBA. */
static void my_glCompressedTexSubImage2D(unsigned target, int level, int xo, int yo, int w,
                                         int h, unsigned ifmt, int image_size, const void *data) {
  if (!real_texsubimage2d)
    real_texsubimage2d =
        (void (*)(unsigned, int, int, int, int, int, unsigned, unsigned, const void *))resolve_real(
            "glTexSubImage2D", &my_glCompressedTexSubImage2D);
  if (!real_compressed_sub)
    real_compressed_sub =
        (void (*)(unsigned, int, int, int, int, int, unsigned, int, const void *))resolve_real(
            "glCompressedTexSubImage2D", &my_glCompressedTexSubImage2D);
  const int kind = r6_atc_format(ifmt);
  if (!kind || !data || w <= 0 || h <= 0 || !real_texsubimage2d) {
    if (real_compressed_sub)
      real_compressed_sub(target, level, xo, yo, w, h, ifmt, image_size, data);
    return;
  }
  const int bx0 = xo & ~3, by0 = yo & ~3;
  const int bw = (xo - bx0 + w + 3) / 4, bh = (yo - by0 + h + 3) / 4;
  const int bw4 = bw * 4, bh4 = bh * 4;
  uint8_t *blocks = calloc((size_t)bw4 * (size_t)bh4 * 4u, 1);
  uint8_t *tight = malloc((size_t)w * (size_t)h * 4u);
  if (!blocks || !tight) {
    free(blocks);
    free(tight);
    if (real_compressed_sub)
      real_compressed_sub(target, level, xo, yo, w, h, ifmt, image_size, data);
    return;
  }
  r6_atc_decode(ifmt, bw4, bh4, data, image_size, blocks);
  const int sx = xo - bx0, sy = yo - by0;
  for (int y = 0; y < h; y++)
    memcpy(tight + (size_t)y * (size_t)w * 4u,
           blocks + (((size_t)(y + sy)) * (size_t)bw4 + (size_t)sx) * 4u,
           (size_t)w * 4u);
  real_texsubimage2d(target, level, xo, yo, w, h, GL_RGBA, GL_UNSIGNED_BYTE, tight);
  free(blocks);
  free(tight);
  static unsigned logged;
  if (logged < 4) {
    logged++;
    debugPrintf("[gl] ATC sub %dx%d at %d,%d fmt 0x%x decoded\n", w, h, xo, yo, ifmt);
  }
}

#if DCR_GL_DKGL
/* --------------------------------------------------- dkgl shader/uniform fix
 * Mesa compiles the engine's GLSL ES 1.00 shaders directly, where
 * `uniform lowp sampler2D texture;` and `varying MAXP vec2 vTexCoord0;` are
 * completely valid and must NOT be touched.
 *
 * dkgl32 rewrites ES 2 shaders to `#version 320 es`:
 *   1. `texture2D(texture, uv)` becomes `texture(texture, uv)`, where the
 *      uniform named `texture` shadows ES 3's `texture()` built-in in uam.
 *      Renaming `texture` without translating `glGetUniformLocation` and
 *      `glGetActiveUniform` broke Glitch Engine's `CGLSLShaderHandler` name
 *      table (`"texture"` in DefaultEffects.bdae / AlphaTestFS / default_pixel
 *      shaders), leaving foliage billboards and props bound to the engine's
 *      solid-magenta fallback texture! Using the 7-char alias `_r6_tex`
 *      (same length as `texture`) and translating both uniform-query entry
 *      points keeps compilation and material binding intact.
 *   2. `ProfileCOMMON_emul_{VS,FS}.glsl` writes `varying MAXP vec2 vTexCoord0;`.
 *      dkgl32's ES2->ES3 varying parser only recognises `lowp|mediump|highp`
 *      as precision tokens, so `MAXP` caused it to drop the identifier
 *      (`in highp vec2;`). Replacing `varying MAXP` with `varying highp` lets
 *      dkgl32 preserve `vTexCoord0..2`. */
#define R6_SHADER_MAX (160u * 1024u)
static void (*real_shader_source)(unsigned, int, const char *const *, const int *);
static int (*real_get_uniform_loc)(unsigned, const char *);
static void (*real_get_active_uniform)(unsigned, unsigned, int, int *, int *, unsigned *, char *);
static char *s_shader_buf;
static unsigned s_shader_renames;

static char *rewrite_for_dkgl(char *src) {
  char *out = malloc(R6_SHADER_MAX);
  if (!out)
    return src;
  size_t o = 0;
  for (size_t i = 0; src[i] && o + 16 < R6_SHADER_MAX;) {
    if (src[i] == 'v' && !strncmp(src + i, "varying", 7) &&
        (i == 0 || !(isalnum((unsigned char)src[i - 1]) || src[i - 1] == '_')) &&
        (src[i + 7] == ' ' || src[i + 7] == '\t')) {
      size_t j = i + 7;
      while (src[j] == ' ' || src[j] == '\t')
        j++;
      if (!strncmp(src + j, "MAXP", 4) && (src[j + 4] == ' ' || src[j + 4] == '\t')) {
        memcpy(out + o, "varying highp", 13);
        o += 13;
        i = j + 4;
        continue;
      }
    }
    if (src[i] == 't' && !strncmp(src + i, "texture", 7) &&
        (i == 0 || !(isalnum((unsigned char)src[i - 1]) || src[i - 1] == '_')) &&
        !(isalnum((unsigned char)src[i + 7]) || src[i + 7] == '_')) {
      size_t j = i + 7;
      while (src[j] == ' ' || src[j] == '\t')
        j++;
      if (src[j] != '(') { /* the variable, not the call */
        memcpy(out + o, "_r6_tex", 7);
        o += 7;
        i += 7;
        continue;
      }
    }
    out[o++] = src[i++];
  }
  out[o] = 0;
  free(src);
  return out;
}

static void my_glShaderSource(unsigned shader, int count, const char *const *str, const int *len) {
  if (!real_shader_source)
    real_shader_source = (void (*)(unsigned, int, const char *const *, const int *))resolve_real(
        "glShaderSource", &my_glShaderSource);
  if (!real_shader_source)
    return;
  if (!s_shader_buf && !(s_shader_buf = malloc(R6_SHADER_MAX))) {
    real_shader_source(shader, count, str, len);
    return;
  }
  size_t o = 0;
  for (int i = 0; i < count && str && str[i]; i++) {
    const size_t n = len && len[i] >= 0 ? (size_t)len[i] : strlen(str[i]);
    if (o + n + 1 >= R6_SHADER_MAX)
      break;
    memcpy(s_shader_buf + o, str[i], n);
    o += n;
  }
  s_shader_buf[o] = 0;
  char *src = rewrite_for_dkgl(strdup(s_shader_buf));
  if (src != s_shader_buf && strstr(src, "_r6_tex")) {
    if (s_shader_renames < 8) {
      s_shader_renames++;
      debugPrintf("[gl] shader %u: `texture` uniform aliased to `_r6_tex` for dkgl\n", shader);
    }
    if (s_shader_log && s_shader_renames <= 2)
      debugPrintf("[gl] shader %u source:\n%s\n", shader, src);
  }
  const char *one = src;
  real_shader_source(shader, 1, &one, NULL);
  free(src);
}

static int my_glGetUniformLocation(unsigned program, const char *name) {
  if (!real_get_uniform_loc)
    real_get_uniform_loc =
        (int (*)(unsigned, const char *))resolve_real("glGetUniformLocation", &my_glGetUniformLocation);
  if (!real_get_uniform_loc)
    return -1;
  if (name && !strncmp(name, "texture", 7) &&
      (name[7] == '\0' || name[7] == '[' || name[7] == '.')) {
    char aliased[128];
    const size_t n = strlen(name);
    if (n < sizeof aliased) {
      memcpy(aliased, "_r6_tex", 7);
      memcpy(aliased + 7, name + 7, n - 7 + 1);
      int loc = real_get_uniform_loc(program, aliased);
      if (loc >= 0)
        return loc;
    }
  }
  return real_get_uniform_loc(program, name);
}

static void my_glGetActiveUniform(unsigned program, unsigned index, int bufSize, int *length,
                                  int *size, unsigned *type, char *name) {
  if (!real_get_active_uniform)
    real_get_active_uniform =
        (void (*)(unsigned, unsigned, int, int *, int *, unsigned *, char *))resolve_real(
            "glGetActiveUniform", &my_glGetActiveUniform);
  if (!real_get_active_uniform)
    return;
  real_get_active_uniform(program, index, bufSize, length, size, type, name);
  if (name && bufSize >= 8 && !strncmp(name, "_r6_tex", 7) &&
      (name[7] == '\0' || name[7] == '[' || name[7] == '.')) {
    memcpy(name, "texture", 7);
  }
}
#endif /* DCR_GL_DKGL */

uintptr_t port_gl_wrap(const char *name, uintptr_t real) {
  if (!name)
    return 0;
#if DCR_GL_DKGL
  if (!strcmp(name, "glShaderSource")) {
    if (!real_shader_source && real)
      real_shader_source = (void (*)(unsigned, int, const char *const *, const int *))real;
    return (uintptr_t)&my_glShaderSource;
  }
  if (!strcmp(name, "glGetUniformLocation")) {
    if (!real_get_uniform_loc && real)
      real_get_uniform_loc = (int (*)(unsigned, const char *))real;
    return (uintptr_t)&my_glGetUniformLocation;
  }
  if (!strcmp(name, "glGetActiveUniform")) {
    if (!real_get_active_uniform && real)
      real_get_active_uniform =
          (void (*)(unsigned, unsigned, int, int *, int *, unsigned *, char *))real;
    return (uintptr_t)&my_glGetActiveUniform;
  }
#else
  (void)s_shader_log;
#endif
  if (!strcmp(name, "glViewport")) {
    if (!real_viewport && real)
      real_viewport = (void (*)(int, int, int, int))real;
    return (uintptr_t)&my_glViewport;
  }
  if (!strcmp(name, "glScissor")) {
    if (!real_scissor && real)
      real_scissor = (void (*)(int, int, int, int))real;
    return (uintptr_t)&my_glScissor;
  }
  if (!strcmp(name, "glBindFramebuffer")) {
    if (!real_bind_fb && real)
      real_bind_fb = (void (*)(unsigned, unsigned))real;
    return (uintptr_t)&my_glBindFramebuffer;
  }
  if (!strcmp(name, "glBindFramebufferOES")) {
    /* OES has the same prototype and address space; the engine uses it for
     * its render targets. Keep one tracker for both. */
    if (!real_bind_fb && real)
      real_bind_fb = (void (*)(unsigned, unsigned))real;
    return (uintptr_t)&my_glBindFramebuffer;
  }
  if (!strcmp(name, "glGetString")) {
    if (!real_get_string && real)
      real_get_string = (const unsigned char *(*)(unsigned))real;
    return (uintptr_t)&my_glGetString;
  }
  if (!strcmp(name, "glCompressedTexImage2D")) {
    if (!real_compressed && real)
      real_compressed = (void (*)(unsigned, int, unsigned, int, int, int, int, const void *))real;
    return (uintptr_t)&my_glCompressedTexImage2D;
  }
  if (!strcmp(name, "glCompressedTexSubImage2D")) {
    if (!real_compressed_sub && real)
      real_compressed_sub =
          (void (*)(unsigned, int, int, int, int, int, unsigned, int, const void *))real;
    return (uintptr_t)&my_glCompressedTexSubImage2D;
  }
  return 0;
}
