/* r6_jni.c -- the Java layer librainbowsix.so talks to.
 *
 * The engine exports its natives by name and, inside them, caches method ids
 * for a fixed set of static methods on four classes:
 *
 *   Game            the platform queries (device, language, GPU, market...)
 *   GLResLoader     the resource reader and the keyboard
 *   GLMediaPlayer   the whole audio layer
 *   GLUtils$Device  Device.nativeInit (empty in the engine)
 *
 * The runtime's JNI is table-driven: every entry below answers one lookup. A
 * NULL signature matches whatever signature the engine passes, so only the
 * names have to be exact. The names are the string table the engine keeps
 * next to the method ids (see docs/RE_NOTES.md).
 *
 * Resource reads: on the phone GLResLoader reads either an APK asset
 * ("./name") or an Android resource (".//name"); both are served from the
 * player's own APK here, and anything else is absent. The game's big data is
 * read by the engine itself, not through Java.
 * MIT.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <switch.h>

#include "dcr_path.h"
#include "jni.h"
#include "r6.h"
#include "rt_boot.h"
#include "util.h"

#define PKG "com/gameloft/android/ANMP/GloftR6HP/"

/* ------------------------------------------------------------ argument reads
 * The runtime checks each argument against the method's signature before it
 * marshals it, so reading the wrong slot is the only mistake to avoid. */
static int arg_is_string(const JMethod *m, int n) {
  const char *s = m && m->sig[0] == '(' ? m->sig + 1 : "";
  for (int i = 0; i < n && *s && *s != ')'; i++) {
    if (*s == 'L') {
      while (*s && *s != ';')
        s++;
      if (*s == ';')
        s++;
    } else if (*s == '[') {
      while (*s == '[')
        s++;
      if (*s == 'L') {
        while (*s && *s != ';')
          s++;
        if (*s == ';')
          s++;
      } else if (*s) {
        s++;
      }
    } else if (*s) {
      s++;
    }
  }
  return *s == 'L' || *s == '[';
}

static int iarg(const jvalue *a, int n) { return a[n].i; }
static float farg(const jvalue *a, int n) { return a[n].f; }
static const char *sarg(const jvalue *a, int n) { return jni_utf(a[n].l); }

static jvalue str_ret(const char *s) { return jv_l(jni_str(s ? s : "")); }

static jvalue byte_array(const void *data, int len) {
  if (len < 0)
    return jv_l(NULL);
  JObj *arr = jni_array('B', len);
  if (!arr)
    return jv_l(NULL);
  if (len > 0 && data)
    memcpy(arr->a.data, data, (size_t)len);
  return jv_l(arr);
}

/* --------------------------------------------------------------- the APK
 * Assets and res/raw entries are read straight out of the player's APK (the
 * runtime already opened it once for the setup); it is opened again here the
 * first time something is asked for, and kept. */
#ifndef MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#endif
#include <miniz/miniz.h>

static mz_zip_archive s_apk;
static int s_apk_state; /* 0 untried, 1 open, -1 failed */

static mz_zip_archive *apk(void) {
  if (s_apk_state == 0) {
    s_apk_state = -1;
    const char *path = dcr_apk_path();
    if (path && path[0]) {
      memset(&s_apk, 0, sizeof s_apk);
      if (mz_zip_reader_init_file(&s_apk, path, 0)) {
        s_apk_state = 1;
        debugPrintf("[jni] APK open for assets: %s\n", path);
      } else {
        debugPrintf("[jni] could not open the APK for assets: %s\n", path);
      }
    }
  }
  return s_apk_state == 1 ? &s_apk : NULL;
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; }

static int name_eq(const char *a, const char *b) {
  for (; *a && *b; a++, b++)
    if (lower((unsigned char)*a) != lower((unsigned char)*b))
      return 0;
  return *a == *b;
}

/* The entry called `name`, whatever its case: -1 when absent. */
static int apk_find(const char *name) {
  mz_zip_archive *z = apk();
  if (!z)
    return -1;
  int n = (int)mz_zip_reader_get_num_files(z);
  char tmp[512];
  for (int i = 0; i < n; i++) {
    if (mz_zip_reader_is_file_a_directory(z, i))
      continue;
    if (!mz_zip_reader_get_filename(z, i, tmp, sizeof tmp))
      continue;
    if (name_eq(tmp, name))
      return i;
  }
  return -1;
}

/* Entry `idx` whole; malloc'd, *len set. NULL when it cannot be read. */
static void *apk_read(int idx, size_t *len) {
  mz_zip_archive *z = apk();
  if (!z || idx < 0)
    return NULL;
  mz_zip_archive_file_stat st;
  if (!mz_zip_reader_file_stat(z, idx, &st))
    return NULL;
  size_t n = (size_t)st.m_uncomp_size;
  void *buf = malloc(n ? n : 1);
  if (!buf)
    return NULL;
  if (n && !mz_zip_reader_extract_to_mem(z, idx, buf, n, 0)) {
    free(buf);
    return NULL;
  }
  if (len)
    *len = n;
  return buf;
}

/* The engine's resource names: "./name" is an APK asset, ".//name" an
 * Android resource (packaged as res_<...> in res/, which no Xperia Play data
 * uses for this game). Only the asset form resolves. */
static int asset_entry(const char *path) {
  if (!path)
    return -1;
  while (path[0] == '.' && path[1] == '/')
    path += path[1] == '/' && path[2] == '/' ? 3 : 2;
  if (path[0] == '/')
    path++;
  char name[512];
  if (!strncmp(path, "assets/", 7))
    snprintf(name, sizeof name, "%s", path);
  else
    snprintf(name, sizeof name, "assets/%s", path);
  for (char *p = name; *p; p++)
    if (*p == '\\')
      *p = '/';
  int idx = apk_find(name);
  return idx;
}

/* ---------------------------------------------------------- GLResLoader */
static jvalue h_get_keyboard_text(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return byte_array("", 0);
}

static jvalue h_set_keyboard(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  debugPrintf("[jni] setKeyboard(%d, \"%s\", %d) -- no soft keyboard\n", iarg(a, 0),
              arg_is_string(m, 1) ? sarg(a, 1) : "", iarg(a, 2));
  return jv_none();
}

static jvalue h_keyboard_required(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_i(0);
}

static jvalue h_swap_buffers(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  /* The Java GLSurfaceView would swap here; the port's frame loop does. */
  return jv_none();
}

static int raw_entry(int n);

static jvalue h_res_full(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self;
  if (arg_is_string(m, 0)) {
    const char *path = sarg(a, 0);
    int idx = asset_entry(path);
    size_t len = 0;
    void *buf = apk_read(idx, &len);
    if (!buf) {
      static int logged;
      if (logged < 16) {
        logged++;
        debugPrintf("[jni] getResourceFull(\"%s\") -- absent\n", path ? path : "");
      }
      return jv_l(NULL);
    }
    jvalue r = byte_array(buf, (int)len);
    free(buf);
    return r;
  }
  /* getResourceFull(int): an Android raw resource, as getSoundRaw. */
  {
    int idx = raw_entry(iarg(a, 0));
    size_t len = 0;
    void *buf = apk_read(idx, &len);
    if (!buf)
      return jv_l(NULL);
    jvalue r = byte_array(buf, (int)len);
    free(buf);
    return r;
  }
}

static jvalue h_res_bytes(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self;
  const char *path = sarg(a, 0);
  int off = iarg(a, 1), want = iarg(a, 2);
  int idx = asset_entry(path);
  size_t len = 0;
  void *buf = apk_read(idx, &len);
  if (!buf) {
    static int logged;
    if (logged < 16) {
      logged++;
      debugPrintf("[jni] getResourceBytes(\"%s\", %d, %d) -- absent\n", path ? path : "", off,
                  want);
    }
    return jv_l(NULL);
  }
  if (off < 0)
    off = 0;
  if ((size_t)off > len)
    off = (int)len;
  if (want < 0 || (size_t)(off + want) > len)
    want = (int)len - off;
  jvalue r = byte_array((const char *)buf + off, want);
  free(buf);
  return r;
}

static jvalue h_res_length(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self;
  const char *path = sarg(a, 0);
  int idx = asset_entry(path);
  mz_zip_archive *z = apk();
  if (!z || idx < 0)
    return jv_i(0);
  mz_zip_archive_file_stat st;
  if (!mz_zip_reader_file_stat(z, idx, &st))
    return jv_i(0);
  return jv_i((jint)st.m_uncomp_size);
}

/* The res/raw entries, in the order the engine's raw ids were assigned. The
 * Xperia Play APK ships two (res/raw/raw_000.ogg, res/raw/sound_0000.ogg). */
static int raw_entry(int n) {
  mz_zip_archive *z = apk();
  if (!z)
    return -1;
  int total = (int)mz_zip_reader_get_num_files(z);
  char name[512];
  int seen = 0;
  for (int i = 0; i < total; i++) {
    if (mz_zip_reader_is_file_a_directory(z, i))
      continue;
    if (!mz_zip_reader_get_filename(z, i, name, sizeof name))
      continue;
    if (strncmp(name, "res/raw/", 8))
      continue;
    if (seen++ == n)
      return i;
  }
  return -1;
}

static jvalue h_sound_raw(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  int idx = raw_entry(iarg(a, 0));
  size_t len = 0;
  void *buf = apk_read(idx, &len);
  if (!buf) {
    return byte_array("", 0);
  }
  jvalue r = byte_array(buf, (int)len);
  free(buf);
  return r;
}

static jvalue h_sound_raw_length(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  mz_zip_archive *z = apk();
  int idx = raw_entry(iarg(a, 0));
  mz_zip_archive_file_stat st;
  if (!z || idx < 0 || !mz_zip_reader_file_stat(z, idx, &st))
    return jv_i(0);
  return jv_i((jint)st.m_uncomp_size);
}

/* ------------------------------------------------------- GLMediaPlayer */
static jvalue h_is_loaded(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  return jv_i(r6_audio_is_loaded(iarg(a, 0)));
}

static jvalue h_unload(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  r6_audio_unload(iarg(a, 0));
  return jv_none();
}

static jvalue h_register_sound_file(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self;
  int id = iarg(a, 0);
  const char *name = arg_is_string(m, 1) ? sarg(a, 1) : "";
  int type = iarg(a, 2);
  r6_audio_register(id, name, type);
  return jv_none();
}

static jvalue h_play(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self;
  const int id = iarg(a, 0);
  const float vol = farg(a, 1);
  int type = 0;
  if (m && m->sig[0] == '(' && strchr(m->sig, 'F')) {
    /* (IFIF) or (IFI): the second int is the sound type / flags */
    const char *s = m->sig + 1;
    int idx = 0, ints = 0;
    for (; *s && *s != ')'; s++) {
      if (*s == 'I') {
        if (idx == 2 && ints == 1)
          type = iarg(a, 2);
        ints++;
      }
      idx++;
    }
    if (ints >= 2)
      type = iarg(a, 2);
  }
  return jv_i(r6_audio_play(id, vol, type));
}

static jvalue h_pause_all(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  r6_audio_pause_all();
  return jv_none();
}

static jvalue h_resume_all(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  r6_audio_resume_all();
  return jv_none();
}

static jvalue h_stop(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  r6_audio_stop_sound(iarg(a, 0));
  return jv_none();
}

static jvalue h_set_volume(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  /* setVolume(float, int) */
  float v = 1.0f;
  int id = 0;
  const char *s = m && m->sig[0] == '(' ? m->sig + 1 : "";
  if (*s == 'F') {
    v = farg(a, 0);
    id = iarg(a, 1);
  } else {
    id = iarg(a, 0);
    v = farg(a, 1);
  }
  r6_audio_set_volume(id, v);
  return jv_none();
}

static jvalue h_get_volume(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  return jv_f(r6_audio_get_volume(iarg(a, 0)));
}

static jvalue h_set_master(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  r6_audio_set_master(farg(a, 0));
  return jv_none();
}

static jvalue h_get_master(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_f(r6_audio_master());
}

static jvalue h_stop_all(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  r6_audio_stop_all();
  return jv_none();
}

static jvalue h_recover_audio(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  debugPrintf("[jni] GLMediaPlayer.recoverAudio\n");
  return jv_none();
}

static jvalue h_is_recovering(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_i(0);
}

static jvalue h_is_playing(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  return jv_i(r6_audio_is_playing(iarg(a, 0)));
}

static jvalue h_is_emitter_playing(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  return jv_i(r6_audio_is_emitter_playing(iarg(a, 0), iarg(a, 1)));
}

static jvalue h_set_emitter_volume(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  r6_audio_set_emitter_volume(iarg(a, 0), iarg(a, 1), farg(a, 2));
  return jv_none();
}

static jvalue h_set_emitter_pitch(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  r6_audio_set_emitter_pitch(iarg(a, 0), iarg(a, 1), farg(a, 2));
  return jv_none();
}

static jvalue h_set_emitter_params(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  r6_audio_set_emitter_volume(iarg(a, 0), iarg(a, 1), farg(a, 2));
  r6_audio_set_emitter_pitch(iarg(a, 0), iarg(a, 1), farg(a, 3));
  return jv_none();
}

static jvalue h_stop_emitter(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  r6_audio_stop_emitter(iarg(a, 0), iarg(a, 1));
  return jv_none();
}

static jvalue h_pause_emitter(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  r6_audio_pause_emitter(iarg(a, 0), iarg(a, 1));
  return jv_none();
}

static jvalue h_resume_emitter(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  r6_audio_resume_emitter(iarg(a, 0), iarg(a, 1));
  return jv_none();
}

static jvalue h_get_emitter(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  return jv_i(r6_audio_get_emitter(iarg(a, 0)));
}

static jvalue h_load_group(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  r6_audio_load_group(iarg(a, 0), iarg(a, 1));
  return jv_none();
}

static jvalue h_swap_pool(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  r6_audio_swap_pool(iarg(a, 0));
  return jv_none();
}

static jvalue h_swap_all(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  r6_audio_swap_all_pools();
  return jv_none();
}

static jvalue h_set_swap_timer(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  r6_audio_set_swap_timer(iarg(a, 0));
  return jv_none();
}

/* ------------------------------------------------------- android.media.AudioTrack
 * The engine's Vox mixer opens an AudioTrack of its own and writes s16 PCM
 * into it (its string table has exactly <init>, getMinBufferSize, write and
 * release). The port turns that into a ring the mixer plays, so the engine's
 * stream and GLMediaPlayer's sounds come out of the same audout. */
static jvalue h_at_min_buffer(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  return jv_i(r6_audio_track_min_buffer(iarg(a, 0), iarg(a, 1), iarg(a, 2)));
}

static jvalue h_at_init(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  /* (streamType, sampleRateInHz, channelConfig, audioFormat, bufferSizeBytes, mode) */
  r6_audio_track_open(iarg(a, 1), iarg(a, 2), iarg(a, 3), iarg(a, 4));
  return jv_none();
}

static jvalue h_at_write(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  JObj *arr = (JObj *)a[0].l;
  if (!arr || arr->kind != JK_ARRAY || !arr->a.data)
    return jv_i(0);
  int off = iarg(a, 1), size = iarg(a, 2);
  if (off < 0)
    off = 0;
  if (size < 0 || off + size > (int)arr->a.len)
    size = (int)arr->a.len - off;
  if (size <= 0)
    return jv_i(0);
  return jv_i(r6_audio_track_write((const char *)arr->a.data + off, size));
}

static jvalue h_at_release(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  r6_audio_track_close();
  return jv_none();
}

/* -------------------------------------------------------------------- Game */
static jvalue h_manufacturer(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return str_ret("Sony Ericsson");
}

static jvalue h_model(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return str_ret("R800i");
}

static jvalue h_language(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_i(g_r6_cfg.language);
}

static jvalue h_gpu_info(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  debugPrintf("[jni] Game.getGPUInfo() -> %d\n", g_r6_cfg.gpu_type);
  return jv_i(g_r6_cfg.gpu_type);
}

static jvalue h_host_name(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return str_ret("NintendoSwitch_Switch");
}

static jvalue h_user_agent(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return str_ret("Android/2.3.4 (Switch) Gameloft");
}

static jvalue h_yes(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_i(1);
}

static jvalue h_no(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_i(0);
}

static jvalue h_void(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  return jv_none();
}

static jvalue h_logged_void(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a;
  if (m && g_jni_log)
    debugPrintf("[jni] %s (no-op)\n", m->name);
  return jv_none();
}

static jvalue h_exit(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  debugPrintf("[jni] Game.Exit -- quitting\n");
  r6_request_exit();
  return jv_none();
}

/* Game.db() / Game.dc() are GLUtils.Device.a(), the device id the licence
 * check hashes: on the phone GLUtils.Device.b is TelephonyManager's IMEI.
 * The port answers a fixed, phone-shaped id so the check gets a stable value
 * instead of NULL (which made it throw GetByteArrayRegion on a null array). */
static jvalue h_device_id_bytes(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  static const char id[] = "353918055080000";
  return byte_array(id, (int)sizeof id - 1);
}

static jvalue h_device_id_str(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  static const char id[] = "353918055080000";
  return str_ret(id);
}

static jvalue h_trophy(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  debugPrintf("[jni] notifyTrophy(%d)\n", iarg(a, 0));
  return jv_none();
}

static jvalue h_open_browser(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)m;
  debugPrintf("[jni] openBrowser(\"%s\") (no browser)\n", sarg(a, 0));
  return jv_none();
}

static jvalue h_spinner(JObj *self, const jvalue *a, const JMethod *m) {
  (void)self, (void)a, (void)m;
  if (m && g_jni_log)
    debugPrintf("[jni] %s\n", m->name);
  return jv_none();
}

/* ---------------------------------------------------------------- tables */
const JMethodDef jni_method_defs[] = {    /* GLResLoader */
    {PKG "GLResLoader", "getKeyboardText", NULL, h_get_keyboard_text},
    {PKG "GLResLoader", "setKeyboard", NULL, h_set_keyboard},
    {PKG "GLResLoader", "isKeyboardRequired", NULL, h_keyboard_required},
    {PKG "GLResLoader", "swapEGLBuffers", NULL, h_swap_buffers},
    {PKG "GLResLoader", "getResourceFull", NULL, h_res_full},
    {PKG "GLResLoader", "getResourceBytes", NULL, h_res_bytes},
    {PKG "GLResLoader", "getResourceLength", NULL, h_res_length},
    {PKG "GLResLoader", "getSoundRaw", NULL, h_sound_raw},
    {PKG "GLResLoader", "getResourceLengthSoundRaw", NULL, h_sound_raw_length},

    /* GLMediaPlayer */
    {PKG "GLMediaPlayer", "isLoaded", NULL, h_is_loaded},
    {PKG "GLMediaPlayer", "unload", NULL, h_unload},
    {PKG "GLMediaPlayer", "registerSoundFile", NULL, h_register_sound_file},
    {PKG "GLMediaPlayer", "play", NULL, h_play},
    {PKG "GLMediaPlayer", "pauseAll", NULL, h_pause_all},
    {PKG "GLMediaPlayer", "resumeAll", NULL, h_resume_all},
    {PKG "GLMediaPlayer", "stop", NULL, h_stop},
    {PKG "GLMediaPlayer", "setVolume", NULL, h_set_volume},
    {PKG "GLMediaPlayer", "getVolume", NULL, h_get_volume},
    {PKG "GLMediaPlayer", "setMasterVolume", NULL, h_set_master},
    {PKG "GLMediaPlayer", "getMasterVolume", NULL, h_get_master},
    {PKG "GLMediaPlayer", "stopAll", NULL, h_stop_all},
    {PKG "GLMediaPlayer", "onRecoverAudio", NULL, h_recover_audio},
    {PKG "GLMediaPlayer", "recoverAudio", NULL, h_recover_audio},
    {PKG "GLMediaPlayer", "reinit", NULL, h_void},
    {PKG "GLMediaPlayer", "isRecoveringAudio", NULL, h_is_recovering},
    {PKG "GLMediaPlayer", "isPlaying", NULL, h_is_playing},
    {PKG "GLMediaPlayer", "isEmitterPlaying", NULL, h_is_emitter_playing},
    {PKG "GLMediaPlayer", "setEmitterVolume", NULL, h_set_emitter_volume},
    {PKG "GLMediaPlayer", "setEmitterPitch", NULL, h_set_emitter_pitch},
    {PKG "GLMediaPlayer", "setEmitterParams", NULL, h_set_emitter_params},
    {PKG "GLMediaPlayer", "stopEmitter", NULL, h_stop_emitter},
    {PKG "GLMediaPlayer", "pauseEmitter", NULL, h_pause_emitter},
    {PKG "GLMediaPlayer", "resumeEmitter", NULL, h_resume_emitter},
    {PKG "GLMediaPlayer", "getEmitter", NULL, h_get_emitter},
    {PKG "GLMediaPlayer", "loadSoundGroup", NULL, h_load_group},
    {PKG "GLMediaPlayer", "swapPool", NULL, h_swap_pool},
    {PKG "GLMediaPlayer", "swapAllPools", NULL, h_swap_all},
    {PKG "GLMediaPlayer", "setSwapTimer", NULL, h_set_swap_timer},

    /* android.media.AudioTrack: the engine's Vox mixer streams through it. */
    {"android/media/AudioTrack", "<init>", NULL, h_at_init},
    {"android/media/AudioTrack", "getMinBufferSize", NULL, h_at_min_buffer},
    {"android/media/AudioTrack", "write", NULL, h_at_write},
    {"android/media/AudioTrack", "release", NULL, h_at_release},
    {"android/media/AudioTrack", "play", NULL, jni_h_void},
    {"android/media/AudioTrack", "stop", NULL, jni_h_void},
    {"android/media/AudioTrack", "pause", NULL, jni_h_void},
    {"android/media/AudioTrack", "flush", NULL, jni_h_void},
    {"android/media/AudioTrack", "setVolume", NULL, jni_h_void},
    /* Game: the platform queries */
    {PKG "Game", "GetManufacturer", NULL, h_manufacturer},
    {PKG "Game", "GetModel", NULL, h_model},
    {PKG "Game", "GetPhoneLanguage", NULL, h_language},
    {PKG "Game", "getGPUInfo", NULL, h_gpu_info},
    {PKG "Game", "getHostName", NULL, h_host_name},
    {PKG "Game", "getUserAgent", NULL, h_user_agent},
    {PKG "Game", "IsWifiEnabled", NULL, h_no},
    {PKG "Game", "IsWifiEnable", NULL, h_no},
    {PKG "Game", "IsInternetAvaliable", NULL, h_no},
    {PKG "Game", "isMoveMC", NULL, h_no},
    {PKG "Game", "isDemo", NULL, h_no},
    {PKG "Game", "getMoveCamera_X", NULL, h_no},
    {PKG "Game", "getMoveCamera_Y", NULL, h_no},
    {PKG "Game", "getMoveCamera_Flexible_X", NULL, h_no},
    {PKG "Game", "getMoveCamera_Flexible_Y", NULL, h_no},
    {PKG "Game", "isXperiaPlayPhone", NULL, h_yes},
    {PKG "Game", "isSlideEnable", NULL, h_yes},
    {PKG "Game", "isSlideChange", NULL, h_no},
    {PKG "Game", "Exit", NULL, h_exit},
    {PKG "Game", "db", NULL, h_device_id_bytes},
    {PKG "Game", "dc", NULL, h_device_id_bytes},
    {PKG "GLUtils$Device", "getDeviceId", NULL, h_device_id_str},
    {PKG "GLUtils$Device", "getIMEI", NULL, h_device_id_str},
    {PKG "GLUtils$Device", "getUserAgent", NULL, h_user_agent},
    {PKG "GLUtils$Device", "getHostName", NULL, h_host_name},
    {PKG "Game", "sendAppToBackground", NULL, h_void},
    {PKG "Game", "SetReorientation", NULL, h_logged_void},
    {PKG "Game", "SetDeviceMute", NULL, h_logged_void},
    {PKG "Game", "setProcessPositionEvents", NULL, h_logged_void},
    {PKG "Game", "ShowSpinner", NULL, h_spinner},
    {PKG "Game", "DismissSpinner", NULL, h_spinner},
    {PKG "Game", "notifyTrophy", NULL, h_trophy},
    {PKG "Game", "openBrowser", NULL, h_open_browser},
    {PKG "Game", "launchGetGames", NULL, h_logged_void},
    {PKG "Game", "launchGLLive", NULL, h_logged_void},
    {PKG "Game", "launchIGP", NULL, h_logged_void},
    {PKG "Game", "enableWifi", NULL, h_logged_void},

    {NULL, NULL, NULL, NULL},
};

const JFieldDef jni_field_defs[] = {
    {NULL, NULL, NULL, 0, NULL},
};

/* The engine calls static methods on four independent classes; no
 * inheritance is involved (GLUtils$Device is the only one with a '$'). */
const char *const jni_class_supers[][2] = {
    {NULL, NULL},
};

/* No fallback list: the runtime writes classes.txt out of the APK and the
 * engine only calls methods on class objects the port handed it. */
const char *const jni_missing_classes[] = {
    NULL,
};

/* ------------------------------------------------ answers by method name
 * The engine caches each method id against the jclass its native was handed,
 * and the keyboard pair actually lives on GameRenderer in the dex while the
 * resource loader is what asks for it. Answering by name as well as by class
 * makes a wrong guess about which class a method sits on harmless. This runs
 * before the table's own lookup, so it only fills in what the table has no
 * answer for (m->def == NULL). */
int port_jni_invoke(JObj *self, JMethod *m, const jvalue *args, jvalue *out) {
  if (!m || !m->name[0] || !out || m->def)
    return 0;
  for (int i = 0; jni_method_defs[i].name; i++) {
    if (strcmp(jni_method_defs[i].name, m->name) == 0) {
      *out = jni_method_defs[i].fn(self, args, m);
      return 1;
    }
  }
  return 0;
}
