/* r6_atc.c -- Adreno ATC texture blocks, decoded to RGBA for upload.
 *
 * The Xperia Play data set is the "ATC" texture profile (res/raw/data.txt in
 * the APK names .../R800i_Ver205_ATC.zip), and the engine only asks for ATC
 * when the GL context advertises the extension the Adreno 220 had. A Switch
 * GPU has none, and Mesa does not implement GL_AMD_compressed_ATC_texture,
 * so r6_gl.c advertises the extension and decodes the blocks here, uploading
 * RGBA -- the same approach nova2_nx took for the same Gameloft texture
 * overlay (libStormGLOFT.so, which this port does not need to load).
 *
 * The block layout is Qualcomm's, not DXT's:
 *   colour   RGB555 endpoint + RGB565 endpoint, 2-bit indices; bit 15 of the
 *            first endpoint is the mode
 *   ATC_RGB                  the colour block alone (8 bytes)
 *   ATC_RGBA_EXPLICIT_ALPHA  alpha block first (4bpp, 8 bytes), colour second
 *   ATC_RGBA_INTERPOLATED    a0/a1 + 3-bit indices (DXT5's scheme), then the
 *                            colour block
 * The alpha-first order was proven against the game's own font atlas in
 * nova2_nx; the decoder below is the same one.
 * MIT.
 */
#include <stdint.h>
#include <string.h>

#include "r6.h"

/* The AMD ATC values. Note the third one: Mesa's GLES2/gl2ext.h defines
 * GL_ATC_RGBA_INTERPOLATED_ALPHA_AMD as 0x87EE, not the 0x8C94 a "next after
 * the other two" guess gives -- and the Xperia Play data set uses it for
 * every menu background. Getting it wrong left those textures unuploaded
 * (Mesa: GL_INVALID_ENUM) and the menu showed green. 0x8C94 is accepted too:
 * some header generations spell it that way. */
#define GL_ATC_RGB_AMD 0x8C92
#define GL_ATC_RGBA_EXPLICIT_ALPHA_AMD 0x8C93
#define GL_ATC_RGBA_INTERPOLATED_ALPHA_AMD 0x87EE
#define GL_ATC_RGBA_INTERPOLATED_ALPHA_ALT 0x8C94

static inline uint8_t expand5(uint32_t v) { return (uint8_t)((v << 3) | (v >> 2)); }
static inline uint8_t expand6(uint32_t v) { return (uint8_t)((v << 2) | (v >> 4)); }

static void atc_colour(const uint8_t *blk, uint8_t px[16][3]) {
  const uint32_t c0 = (uint32_t)blk[0] | ((uint32_t)blk[1] << 8);
  const uint32_t c1 = (uint32_t)blk[2] | ((uint32_t)blk[3] << 8);
  const uint32_t idx = (uint32_t)blk[4] | ((uint32_t)blk[5] << 8) | ((uint32_t)blk[6] << 16) |
                       ((uint32_t)blk[7] << 24);

  const int e0[3] = {expand5((c0 >> 10) & 0x1F), expand5((c0 >> 5) & 0x1F), expand5(c0 & 0x1F)};
  const int e1[3] = {expand5((c1 >> 11) & 0x1F), expand6((c1 >> 5) & 0x3F), expand5(c1 & 0x1F)};

  int pal[4][3];
  for (int ch = 0; ch < 3; ch++) {
    if (c0 & 0x8000u) {
      const int v = e0[ch] - e1[ch] / 4;
      pal[0][ch] = 0;
      pal[1][ch] = v < 0 ? 0 : v;
      pal[2][ch] = e0[ch];
      pal[3][ch] = e1[ch];
    } else {
      pal[0][ch] = e0[ch];
      pal[1][ch] = (5 * e0[ch] + 3 * e1[ch]) / 8;
      pal[2][ch] = (3 * e0[ch] + 5 * e1[ch]) / 8;
      pal[3][ch] = e1[ch];
    }
  }
  for (int i = 0; i < 16; i++) {
    const int k = (int)((idx >> (2 * i)) & 3u);
    px[i][0] = (uint8_t)pal[k][0];
    px[i][1] = (uint8_t)pal[k][1];
    px[i][2] = (uint8_t)pal[k][2];
  }
}

static void atc_alpha_explicit(const uint8_t *blk, uint8_t a[16]) {
  for (int i = 0; i < 16; i++) {
    const uint8_t byte = blk[i >> 1];
    const int nib = (i & 1) ? (byte >> 4) : (byte & 0xF);
    a[i] = (uint8_t)((nib << 4) | nib);
  }
}

static void atc_alpha_interp(const uint8_t *blk, uint8_t a[16]) {
  const int a0 = blk[0], a1 = blk[1];
  uint8_t pal[8];
  pal[0] = (uint8_t)a0;
  pal[1] = (uint8_t)a1;
  if (a0 > a1) {
    for (int k = 0; k < 6; k++)
      pal[2 + k] = (uint8_t)(((6 - k) * a0 + (1 + k) * a1) / 7);
  } else {
    for (int k = 0; k < 4; k++)
      pal[2 + k] = (uint8_t)(((4 - k) * a0 + (1 + k) * a1) / 5);
    pal[6] = 0;
    pal[7] = 255;
  }
  uint64_t bits = 0;
  for (int i = 0; i < 6; i++)
    bits |= (uint64_t)blk[2 + i] << (8 * i);
  for (int i = 0; i < 16; i++)
    a[i] = pal[(int)((bits >> (3 * i)) & 7u)];
}

int r6_atc_format(unsigned int gl_format) {
  switch (gl_format) {
  case GL_ATC_RGB_AMD: return 1;
  case GL_ATC_RGBA_EXPLICIT_ALPHA_AMD: return 2;
  case GL_ATC_RGBA_INTERPOLATED_ALPHA_AMD:
  case GL_ATC_RGBA_INTERPOLATED_ALPHA_ALT: return 3;
  default: return 0;
  }
}

/* kind: 1 RGB, 2 explicit alpha, 3 interpolated alpha. */
void r6_atc_decode(unsigned int gl_format, int w, int h, const void *data, int len, void *out) {
  const int kind = r6_atc_format(gl_format);
  const uint8_t *src = (const uint8_t *)data;
  uint8_t *dst = (uint8_t *)out;
  if (!kind || !src || !dst || w <= 0 || h <= 0 || len <= 0)
    return;
  const int bw = (w + 3) / 4, bh = (h + 3) / 4;
  const size_t block = kind == 1 ? 8u : 16u;
  if ((size_t)len < (size_t)bw * (size_t)bh * block)
    return;
  const uint8_t *s = src;
  for (int by = 0; by < bh; by++) {
    for (int bx = 0; bx < bw; bx++) {
      uint8_t px[16][3];
      uint8_t al[16];
      if (kind == 1) {
        atc_colour(s, px);
        for (int i = 0; i < 16; i++)
          al[i] = 255;
      } else {
        atc_colour(s + 8, px);
        if (kind == 2)
          atc_alpha_explicit(s, al);
        else
          atc_alpha_interp(s, al);
      }
      for (int i = 0; i < 16; i++) {
        const int x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
        if (x >= w || y >= h)
          continue;
        uint8_t *d = dst + ((size_t)y * (size_t)w + (size_t)x) * 4u;
        d[0] = px[i][0];
        d[1] = px[i][1];
        d[2] = px[i][2];
        d[3] = al[i];
      }
      s += block;
    }
  }
}
