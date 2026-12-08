// tex.c - procedural textures: hair card designs, scalp, bubbles, sand.
#include "tex.h"
#include "math3d.h"
#include <stdlib.h>
#include <string.h>

Texture g_tex[TEX_COUNT];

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
typedef struct { float a[64 * 128], l[64 * 128]; } StrandBuf;
static StrandBuf sb;

static void stamp(float x, float y, float rad, float bright, float alpha)
{
	int x0 = (int)floorf(x - rad - 1), x1 = (int)ceilf(x + rad + 1);
	int y0 = (int)floorf(y - rad - 1), y1 = (int)ceilf(y + rad + 1);
	for (int py = y0; py <= y1; py++) {
		if (py < 0 || py >= 128) continue;
		for (int px = x0; px <= x1; px++) {
			int wx = (px % 64 + 64) % 64; // wrap across the card so edges stay soft
			float d = sqrtf((px + 0.5f - x) * (px + 0.5f - x) + (py + 0.5f - y) * (py + 0.5f - y));
			float c = clampf(rad + 0.5f - d, 0, 1) * alpha;
			if (c <= 0) continue;
			int i = py * 64 + wx;
			if (c >= sb.a[i] * 0.98f) sb.l[i] = bright;
			if (c > sb.a[i]) sb.a[i] = c;
		}
	}
}

static void make_hair(int id, int design)
{
	alloc_tex(id, 64, 128, false);
	memset(&sb, 0, sizeof(sb));
	hseed = 77u + design * 1013u;
	int strands = design == 3 ? 0 : 84;
	for (int s = 0; s < strands; s++) {
		float c = 6 + hrand() * 52;             // strand centre across the card
		float len = 0.78f + hrand() * 0.22f;    // ragged tips
		float br = 0.62f + hrand() * 0.38f;
		float ph = hrand() * TAU_F;
		float rad = 0.7f + hrand() * 0.6f;
		for (float v = 0; v < len; v += 0.5f / 128.0f) {
			float taper = 1.0f - smoothstepf(len - 0.25f, len, v);
			float x = c, b = br;
			// strands gather toward the centre near the tip
			x = 32 + (x - 32) * (1.0f - 0.55f * v * v);
			if (design == 1) { // waves
				x += sinf(v * TAU_F * 3.2f + ph * 0.3f) * 6.0f * smoothstepf(0.05f, 0.3f, v);
				b *= 0.8f + 0.25f * cosf(v * TAU_F * 3.2f);
			} else if (design == 2) { // ringlet curls in the lower half
				float k = smoothstepf(0.35f, 0.6f, v);
				float a = v * TAU_F * 7.0f + ph * 0.15f;
				x += sinf(a) * 9.0f * k;
				b *= 1.0f - 0.35f * k * (0.5f - 0.5f * cosf(a));
			}
			stamp(x, v * 128.0f, rad * (0.4f + 0.6f * taper), b, 0.35f + 0.65f * taper);
		}
	}
	if (design == 3) { // braid: three plaited bundles, each made of fine strands
		for (int bundle = 0; bundle < 3; bundle++) {
			for (int s = 0; s < 14; s++) {
				float off = (hrand() - 0.5f) * 7.0f;
				float br = 0.65f + hrand() * 0.3f;
				for (float v = 0; v < 0.97f; v += 0.4f / 128.0f) {
					float a = v * TAU_F * 4.5f + bundle * TAU_F / 3.0f;
					float x = 32 + sinf(a) * 14.0f * (1.0f - 0.4f * v) + off * (0.6f + 0.4f * cosf(a));
					float depth = 0.5f + 0.5f * cosf(a);
					float taper = 1.0f - smoothstepf(0.85f, 0.97f, v);
					stamp(x, v * 128.0f, 0.9f * taper + 0.2f, br * (0.55f + 0.5f * depth), 0.5f + 0.5f * depth);
				}
			}
		}
	}
	for (int y = 0; y < 128; y++)
		for (int x = 0; x < 64; x++) {
			int i = y * 64 + x;
			float v = y / 128.0f;
			float sheen = 0.28f * expf(-(v - 0.22f) * (v - 0.22f) / 0.006f);
			// solid core so the card reads as a full lock of hair, strands on top
			float u = (x + 0.5f) / 64.0f;
			float narrow = design == 3 ? 0.55f : 1.0f - 0.5f * v * v;
			float uu = 0.5f + (u - 0.5f) / narrow;
			float core = smoothstepf(0.06f, 0.24f, uu) * (1 - smoothstepf(0.76f, 0.94f, uu)) * (1 - smoothstepf(0.72f, 0.9f, v));
			float a = fmaxf(sb.a[i], core * 0.9f);
			float lum = sb.a[i] > 0.2f ? sb.l[i] : 0.5f;
			float l = clampf(lum * (0.85f + sheen), 0, 1);
			int g = (int)(l * 255);
			g_tex[id].px[i] = RGBA(g, g, g, clampi((int)(a * 255), 0, 255));
		}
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
			int g = clampi((int)(l * 235), 0, 255);
			g_tex[TEX_SCALP].px[y * 64 + x] = RGBA(g, g, g, 255);
		}
}

static void make_sprites(void)
{
	alloc_tex(TEX_BUBBLE, 32, 32, true);
	alloc_tex(TEX_GLOW, 32, 32, true);
	alloc_tex(TEX_PEARL, 32, 32, true);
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
			// pearl: lit sphere with a soft rim
			float nz = r < 1 ? sqrtf(1 - r * r) : 0;
			float lit = 0.55f + 0.45f * clampf(-dx * 0.4f - dy * 0.6f + nz * 0.7f, 0, 1);
			float spec = powf(clampf(-dx * 0.35f - dy * 0.5f + nz * 0.8f, 0, 1), 18);
			int pl = clampi((int)((lit + spec) * 255), 0, 255);
			g_tex[TEX_PEARL].px[y * 32 + x] = RGBA(pl, pl, pl, r < 0.97f ? 255 : 0);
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

void tex_init_all(void)
{
	alloc_tex(TEX_WHITE, 8, 8, false);
	for (int i = 0; i < 64; i++) g_tex[TEX_WHITE].px[i] = RGBA(255, 255, 255, 255);
	for (int d = 0; d < 4; d++) make_hair(TEX_HAIR_SILK + d, d);
	make_scalp();
	make_sprites();
	make_sand();
	for (int t = 0; t < 2; t++) {
		alloc_tex(TEX_FACE(t), FACE_W, FACE_H, true);
		alloc_tex(TEX_TAIL(t), TAIL_W, TAIL_H, true);
		alloc_tex(TEX_FIN(t), FIN_W, FIN_H, true);
	}
}
