// tex.c - procedural textures: hair lock designs, scalp, bubbles, sand, shine ramp.
#include "tex.h"
#include "math3d.h"
#include <stdlib.h>
#include <string.h>

Texture g_tex[TEX_COUNT];
const int PART_W[PARTS] = { 128, 256, 128, 128, 128 };
const int PART_H[PARTS] = { 128, 256, 256, 128, 256 };

static void alloc_tex(int id, int w, int h, bool clamp)
{
	g_tex[id].w = w;
	g_tex[id].h = h;
	g_tex[id].px = calloc((size_t)w * h, sizeof(Col));
	g_tex[id].version = 1;
	g_tex[id].clamp = clamp;
}

static uint32_t hseed;
static float hrand(void)
{
	hseed = hseed * 1664525u + 1013904223u;
	return (hseed >> 8) / 16777216.0f;
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---- hair: strands stamped into a coverage + brightness buffer
static float* sbA;
static float* sbL;
static int sbW, sbH;

static void stamp(float x, float y, float rad, float bright, float alpha)
{
	int x0 = (int)floorf(x - rad - 1), x1 = (int)ceilf(x + rad + 1);
	int y0 = (int)floorf(y - rad - 1), y1 = (int)ceilf(y + rad + 1);
	for (int py = y0; py <= y1; py++) {
		if (py < 0 || py >= sbH) continue;
		for (int px = x0; px <= x1; px++) {
			int wx = (px % sbW + sbW) % sbW;
			float d = sqrtf((px + 0.5f - x) * (px + 0.5f - x) + (py + 0.5f - y) * (py + 0.5f - y));
			float c = clampf(rad + 0.5f - d, 0, 1) * alpha;
			if (c <= 0) continue;
			int i = py * sbW + wx;
			if (c >= sbA[i] * 0.98f) sbL[i] = bright;
			if (c > sbA[i]) sbA[i] = c;
		}
	}
}

void gen_hair(Col* out, int w, int h, int design, bool tinted, Col root, Col tip)
{
	sbW = w; sbH = h;
	sbA = calloc((size_t)w * h, sizeof(float));
	sbL = calloc((size_t)w * h, sizeof(float));
	float sx = w / 64.0f; // designs are authored 64 texels wide
	hseed = 77u + design * 1013u;
	int strands = design == 3 ? 0 : (int)(84 * sx);
	for (int s = 0; s < strands; s++) {
		float c = (6 + hrand() * 52) * sx;
		float len = 0.78f + hrand() * 0.22f;
		float br = 0.62f + hrand() * 0.38f;
		float ph = hrand() * TAU_F;
		float rad = (0.7f + hrand() * 0.6f) * sx;
		for (float v = 0; v < len; v += 0.5f / h) {
			float taper = 1.0f - smoothstepf(len - 0.25f, len, v);
			float x = w * 0.5f + (c - w * 0.5f) * (1.0f - 0.55f * v * v), b = br;
			if (design == 1) {
				x += sinf(v * TAU_F * 3.2f + ph * 0.3f) * 6.0f * sx * smoothstepf(0.05f, 0.3f, v);
				b *= 0.8f + 0.25f * cosf(v * TAU_F * 3.2f);
			} else if (design == 2) {
				float k = smoothstepf(0.35f, 0.6f, v);
				float a = v * TAU_F * 7.0f + ph * 0.15f;
				x += sinf(a) * 9.0f * sx * k;
				b *= 1.0f - 0.35f * k * (0.5f - 0.5f * cosf(a));
			}
			stamp(x, v * h, rad * (0.4f + 0.6f * taper), b, 0.35f + 0.65f * taper);
		}
	}
	if (design == 3) {
		for (int bundle = 0; bundle < 3; bundle++)
			for (int s = 0; s < (int)(14 * sx); s++) {
				float off = (hrand() - 0.5f) * 7.0f * sx;
				float br = 0.65f + hrand() * 0.3f;
				for (float v = 0; v < 0.97f; v += 0.4f / h) {
					float a = v * TAU_F * 4.5f + bundle * TAU_F / 3.0f;
					float x = w * 0.5f + sinf(a) * 14.0f * sx * (1.0f - 0.4f * v) + off * (0.6f + 0.4f * cosf(a));
					float depth = 0.5f + 0.5f * cosf(a);
					float taper = 1.0f - smoothstepf(0.85f, 0.97f, v);
					stamp(x, v * h, (0.9f * taper + 0.2f) * sx, br * (0.55f + 0.5f * depth), 0.5f + 0.5f * depth);
				}
			}
	}
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			int i = y * w + x;
			float v = (y + 0.5f) / h, u = (x + 0.5f) / w;
			float sheen = 0.28f * expf(-(v - 0.22f) * (v - 0.22f) / 0.006f);
			float narrow = design == 3 ? 0.55f : 1.0f - 0.5f * v * v;
			float uu = 0.5f + (u - 0.5f) / narrow;
			float core = smoothstepf(0.06f, 0.24f, uu) * (1 - smoothstepf(0.76f, 0.94f, uu)) * (1 - smoothstepf(0.72f, 0.9f, v));
			float a = fmaxf(sbA[i], core * 0.9f) * smoothstepf(0.0f, 0.035f, v); // root fades into the scalp
			float lum = sbA[i] > 0.2f ? sbL[i] : 0.5f;
			float l = clampf(lum * (0.85f + sheen), 0, 1.2f);
			Col c;
			if (tinted) c = col_scale(col_lerp(root, tip, powf(v, 1.3f)), l);
			else { int g = clampi((int)(l * 212), 0, 255); c = RGBA(g, g, g, 255); }
			out[i] = (c & 0x00FFFFFFu) | ((Col)clampi((int)(a * 255), 0, 255) << 24);
		}
	free(sbA);
	free(sbL);
}

static void make_scalp(void)
{
	alloc_tex(TEX_SCALP, 64, 64, false);
	hseed = 991;
	float col[64];
	for (int x = 0; x < 64; x++) col[x] = 0.7f + hrand() * 0.3f;
	for (int y = 0; y < 64; y++)
		for (int x = 0; x < 64; x++) {
			float l = col[x] * (0.85f + 0.15f * sinf(x * 1.7f + y * 0.05f)) + 0.12f * expf(-(y - 20) * (y - 20) / 60.0f);
			int g = clampi((int)(l * 200), 0, 255);
			g_tex[TEX_SCALP].px[y * 64 + x] = RGBA(g, g, g, 255);
		}
}

static void make_sprites(void)
{
	alloc_tex(TEX_BUBBLE, 32, 32, true);
	alloc_tex(TEX_GLOW, 32, 32, true);
	alloc_tex(TEX_PEARL, 32, 32, true);
	alloc_tex(TEX_SPARK, 32, 32, true);
	for (int y = 0; y < 32; y++)
		for (int x = 0; x < 32; x++) {
			float dx = (x + 0.5f - 16) / 16, dy = (y + 0.5f - 16) / 16;
			float r = sqrtf(dx * dx + dy * dy);
			float ring = clampf(1.0f - fabsf(r - 0.86f) * 9.0f, 0, 1) * 0.8f + clampf(1 - r, 0, 1) * 0.12f;
			float hl = clampf(1.0f - sqrtf((dx + 0.35f) * (dx + 0.35f) + (dy + 0.35f) * (dy + 0.35f)) * 5.0f, 0, 1);
			float a = r < 1 ? clampf(ring + hl, 0, 1) : 0;
			g_tex[TEX_BUBBLE].px[y * 32 + x] = RGBA(255, 255, 255, (int)(a * 255));
			float g = clampf(1 - r, 0, 1);
			g_tex[TEX_GLOW].px[y * 32 + x] = RGBA(255, 255, 255, (int)(g * g * 255));
			float nz = r < 1 ? sqrtf(1 - r * r) : 0;
			float lit = 0.55f + 0.45f * clampf(-dx * 0.4f - dy * 0.6f + nz * 0.7f, 0, 1);
			float spec = powf(clampf(-dx * 0.35f - dy * 0.5f + nz * 0.8f, 0, 1), 18);
			int pl = clampi((int)((lit + spec) * 255), 0, 255);
			g_tex[TEX_PEARL].px[y * 32 + x] = RGBA(pl, pl, pl, r < 0.97f ? 255 : 0);
			// four-point sparkle
			float star = expf(-fabsf(dx) * 18) * expf(-fabsf(dy) * 2.2f) + expf(-fabsf(dy) * 18) * expf(-fabsf(dx) * 2.2f);
			star = clampf(star + g * g * g * 0.8f, 0, 1);
			g_tex[TEX_SPARK].px[y * 32 + x] = RGBA(255, 255, 255, (int)(star * 255));
		}
}

static void make_sand(void)
{
	alloc_tex(TEX_SAND, 64, 64, false);
	hseed = 4242;
	for (int i = 0; i < 64 * 64; i++) {
		int x = i % 64, y = i / 64;
		float l = 0.82f + hrand() * 0.18f + 0.06f * sinf(x * 0.39f + sinf(y * 0.21f) * 2.0f);
		int g = clampi((int)(l * 255), 0, 255);
		g_tex[TEX_SAND].px[i] = RGBA(g, g, g, 255);
	}
}

// Shine ramp: s = intensity across, t picks white (top rows) or a pearly hue.
static void make_spec(void)
{
	alloc_tex(TEX_SPEC, 32, 32, true);
	for (int y = 0; y < 32; y++)
		for (int x = 0; x < 32; x++) {
			float k = x / 31.0f;
			Col c;
			if (y < 4) c = col_scale(HEXC(0xFFFFFF), k);
			else c = col_scale(col_lerp(col_hsv((y - 4) / 27.0f, 0.5f, 1.0f, 1.0f), HEXC(0xFFFFFF), 0.25f), k);
			g_tex[TEX_SPEC].px[y * 32 + x] = c | 0xFF000000u;
		}
}

void tex_init_all(void)
{
	alloc_tex(TEX_WHITE, 8, 8, false);
	alloc_tex(TEX_MODEL, 8, 8, false); // replaced by custom_load() when a model is bundled
	for (int i = 0; i < 64; i++) g_tex[TEX_MODEL].px[i] = RGBA(255, 255, 255, 255);
	for (int k = 1; k <= TEX_MODEL_LAST - TEX_MODEL; k++) {
		alloc_tex(TEX_MODEL + k, 8, 8, false);
		for (int i = 0; i < 64; i++) g_tex[TEX_MODEL + k].px[i] = RGBA(255, 255, 255, 255);
	}
	for (int k = 0; k <= TEX_VARIANT_LAST - TEX_VARIANT0; k++) {
		alloc_tex(TEX_VARIANT0 + k, 8, 8, false);
		for (int i = 0; i < 64; i++) g_tex[TEX_VARIANT0 + k].px[i] = RGBA(255, 255, 255, 255);
	}
	for (int i = 0; i < 64; i++) g_tex[TEX_WHITE].px[i] = RGBA(255, 255, 255, 255);
	for (int d = 0; d < 4; d++) {
		alloc_tex(TEX_HAIR_SILK + d, HAIR_TW, HAIR_TH, false);
		gen_hair(g_tex[TEX_HAIR_SILK + d].px, HAIR_TW, HAIR_TH, d, false, 0, 0);
	}
	make_scalp();
	make_sprites();
	make_sand();
	make_spec();
	for (int t = 0; t < 2; t++)
		for (int p = 0; p < PARTS; p++) alloc_tex(TEX_PART(t, p), PART_W[p], PART_H[p], p != PART_LOCK);
}
