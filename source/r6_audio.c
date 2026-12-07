/* r6_audio.c -- the GLMediaPlayer the engine talks to, implemented over
 * audout.
 *
 * On the phone the engine does not decode anything: it registers sound files
 * by index and asks the Java layer to play them (GLMediaPlayer.registerSoundFile
 * / play / setVolume / stop / the emitter calls). The Java layer played them
 * with SoundPool/MediaPlayer. Here the same calls are answered in C:
 *
 *   registerSoundFile(id, name, type)  remember which file an id is
 *   play(id, volume, type)             a mixer voice, returns its handle
 *   setVolume / setMasterVolume        per-sound and master gain
 *   stop / stopAll / pauseAll          the voices
 *   the emitter calls                  the same voice, by handle
 *
 * The files themselves are inside the data set's data/audio.zip, which holds
 * 1668 WAVs (the engine's sound names are the same files with .ogg in the
 * Android release -- the Java layer rewrites .wav -> .ogg). The zip is read on
 * demand with miniz, the entry is decoded (RIFF WAV or Ogg Vorbis) and
 * resampled to the console's 48 kHz stereo once, then cached.
 * MIT.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <switch.h>

#ifndef MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#define MINIZ_NO_ZLIB_COMPATIBLE_NAMES
#endif
#include <miniz/miniz.h>

#include "dcr_path.h"
#include "r6.h"
#include "rt_audout.h"
#include "util.h"

#define MAX_SOUND_IDS 635
#define MAX_VOICES 24
#define CLIP_CACHE 48
#define SND_RATE 48000

typedef struct {
  int16_t *pcm; /* stereo, SND_RATE */
  int frames;
  int used;
} Clip;

typedef struct {
  int id;
  Clip *clip;
  int in_use;
  unsigned long stamp;
} CacheEnt;

static char s_names[MAX_SOUND_IDS][96];
static float s_volume[MAX_SOUND_IDS];
static int s_loaded[MAX_SOUND_IDS];
static CacheEnt s_cache[CLIP_CACHE];
static unsigned long s_stamp;

typedef struct {
  int active;
  int sound_id;
  Clip *clip;
  float pos;
  float step;
  float vol;
  int paused;
} Voice;

static Voice s_voices[MAX_VOICES];
static float s_master = 1.0f;
static int s_ready;

static mz_zip_archive s_zip;
static int s_zip_state; /* 0 untried, 1 open, -1 failed */
static char s_zip_path[DCR_PATH_MAX];
static char s_data_dir[192];

void r6_audio_set_data_dir(const char *dir) {
  snprintf(s_data_dir, sizeof s_data_dir, "%s", dir ? dir : "");
}

/* ------------------------------------------------------------ the zip */
static mz_zip_archive *audio_zip(void) {
  if (s_zip_state == 0) {
    s_zip_state = -1;
    if (s_data_dir[0])
      snprintf(s_zip_path, sizeof s_zip_path, "%s/%s/data/audio.zip", dcr_game_root(), s_data_dir);
    else
      snprintf(s_zip_path, sizeof s_zip_path, "%s/gameloft/games/GloftR6HP/data/audio.zip",
               dcr_game_root());
    memset(&s_zip, 0, sizeof s_zip);
    if (mz_zip_reader_init_file(&s_zip, s_zip_path, 0)) {
      s_zip_state = 1;
      debugPrintf("[audio] %s: %u entries\n", s_zip_path,
                  (unsigned)mz_zip_reader_get_num_files(&s_zip));
    } else {
      debugPrintf("[audio] cannot open %s: the game will be silent\n", s_zip_path);
    }
  }
  return s_zip_state == 1 ? &s_zip : NULL;
}

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c; }

static int ieq(const char *a, const char *b) {
  for (; *a && *b; a++, b++)
    if (lower((unsigned char)*a) != lower((unsigned char)*b))
      return 0;
  return *a == *b;
}

static int ieq_end(const char *a, const char *suffix) {
  const size_t la = strlen(a), ls = strlen(suffix);
  if (la < ls)
    return 0;
  return ieq(a + la - ls, suffix);
}

/* The entry for `name`, trying the name as given, then .wav <-> .ogg, then
 * the bare file name (the zip is flat). */
static int find_entry(const char *name) {
  mz_zip_archive *z = audio_zip();
  if (!z || !name || !name[0])
    return -1;
  char base[128];
  const char *slash = strrchr(name, '/');
  snprintf(base, sizeof base, "%s", slash ? slash + 1 : name);
  char alt[128];
  snprintf(alt, sizeof alt, "%s", base);
  char *dot = strrchr(alt, '.');
  if (dot) {
    if (ieq(dot, ".wav"))
      snprintf(dot, sizeof alt - (size_t)(dot - alt), ".ogg");
    else if (ieq(dot, ".ogg"))
      snprintf(dot, sizeof alt - (size_t)(dot - alt), ".wav");
  }
  const int n = (int)mz_zip_reader_get_num_files(z);
  char tmp[256];
  for (int pass = 0; pass < 3; pass++) {
    const char *want = pass == 0 ? base : pass == 1 ? alt : base;
    if (!want[0])
      continue;
    for (int i = 0; i < n; i++) {
      if (mz_zip_reader_is_file_a_directory(z, i))
        continue;
      if (!mz_zip_reader_get_filename(z, i, tmp, sizeof tmp))
        continue;
      const char *tbase = strrchr(tmp, '/');
      tbase = tbase ? tbase + 1 : tmp;
      if (ieq(tbase, want))
        return i;
    }
  }
  return -1;
}

/* --------------------------------------------------------- decoding */
/* Appends `n` frames of interleaved stereo from src (sp frames, `ch`) at the
 * source rate into out (malloc'd stereo SND_RATE). */
static int16_t *resample_to_48k(const int16_t *src, int frames, int ch, int rate, int *out_frames) {
  if (!src || frames <= 0 || ch <= 0 || rate <= 0)
    return NULL;
  const double step = (double)rate / (double)SND_RATE;
  const int n = (int)((double)frames / step) + 2;
  int16_t *out = calloc((size_t)n * 2, sizeof(int16_t));
  if (!out)
    return NULL;
  for (int i = 0; i < n; i++) {
    const double sp = i * step;
    const int i0 = (int)sp;
    if (i0 >= frames)
      break;
    const int i1 = i0 + 1 < frames ? i0 + 1 : i0;
    const double f = sp - i0;
    for (int c = 0; c < 2; c++) {
      const int sc = c < ch ? c : 0;
      const double a = src[(size_t)i0 * ch + sc];
      const double b = src[(size_t)i1 * ch + sc];
      out[(size_t)i * 2 + c] = (int16_t)(a + (b - a) * f);
    }
  }
  *out_frames = n;
  return out;
}

/* Classic RIFF WAV: 8- or 16-bit PCM, 1 or 2 channels. */
static int16_t *decode_wav(const uint8_t *d, size_t len, int *frames_out) {
  if (len < 12 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4))
    return NULL;
  const uint8_t *p = d + 12, *end = d + len;
  int ch = 0, rate = 0, bits = 0, fmt = 0;
  const uint8_t *data = NULL;
  size_t data_len = 0;
  while (p + 8 <= end) {
    const uint32_t sz = (uint32_t)p[4] | ((uint32_t)p[5] << 8) | ((uint32_t)p[6] << 16) |
                        ((uint32_t)p[7] << 24);
    const uint8_t *body = p + 8;
    if (!memcmp(p, "fmt ", 4) && sz >= 16) {
      fmt = body[0] | (body[1] << 8);
      ch = body[2] | (body[3] << 8);
      rate = body[4] | (body[5] << 8) | (body[6] << 16) | ((int)body[7] << 24);
      bits = body[14] | (body[15] << 8);
    } else if (!memcmp(p, "data", 4)) {
      data = body;
      data_len = sz;
      if (body + sz > end)
        data_len = (size_t)(end - body);
      break;
    }
    p = body + sz + (sz & 1);
  }
  if (!data || !ch || !rate || (fmt != 1 && fmt != 3))
    return NULL;
  if (bits != 8 && bits != 16)
    return NULL;
  const int bps = bits / 8;
  const size_t n = data_len / (size_t)(bps * ch);
  if (n == 0 || n > (size_t)1 << 24)
    return NULL;
  int16_t *tmp = malloc(n * (size_t)ch * sizeof(int16_t));
  if (!tmp)
    return NULL;
  for (size_t i = 0; i < n * (size_t)ch; i++) {
    if (bits == 16)
      tmp[i] = (int16_t)(data[i * 2] | (data[i * 2 + 1] << 8));
    else
      tmp[i] = (int16_t)(((int)data[i] - 128) << 8);
  }
  int frames = 0;
  int16_t *out = resample_to_48k(tmp, (int)n, ch, rate, &frames);
  free(tmp);
  if (out)
    *frames_out = frames;
  return out;
}

/* stb_vorbis, in stb_vorbis.c (public domain). */
int stb_vorbis_decode_memory(const unsigned char *mem, int len, int *channels, int *sample_rate,
                             short **output);

static int16_t *decode_ogg(const uint8_t *d, size_t len, int *frames_out) {
  int ch = 0, rate = 0;
  short *out = NULL;
  const int n = stb_vorbis_decode_memory(d, (int)len, &ch, &rate, &out);
  if (n <= 0 || !out) {
    if (out)
      free(out);
    return NULL;
  }
  int frames = 0;
  int16_t *pcm = resample_to_48k((const int16_t *)out, n, ch, rate, &frames);
  free(out);
  if (pcm)
    *frames_out = frames;
  return pcm;
}

static int16_t *decode_entry(int idx, int *frames_out) {
  mz_zip_archive *z = audio_zip();
  if (!z || idx < 0)
    return NULL;
  mz_zip_archive_file_stat st;
  if (!mz_zip_reader_file_stat(z, idx, &st))
    return NULL;
  const size_t len = (size_t)st.m_uncomp_size;
  if (!len || len > 64u * 1024u * 1024u)
    return NULL;
  uint8_t *buf = malloc(len);
  if (!buf)
    return NULL;
  if (!mz_zip_reader_extract_to_mem(z, idx, buf, len, 0)) {
    free(buf);
    return NULL;
  }
  int16_t *pcm = NULL;
  if (len > 4 && !memcmp(buf, "OggS", 4))
    pcm = decode_ogg(buf, len, frames_out);
  else
    pcm = decode_wav(buf, len, frames_out);
  free(buf);
  return pcm;
}

/* ------------------------------------------------------------- caching */
static Clip *clip_get(int id) {
  if (id < 0 || id >= MAX_SOUND_IDS)
    return NULL;
  unsigned long best = ~0ul;
  int slot = -1;
  for (int i = 0; i < CLIP_CACHE; i++) {
    if (s_cache[i].clip && s_cache[i].id == id && s_cache[i].in_use) {
      s_cache[i].stamp = ++s_stamp;
      return s_cache[i].clip;
    }
  }
  for (int i = 0; i < CLIP_CACHE; i++)
    if (!s_cache[i].clip) {
      slot = i;
      break;
    }
  if (slot < 0)
    for (int i = 0; i < CLIP_CACHE; i++)
      if (!s_cache[i].in_use && s_cache[i].stamp < best) {
        best = s_cache[i].stamp;
        slot = i;
      }
  if (slot < 0)
    return NULL;
  if (s_cache[slot].clip) {
    free(s_cache[slot].clip->pcm);
    free(s_cache[slot].clip);
  }
  const int idx = find_entry(s_names[id]);
  int frames = 0;
  int16_t *pcm = idx >= 0 ? decode_entry(idx, &frames) : NULL;
  if (!pcm) {
    s_cache[slot].clip = NULL;
    s_cache[slot].id = -1;
    static int logged;
    if (logged < 20) {
      logged++;
      debugPrintf("[audio] sound %d \"%s\": no file in audio.zip\n", id,
                  s_names[id][0] ? s_names[id] : "?");
    }
    return NULL;
  }
  Clip *c = calloc(1, sizeof *c);
  if (!c) {
    free(pcm);
    return NULL;
  }
  c->pcm = pcm;
  c->frames = frames;
  s_cache[slot].clip = c;
  s_cache[slot].id = id;
  s_cache[slot].in_use = 1;
  s_cache[slot].stamp = ++s_stamp;
  s_loaded[id] = 1;
  return c;
}

static void clip_release(Clip *c) {
  if (!c)
    return;
  for (int i = 0; i < CLIP_CACHE; i++)
    if (s_cache[i].clip == c) {
      s_cache[i].in_use = 0;
      s_cache[i].stamp = ++s_stamp;
      return;
    }
}

/* --------------------------------------------------------------- mixer */
/* The engine's AudioTrack ring (filled by the JNI handlers further down). */
#define AT_CAP (48000u * 2u) /* two seconds of stereo at 48 kHz */
static int16_t s_at[AT_CAP * 2];
static unsigned s_at_w, s_at_r; /* frame counters (monotonic) */
static int s_at_rate = 48000, s_at_ch = 2;
static int s_at_open;

static void mix(int16_t *out, int frames, void *ud) {
  (void)ud;
  memset(out, 0, (size_t)frames * 2 * sizeof(int16_t));
  /* The engine's own AudioTrack stream first. */
  if (s_at_open) {
    unsigned avail = s_at_w - s_at_r;
    int n = (unsigned)frames < avail ? frames : (int)avail;
    for (int i = 0; i < n; i++) {
      const unsigned idx = (s_at_r + (unsigned)i) % AT_CAP;
      out[i * 2] = s_at[idx * 2];
      out[i * 2 + 1] = s_at[idx * 2 + 1];
    }
    s_at_r += (unsigned)n;
  }
  for (int v = 0; v < MAX_VOICES; v++) {
    Voice *vo = &s_voices[v];
    if (!vo->active || vo->paused || !vo->clip)
      continue;
    const Clip *c = vo->clip;
    for (int i = 0; i < frames; i++) {
      if (vo->pos >= (float)(c->frames - 1)) {
        vo->active = 0;
        clip_release(vo->clip);
        vo->clip = NULL;
        break;
      }
      const int i0 = (int)vo->pos;
      const float f = vo->pos - (float)i0;
      const float g = vo->vol * s_master;
      const float l = (float)c->pcm[i0 * 2] * (1 - f) + (float)c->pcm[(i0 + 1) * 2] * f;
      const float r = (float)c->pcm[i0 * 2 + 1] * (1 - f) + (float)c->pcm[(i0 + 1) * 2 + 1] * f;
      int sl = out[i * 2] + (int)(l * g);
      int sr = out[i * 2 + 1] + (int)(r * g);
      if (sl > 32767) sl = 32767;
      if (sl < -32768) sl = -32768;
      if (sr > 32767) sr = 32767;
      if (sr < -32768) sr = -32768;
      out[i * 2] = (int16_t)sl;
      out[i * 2 + 1] = (int16_t)sr;
      vo->pos += vo->step;
    }
  }
}

/* ------------------------------------------------------- Android AudioTrack
 * The engine's Vox mixer does not go through GLMediaPlayer: it opens an
 * android.media.AudioTrack itself (getMinBufferSize / <init> / write /
 * release, the four names in its string table) and streams s16 PCM into it.
 * The port answers that with a ring of decoded frames that the mixer below
 * adds to its output, so the engine's stream and the port's own sound share
 * audout. write() blocks while the ring is full, which is what paces the
 * engine's audio thread -- a real AudioTrack does the same.
 */


int r6_audio_track_min_buffer(int rate, int ch, int enc) {
  (void)enc;
  if (rate <= 0)
    rate = 48000;
  const int bytes = (ch == 4 ? 2 : 4);
  int n = rate / 10 * bytes; /* 100 ms */
  if (n < 4096)
    n = 4096;
  return n;
}

void r6_audio_track_open(int rate, int ch, int enc, int bufsize) {
  (void)enc;
  s_at_rate = rate > 0 ? rate : 48000;
  s_at_ch = ch == 4 ? 1 : 2;
  s_at_w = s_at_r = 0;
  s_at_open = 1;
  debugPrintf("[audio] AudioTrack: %d Hz, %d ch, buffer %d bytes\n", s_at_rate, s_at_ch, bufsize);
}

void r6_audio_track_close(void) {
  if (s_at_open)
    debugPrintf("[audio] AudioTrack released\n");
  s_at_open = 0;
  s_at_w = s_at_r = 0;
}

int r6_audio_track_write(const void *data, int bytes) {
  if (!s_at_open || !data || bytes <= 0)
    return bytes > 0 ? bytes : 0;
  const int16_t *src = (const int16_t *)data;
  const int ch = s_at_ch;
  const int frames_in = bytes / (2 * ch);
  if (frames_in <= 0)
    return bytes;
  const double step = (double)s_at_rate / 48000.0;
  const int frames_out = (int)((double)frames_in / step);
  int need = frames_out;
  if (need <= 0)
    return bytes;

  /* Wait for room (up to ~200 ms), then drop the oldest frames if the
   * engine is ahead: blocking forever would hang its audio thread if the
   * device paused. */
  int waited = 0;
  while (s_at_open && (int)(AT_CAP - (s_at_w - s_at_r)) < need && waited < 200) {
    svcSleepThread(1000000LL);
    waited++;
  }
  if (s_at_open && (int)(AT_CAP - (s_at_w - s_at_r)) < need) {
    const unsigned keep = AT_CAP - (unsigned)need;
    s_at_r = s_at_w - keep;
  }

  for (int i = 0; i < frames_out; i++) {
    const double sp = (double)i * step;
    const int i0 = (int)sp;
    if (i0 >= frames_in)
      break;
    const int i1 = i0 + 1 < frames_in ? i0 + 1 : i0;
    const float f = (float)(sp - i0);
    const int16_t a0 = src[(size_t)i0 * ch];
    const int16_t a1 = src[(size_t)i1 * ch];
    int16_t l = (int16_t)((float)a0 + ((float)a1 - (float)a0) * f);
    int16_t r = l;
    if (ch > 1) {
      const int16_t b0 = src[(size_t)i0 * ch + 1];
      const int16_t b1 = src[(size_t)i1 * ch + 1];
      r = (int16_t)((float)b0 + ((float)b1 - (float)b0) * f);
    }
    const unsigned idx = s_at_w % AT_CAP;
    s_at[idx * 2] = l;
    s_at[idx * 2 + 1] = r;
    s_at_w++;
  }
  static unsigned logged;
  if (logged < 4) {
    logged++;
    debugPrintf("[audio] AudioTrack: %d bytes in, %d frames out (rate %d, ch %d)\n", bytes,
                frames_out, s_at_rate, ch);
  }
  return bytes;
}

/* ------------------------------------------------------------- the API */
void r6_audio_init(void) {
  for (int i = 0; i < MAX_SOUND_IDS; i++) {
    s_volume[i] = 1.0f;
    s_names[i][0] = 0;
  }
  if (rt_audout_open() != 0) {
    debugPrintf("[audio] audout did not start: no sound\n");
    return;
  }
  if (rt_audout_pump_start(mix, NULL, 0x2A, 2) != 0) {
    debugPrintf("[audio] mixer thread did not start: no sound\n");
    return;
  }
  s_ready = 1;
  debugPrintf("[audio] mixer started (%u Hz stereo, %d voices)\n", rt_audout_rate(),
              MAX_VOICES);
}

void r6_audio_frame(void) {}

void r6_audio_shutdown(void) {
  if (!s_ready)
    return;
  rt_audout_pump_stop();
  rt_audout_close();
  s_ready = 0;
}

void r6_audio_register(int id, const char *name, int type) {
  (void)type;
  if (id < 0 || id >= MAX_SOUND_IDS)
    return;
  snprintf(s_names[id], sizeof s_names[id], "%s", name ? name : "");
  /* A registration for something already decoded: drop the stale clip. */
  for (int i = 0; i < CLIP_CACHE; i++)
    if (s_cache[i].clip && s_cache[i].id == id && !s_cache[i].in_use) {
      free(s_cache[i].clip->pcm);
      free(s_cache[i].clip);
      s_cache[i].clip = NULL;
      s_cache[i].id = -1;
    }
}

int r6_audio_play(int id, float vol, int type) {
  (void)type;
  Clip *c = clip_get(id);
  if (!c)
    return 0;
  for (int i = 0; i < MAX_VOICES; i++) {
    Voice *vo = &s_voices[i];
    if (vo->active)
      continue;
    vo->active = 1;
    vo->sound_id = id;
    vo->clip = c;
    vo->pos = 0.0f;
    vo->step = 1.0f;
    vo->vol = vol < 0.0f ? 0.0f : vol > 4.0f ? 4.0f : vol;
    vo->vol *= s_volume[id >= 0 && id < MAX_SOUND_IDS ? id : 0];
    vo->paused = 0;
    static int logged;
    if (logged < 8) {
      logged++;
      debugPrintf("[audio] play %d (\"%s\", %d frames) -> handle %d\n", id,
                  s_names[id >= 0 && id < MAX_SOUND_IDS ? id : 0], c->frames, i + 1);
    }
    return i + 1;
  }
  return 0;
}

void r6_audio_unload(int id) {
  if (id < 0 || id >= MAX_SOUND_IDS)
    return;
  s_loaded[id] = 0;
  for (int i = 0; i < MAX_VOICES; i++)
    if (s_voices[i].active && s_voices[i].sound_id == id) {
      clip_release(s_voices[i].clip);
      s_voices[i].active = 0;
      s_voices[i].clip = NULL;
    }
}

int r6_audio_is_loaded(int id) {
  return id >= 0 && id < MAX_SOUND_IDS ? s_loaded[id] : 0;
}

void r6_audio_stop_sound(int id) {
  for (int i = 0; i < MAX_VOICES; i++)
    if (s_voices[i].active && s_voices[i].sound_id == id) {
      clip_release(s_voices[i].clip);
      s_voices[i].active = 0;
      s_voices[i].clip = NULL;
    }
}

int r6_audio_is_playing(int id) {
  for (int i = 0; i < MAX_VOICES; i++)
    if (s_voices[i].active && s_voices[i].sound_id == id)
      return 1;
  return 0;
}

void r6_audio_stop_all(void) {
  for (int i = 0; i < MAX_VOICES; i++)
    if (s_voices[i].active) {
      clip_release(s_voices[i].clip);
      s_voices[i].active = 0;
      s_voices[i].clip = NULL;
    }
}

void r6_audio_pause_all(void) {
  rt_audout_pause(1);
  for (int i = 0; i < MAX_VOICES; i++)
    s_voices[i].paused = 1;
}

void r6_audio_resume_all(void) {
  for (int i = 0; i < MAX_VOICES; i++)
    s_voices[i].paused = 0;
  rt_audout_pause(0);
}

void r6_audio_set_volume(int id, float v) {
  if (id < 0 || id >= MAX_SOUND_IDS)
    return;
  s_volume[id] = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
  for (int i = 0; i < MAX_VOICES; i++)
    if (s_voices[i].active && s_voices[i].sound_id == id)
      s_voices[i].vol = s_volume[id];
}

float r6_audio_get_volume(int id) {
  return id >= 0 && id < MAX_SOUND_IDS ? s_volume[id] : 0.0f;
}

void r6_audio_set_master(float v) {
  s_master = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
}

float r6_audio_master(void) { return s_master; }

static Voice *voice_of(int handle) {
  const int i = handle - 1;
  return i >= 0 && i < MAX_VOICES && s_voices[i].active ? &s_voices[i] : NULL;
}

void r6_audio_set_emitter_volume(int handle, int idx, float v) {
  (void)idx;
  Voice *vo = voice_of(handle);
  if (vo)
    vo->vol = v < 0.0f ? 0.0f : v;
}

void r6_audio_set_emitter_pitch(int handle, int idx, float v) {
  (void)idx;
  Voice *vo = voice_of(handle);
  if (vo && v > 0.01f)
    vo->step = v < 0.25f ? 0.25f : v > 4.0f ? 4.0f : v;
}

void r6_audio_stop_emitter(int handle, int idx) {
  (void)idx;
  Voice *vo = voice_of(handle);
  if (vo) {
    clip_release(vo->clip);
    vo->active = 0;
    vo->clip = NULL;
  }
}

void r6_audio_pause_emitter(int handle, int idx) {
  (void)idx;
  Voice *vo = voice_of(handle);
  if (vo)
    vo->paused = 1;
}

void r6_audio_resume_emitter(int handle, int idx) {
  (void)idx;
  Voice *vo = voice_of(handle);
  if (vo)
    vo->paused = 0;
}

int r6_audio_is_emitter_playing(int handle, int idx) {
  (void)idx;
  return voice_of(handle) ? 1 : 0;
}

int r6_audio_get_emitter(int handle) { return handle; }

void r6_audio_load_group(int id, int on) {
  if (on)
    clip_get(id);
}

void r6_audio_swap_pool(int idx) { (void)idx; }
void r6_audio_swap_all_pools(void) {}
void r6_audio_set_swap_timer(int on) { (void)on; }
