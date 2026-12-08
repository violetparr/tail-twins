// paint.c - brushes, flood fill, undo, and the starting designs (templates).
#include "paint.h"
#include "math3d.h"
#include <stdlib.h>
#include <string.h>

const char* const FACE_TPL_NAMES[FACE_TPLS] = { "Doll", "Glam", "Sweet", "Blank" };
const char* const TAIL_TPL_NAMES[TAIL_TPLS] = { "Scales", "Ombre", "Chevron", "Glitter" };
const char* const FIN_TPL_NAMES[FIN_TPLS] = { "Rays", "Lace", "Ombre" };

static inline float ch(Col c, int i) { return ((c >> (i * 8)) & 255) / 255.0f; }
static inline Col mkcol(float r, float g, float b, float a)
{
	return RGBA((int)(clampf(r, 0, 1) * 255 + 0.5f), (int)(clampf(g, 0, 1) * 255 + 0.5f),
	            (int)(clampf(b, 0, 1) * 255 + 0.5f), (int)(clampf(a, 0, 1) * 255 + 0.5f));
}

// straight-alpha "source over"
static Col over(Col d, Col s, float sa)
{
	if (sa <= 0) return d;
	float da = ch(d, 3);
	float oa = sa + da * (1 - sa);
	if (oa <= 1e-4f) return 0;
	float k = da * (1 - sa);
	return mkcol((ch(s, 0) * sa + ch(d, 0) * k) / oa, (ch(s, 1) * sa + ch(d, 1) * k) / oa,
	             (ch(s, 2) * sa + ch(d, 2) * k) / oa, oa);
}

// ------------------------------------------------------------------ canvas

void canvas_init(Canvas* c, int tex)
{
	memset(c, 0, sizeof(*c));
	c->tex = tex;
	c->undo = calloc((size_t)g_tex[tex].w * g_tex[tex].h, sizeof(Col));
}

void canvas_snapshot(Canvas* c)
{
	Texture* t = &g_tex[c->tex];
	memcpy(c->undo, t->px, (size_t)t->w * t->h * sizeof(Col));
	c->hasUndo = true;
}

void canvas_undo(Canvas* c)
{
	if (!c->hasUndo) return;
	Texture* t = &g_tex[c->tex];
	size_t n = (size_t)t->w * t->h;
	for (size_t i = 0; i < n; i++) { Col tmp = t->px[i]; t->px[i] = c->undo[i]; c->undo[i] = tmp; }
	tex_touch(c->tex);
	c->dirty = true;
}

void canvas_clear(Canvas* c)
{
	canvas_snapshot(c);
	Texture* t = &g_tex[c->tex];
	memset(t->px, 0, (size_t)t->w * t->h * sizeof(Col));
	tex_touch(c->tex);
	c->dirty = true;
}

static void stamp1(Texture* t, const Brush* b, float x, float y)
{
	float r = b->size;
	int x0 = (int)floorf(x - r - 1), x1 = (int)ceilf(x + r + 1);
	int y0 = (int)floorf(y - r - 1), y1 = (int)ceilf(y + r + 1);
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > t->w - 1) x1 = t->w - 1;
	if (y1 > t->h - 1) y1 = t->h - 1;
	for (int py = y0; py <= y1; py++)
		for (int px = x0; px <= x1; px++) {
			float d = sqrtf((px + 0.5f - x) * (px + 0.5f - x) + (py + 0.5f - y) * (py + 0.5f - y));
			Col* p = &t->px[py * t->w + px];
			if (b->tool == TOOL_AIR) {
				float k = 1.0f - d / (r * 1.6f);
				if (k <= 0) continue;
				*p = over(*p, b->color, k * k * 0.16f);
			} else {
				float cov = clampf(r + 0.5f - d, 0, 1);
				if (cov <= 0) continue;
				if (b->tool == TOOL_ERASE) {
					float a = ch(*p, 3) * (1 - cov);
					*p = (*p & 0x00FFFFFFu) | ((Col)(a * 255 + 0.5f) << 24);
				} else {
					*p = over(*p, b->color, cov);
				}
			}
		}
}

static void stamp(Texture* t, const Brush* b, float x, float y)
{
	stamp1(t, b, x, y);
	if (b->mirror) stamp1(t, b, t->w - x, y);
}

static int* fillStack;

static int coldiff(Col a, Col b)
{
	int d = 0;
	float aa = ch(a, 3), ba = ch(b, 3);
	for (int i = 0; i < 3; i++) d += abs((int)(ch(a, i) * aa * 255) - (int)(ch(b, i) * ba * 255));
	return d + abs((int)(aa * 255) - (int)(ba * 255)) * 2;
}

static void flood(Texture* t, int sx, int sy, Col to)
{
	if (sx < 0 || sy < 0 || sx >= t->w || sy >= t->h) return;
	if (!fillStack) fillStack = malloc(sizeof(int) * TAIL_W * TAIL_H * 2);
	Col target = t->px[sy * t->w + sx];
	if (target == to) return;
	unsigned char* seen = calloc((size_t)t->w * t->h, 1);
	int sp = 0;
	fillStack[sp++] = sy * t->w + sx;
	while (sp > 0) {
		int i = fillStack[--sp];
		if (seen[i]) continue;
		seen[i] = 1;
		if (coldiff(t->px[i], target) > 60) continue;
		t->px[i] = to;
		int x = i % t->w, y = i / t->w;
		if (sp + 4 >= TAIL_W * TAIL_H * 2) continue;
		if (x > 0) fillStack[sp++] = i - 1;
		if (x < t->w - 1) fillStack[sp++] = i + 1;
		if (y > 0) fillStack[sp++] = i - t->w;
		if (y < t->h - 1) fillStack[sp++] = i + t->w;
	}
	free(seen);
}

bool canvas_press(Canvas* c, Brush* b, float x, float y, Col base)
{
	Texture* t = &g_tex[c->tex];
	if (b->tool == TOOL_PICK) {
		int ix = (int)clampf(x, 0, t->w - 1), iy = (int)clampf(y, 0, t->h - 1);
		Col p = t->px[iy * t->w + ix];
		float a = ch(p, 3);
		b->color = mkcol(ch(base, 0) + (ch(p, 0) - ch(base, 0)) * a, ch(base, 1) + (ch(p, 1) - ch(base, 1)) * a,
		                 ch(base, 2) + (ch(p, 2) - ch(base, 2)) * a, 1);
		b->tool = TOOL_PEN;
		return true;
	}
	canvas_snapshot(c);
	if (b->tool == TOOL_FILL) {
		flood(t, (int)x, (int)y, b->color | 0xFF000000u);
		if (b->mirror) flood(t, (int)(t->w - x), (int)y, b->color | 0xFF000000u);
	} else {
		c->down = true;
		c->lx = x; c->ly = y;
		stamp(t, b, x, y);
	}
	tex_touch(c->tex);
	c->dirty = true;
	return false;
}

void canvas_drag(Canvas* c, const Brush* b, float x, float y)
{
	if (!c->down) return;
	Texture* t = &g_tex[c->tex];
	float dx = x - c->lx, dy = y - c->ly;
	float dist = sqrtf(dx * dx + dy * dy);
	float step = b->size * (b->tool == TOOL_AIR ? 0.5f : 0.3f);
	if (step < 0.5f) step = 0.5f;
	if (dist < step) return;
	int n = (int)(dist / step);
	for (int i = 1; i <= n; i++) stamp(t, b, c->lx + dx * i / n, c->ly + dy * i / n);
	c->lx = x; c->ly = y;
	tex_touch(c->tex);
	c->dirty = true;
}

void canvas_release(Canvas* c) { c->down = false; }

// ------------------------------------------------------------------ templates

typedef struct { float r, g, b, a; } Px; // premultiplied accumulator

static void layer(Px* p, Col c, float cov)
{
	if (cov <= 0) return;
	cov = clampf(cov, 0, 1);
	p->r = ch(c, 0) * cov + p->r * (1 - cov);
	p->g = ch(c, 1) * cov + p->g * (1 - cov);
	p->b = ch(c, 2) * cov + p->b * (1 - cov);
	p->a = cov + p->a * (1 - cov);
}

static float seg_dist(float px, float py, float ax, float ay, float bx, float by, float* t)
{
	float vx = bx - ax, vy = by - ay;
	float k = clampf(((px - ax) * vx + (py - ay) * vy) / (vx * vx + vy * vy), 0, 1);
	if (t) *t = k;
	float dx = px - ax - vx * k, dy = py - ay - vy * k;
	return sqrtf(dx * dx + dy * dy);
}

typedef struct { Col iris, shadow, lips, blush, liner, brow; float wing, shadowA; bool freckles; } FaceStyle;

static const FaceStyle FACE_STYLES[3] = {
	{ HEXC(0x3A8AE0), HEXC(0xF0A0C8), HEXC(0xE8708C), HEXC(0xFF8CA0), HEXC(0x1E1218), HEXC(0x7A5040), 3.0f, 0.5f, false },
	{ HEXC(0x3AA070), HEXC(0xB88050), HEXC(0xC8203C), HEXC(0xE87878), HEXC(0x140C10), HEXC(0x4A3024), 7.0f, 0.65f, false },
	{ HEXC(0x8A5A30), HEXC(0xF8C0A0), HEXC(0xF09080), HEXC(0xFF9C90), HEXC(0x2A1A14), HEXC(0x8A6048), 1.5f, 0.4f, true },
};

static void face_sample(Px* p, float x, float y, const FaceStyle* s)
{
	float xm = x < 64 ? x : 128 - x; // mirrored: everything is drawn on the left half
	// blush
	layer(p, s->blush, 0.3f * expf(-((xm - 31) * (xm - 31) + (y - 84) * (y - 84)) / 60.0f));
	// eye-local frame, outer corner tilted upward
	const float tilt = 0.12f, ct = cosf(tilt), st = sinf(tilt);
	float px = xm - 41, py = y - 63;
	float ex = px * ct + py * st, ey = -px * st + py * ct;
	float ry = ey < 0 ? 6.8f : 5.0f, rx = 11.5f;
	float de = (sqrtf((ex / rx) * (ex / rx) + (ey / ry) * (ey / ry)) - 1.0f) * ry;
	float inEye = de < 0 ? 1.0f : 0.0f;
	// eyeshadow
	float sh = expf(-((ex + 1) / 13) * ((ex + 1) / 13) * 2.5f - ((ey + 6) / 6.5f) * ((ey + 6) / 6.5f) * 2.5f);
	layer(p, s->shadow, sh * s->shadowA * (ey < 1 ? 1 : 0));
	// brow arch
	if (xm > 28 && xm < 56) {
		float by = 46.5f + 0.018f * (xm - 44) * (xm - 44);
		float th = 0.5f + 1.1f * smoothstepf(28, 54, xm);
		layer(p, s->brow, (fabsf(y - by) < th ? 0.85f : 0) * smoothstepf(28, 32, xm));
	}
	// nose
	layer(p, HEXC(0xB07A68), 0.35f * expf(-((xm - 61) * (xm - 61) + (y - 87) * (y - 87)) / 2.0f));
	// lips
	{
		float dx = x - 64, dy = y - 101;
		float yt = -4.4f * (1 - (dx / 12.5f) * (dx / 12.5f)) + 1.3f * expf(-dx * dx / 5.0f);
		float yb = 5.0f * (1 - (dx / 11.5f) * (dx / 11.5f));
		if (fabsf(dx) < 12.5f && dy > yt && dy < 0) layer(p, col_scale(s->lips, 0.85f), 1);
		if (fabsf(dx) < 11.5f && dy >= 0 && dy < yb) layer(p, s->lips, 1);
		if (fabsf(dx) < 11.0f && fabsf(dy) < 0.45f) layer(p, col_scale(s->lips, 0.55f), 0.9f);
		layer(p, HEXC(0xFFFFFF), 0.4f * expf(-((dx * dx) / 6.0f + (dy - 2.2f) * (dy - 2.2f) / 0.8f)));
	}
	// eye white, iris, pupil, highlights
	if (inEye > 0) {
		layer(p, HEXC(0xFBF8F6), 1);
		float ix = ex - 0.5f, iy = ey - 0.8f;
		float ir = sqrtf(ix * ix + iy * iy);
		if (ir < 5.8f) {
			float k = ir / 5.8f;
			Col ic = col_lerp(col_scale(s->iris, 1.35f), col_scale(s->iris, 0.55f), k * k);
			if (iy < -2) ic = col_scale(ic, 0.8f);
			layer(p, ic, 1);
			if (ir < 2.6f) layer(p, HEXC(0x0F0A14), 1);
		}
		if ((ex - 2.4f) * (ex - 2.4f) + (ey + 2.0f) * (ey + 2.0f) < 2.9f) layer(p, HEXC(0xFFFFFF), 1);
		if ((ex + 2.0f) * (ex + 2.0f) + (ey - 2.6f) * (ey - 2.6f) < 0.8f) layer(p, HEXC(0xFFFFFF), 0.8f);
	}
	// lower lash line
	if (ey > 1 && fabsf(de) < 0.6f) layer(p, s->liner, 0.35f);
	// upper liner thickening toward the outer corner, plus wing and lashes
	if (ey < 1.5f) {
		float th = 1.1f + 1.2f * smoothstepf(0, -11, ex);
		if (fabsf(de - 0.4f) < th * 0.5f) layer(p, s->liner, 1);
	}
	{
		float t;
		float d = seg_dist(ex, ey, -11, -1.5f, -11 - s->wing, -1.5f - s->wing * 0.55f, &t);
		if (d < 0.9f * (1 - t) + 0.15f) layer(p, s->liner, 1);
		for (int k = 0; k < 3; k++) {
			float lx = -9.0f + k * 3.0f;
			float ly = -6.8f * sqrtf(fmaxf(0, 1 - (lx / rx) * (lx / rx)));
			float d2 = seg_dist(ex, ey, lx, ly, lx - 2.0f, ly - 2.8f, &t);
			if (d2 < 0.55f * (1 - t) + 0.1f) layer(p, s->liner, 1);
		}
	}
	if (s->freckles) {
		static const float FX[7] = { 44, 48, 51, 46, 54, 41, 50 }, FY[7] = { 78, 76, 81, 83, 78, 81, 85 };
		for (int k = 0; k < 7; k++)
			if ((xm - FX[k]) * (xm - FX[k]) + (y - FY[k]) * (y - FY[k]) < 0.8f) layer(p, HEXC(0x9A6040), 0.5f);
	}
}

static void supersample(Col* px, int w, int h, void (*fn)(Px*, float, float, const void*), const void* ud)
{
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			float r = 0, g = 0, b = 0, a = 0;
			for (int sy = 0; sy < 3; sy++)
				for (int sx = 0; sx < 3; sx++) {
					Px p = { 0, 0, 0, 0 };
					fn(&p, x + (sx + 0.5f) / 3.0f, y + (sy + 0.5f) / 3.0f, ud);
					r += p.r; g += p.g; b += p.b; a += p.a;
				}
			a /= 9; r /= 9; g /= 9; b /= 9;
			px[y * w + x] = a > 0.002f ? mkcol(r / a, g / a, b / a, a) : 0;
		}
}

static void face_fn(Px* p, float x, float y, const void* ud) { face_sample(p, x, y, (const FaceStyle*)ud); }

void tpl_face(Col* px, int style)
{
	if (style < 0 || style >= 3) { memset(px, 0, FACE_W * FACE_H * sizeof(Col)); return; }
	supersample(px, FACE_W, FACE_H, face_fn, &FACE_STYLES[style]);
}

typedef struct { Col acc; int style; } TailStyle;

static float scale_rim(float x, float y, float* inner)
{
	const float sx = 11, sy = 8.5f, r = 6.8f;
	int row = (int)floorf(y / sy);
	float best = -1;
	*inner = 0;
	for (int rr = row; rr >= row - 1; rr--) {
		float off = (rr & 1) ? sx * 0.5f : 0;
		float cx = floorf((x - off) / sx) * sx + off + sx * 0.5f;
		for (int k = 0; k < 2; k++) {
			float ccx = cx + (k ? sx : 0) * ((x - cx) > 0 ? 1 : -1);
			float dx = x - ccx, dy = y - rr * sy;
			float d = sqrtf(dx * dx + dy * dy);
			if (dy >= -1.0f && d < r) { best = d / r; *inner = 1; return best; }
		}
	}
	return best;
}

static void tail_fn(Px* p, float x, float y, const void* ud)
{
	const TailStyle* s = (const TailStyle*)ud;
	float v = y / TAIL_H;
	Col light = col_lerp(s->acc, HEXC(0xFFFFFF), 0.5f);
	float inner;
	float sr = scale_rim(x, y, &inner);
	float scaleK = s->style == 0 ? 1.0f : 0.3f;
	switch (s->style) {
	case 1: layer(p, s->acc, smoothstepf(0.12f, 0.92f, v) * 0.95f); break;
	case 2: {
		float t = (y + fabsf(x - 64) * 0.7f) / 22.0f;
		float f = t - floorf(t);
		layer(p, s->acc, smoothstepf(0.0f, 0.06f, f) * (1 - smoothstepf(0.4f, 0.46f, f)) * 0.85f);
		break;
	}
	default: break;
	}
	if (sr >= 0) {
		layer(p, s->acc, (0.18f + 0.35f * sr) * scaleK);
		layer(p, light, smoothstepf(0.72f, 0.95f, sr) * 0.85f * scaleK);
	}
	if (s->style == 3) {
		unsigned h = (unsigned)((int)(x / 3) * 7919 + (int)(y / 3) * 104729);
		h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
		if ((h & 15) == 0) {
			float cx = floorf(x / 3) * 3 + 1.5f, cy = floorf(y / 3) * 3 + 1.5f;
			float dx = fabsf(x - cx), dy = fabsf(y - cy);
			float star = (dx < 0.45f && dy < 1.5f) || (dy < 0.45f && dx < 1.5f) ? 1.0f : 0.0f;
			layer(p, (h & 16) ? HEXC(0xFFFFFF) : HEXC(0xFFE080), star);
		}
	}
	// shimmering waistband where scales begin
	float wave = 11 + 2.0f * sinf(x * 0.2f);
	if (y < wave) layer(p, light, 0.85f * (1 - y / wave));
}

void tpl_tail(Col* px, int style, Col accent)
{
	TailStyle s = { accent, style };
	supersample(px, TAIL_W, TAIL_H, tail_fn, &s);
}

static void fin_fn(Px* p, float x, float y, const void* ud)
{
	const TailStyle* s = (const TailStyle*)ud;
	float dx = x - 64, dy = y;
	float r = sqrtf(dx * dx + dy * dy) / 128.0f;
	float a = atan2f(dx, dy);
	Col light = col_lerp(s->acc, HEXC(0xFFFFFF), 0.55f);
	if (s->style == 2) { layer(p, s->acc, smoothstepf(0.0f, 1.0f, r) * 0.9f); return; }
	layer(p, s->acc, smoothstepf(0.3f, 1.0f, r) * 0.75f);
	float k = a / 0.16f;
	float f = fabsf(k - floorf(k) - 0.5f) * 2;
	layer(p, light, smoothstepf(0.8f, 1.0f, f) * clampf(0.25f + r, 0, 1) * 0.7f);
	if (s->style == 1) {
		float ka = a / 0.12f;
		float fa = ka - floorf(ka) - 0.5f;
		float d = sqrtf((fa * 0.12f * r * 128) * (fa * 0.12f * r * 128) + ((r - 0.86f) * 128) * ((r - 0.86f) * 128));
		layer(p, HEXC(0xFFFFFF), clampf(2.4f - d, 0, 1) * 0.85f);
		layer(p, HEXC(0xFFFFFF), clampf(0.8f - fabsf(r - 0.74f) * 128, 0, 1) * 0.6f);
	}
}

void tpl_fin(Col* px, int style, Col accent)
{
	TailStyle s = { accent, style };
	supersample(px, FIN_W, FIN_H, fin_fn, &s);
}
