// paint.c - brushes, flood fill, undo, and the starting designs for every part.
#include "paint.h"
#include "math3d.h"
#include <stdlib.h>
#include <string.h>

static const char* const FACE_TPL[] = { "Doll", "Glam", "Sweet", "Blank" };
static const char* const TOP_TPL[] = { "Shells", "Bandeau", "Halter", "Scales", "Pearls", "Blank" };
static const char* const TAIL_TPL[] = { "Scales", "Ombre", "Chevron", "Glitter", "Blank" };
static const char* const FIN_TPL[] = { "Fan", "Fluke", "Veil", "Butterfly", "Spiky", "Blank" };
static const char* const LOCK_TPL[] = { "Silk", "Waves", "Curls", "Braids", "Blank" };
const int TPL_COUNT[PARTS] = { 4, 6, 5, 6, 5 };
const char* const* const TPL_NAMES[PARTS] = { FACE_TPL, TOP_TPL, TAIL_TPL, FIN_TPL, LOCK_TPL };

static inline float ch(Col c, int i) { return ((c >> (i * 8)) & 255) / 255.0f; }
static inline Col mkcol(float r, float g, float b, float a)
{
	return RGBA((int)(clampf(r, 0, 1) * 255 + 0.5f), (int)(clampf(g, 0, 1) * 255 + 0.5f),
	            (int)(clampf(b, 0, 1) * 255 + 0.5f), (int)(clampf(a, 0, 1) * 255 + 0.5f));
}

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

void canvas_init(Canvas* c, int tex, int part)
{
	memset(c, 0, sizeof(*c));
	c->tex = tex;
	c->part = part;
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

// The outfit canvas holds a front view and a back view side by side; mirroring
// happens within each half.
static float mirror_x(const Canvas* c, const Texture* t, float x)
{
	if (c->part == PART_TOP) {
		float half = t->w * 0.5f;
		return x < half ? half - x : half + (t->w - x);
	}
	return t->w - x;
}

static void stamp1(Texture* t, const Brush* b, float x, float y)
{
	float r = b->size;
	int x0 = (int)floorf(x - r * 1.6f - 1), x1 = (int)ceilf(x + r * 1.6f + 1);
	int y0 = (int)floorf(y - r * 1.6f - 1), y1 = (int)ceilf(y + r * 1.6f + 1);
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
				*p = over(*p, b->color, k * k * 0.16f * b->opacity);
			} else {
				float cov = clampf(r + 0.5f - d, 0, 1) * b->opacity;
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

static void stamp(const Canvas* c, Texture* t, const Brush* b, float x, float y)
{
	stamp1(t, b, x, y);
	if (b->mirror) stamp1(t, b, mirror_x(c, t, x), y);
}

static int coldiff(Col a, Col b)
{
	int d = 0;
	float aa = ch(a, 3), ba = ch(b, 3);
	for (int i = 0; i < 3; i++) d += abs((int)(ch(a, i) * aa * 255) - (int)(ch(b, i) * ba * 255));
	return d + abs((int)(aa * 255) - (int)(ba * 255)) * 2;
}

static void flood(Texture* t, int sx, int sy, Col to, float opacity)
{
	if (sx < 0 || sy < 0 || sx >= t->w || sy >= t->h) return;
	size_t n = (size_t)t->w * t->h;
	Col target = t->px[sy * t->w + sx];
	unsigned char* seen = calloc(n, 1);
	int* stack = malloc(sizeof(int) * n);
	int sp = 0;
	stack[sp++] = sy * t->w + sx;
	while (sp > 0) {
		int i = stack[--sp];
		if (seen[i]) continue;
		seen[i] = 1;
		if (coldiff(t->px[i], target) > 60) continue;
		t->px[i] = over(t->px[i], to, opacity);
		int x = i % t->w, y = i / t->w;
		if (sp + 4 >= (int)n) continue;
		if (x > 0 && !seen[i - 1]) stack[sp++] = i - 1;
		if (x < t->w - 1 && !seen[i + 1]) stack[sp++] = i + 1;
		if (y > 0 && !seen[i - t->w]) stack[sp++] = i - t->w;
		if (y < t->h - 1 && !seen[i + t->w]) stack[sp++] = i + t->w;
	}
	free(stack);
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
		Col to = b->color | 0xFF000000u;
		flood(t, (int)x, (int)y, to, b->opacity);
		if (b->mirror) flood(t, (int)mirror_x(c, t, x), (int)y, to, b->opacity);
	} else {
		c->down = true;
		c->lx = x; c->ly = y;
		stamp(c, t, b, x, y);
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
	for (int i = 1; i <= n; i++) stamp(c, t, b, c->lx + dx * i / n, c->ly + dy * i / n);
	c->lx = x; c->ly = y;
	tex_touch(c->tex);
	c->dirty = true;
}

void canvas_release(Canvas* c) { c->down = false; }

// ------------------------------------------------------------------ template helpers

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

typedef struct { int style; Col a, b; } TplArgs;
typedef void (*SampleFn)(Px*, float, float, const TplArgs*);

static void supersample(Col* px, int w, int h, int ss, SampleFn fn, const TplArgs* args)
{
	float inv = 1.0f / (ss * ss);
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			float r = 0, g = 0, b = 0, a = 0;
			for (int sy = 0; sy < ss; sy++)
				for (int sx = 0; sx < ss; sx++) {
					Px p = { 0, 0, 0, 0 };
					fn(&p, x + (sx + 0.5f) / ss, y + (sy + 0.5f) / ss, args);
					r += p.r; g += p.g; b += p.b; a += p.a;
				}
			a *= inv; r *= inv; g *= inv; b *= inv;
			px[y * w + x] = a > 0.002f ? mkcol(r / a, g / a, b / a, a) : 0;
		}
}

// ------------------------------------------------------------------ face

typedef struct { Col iris, shadow, lips, blush, liner, brow; float wing, shadowA; bool freckles; } FaceStyle;

static const FaceStyle FACE_STYLES[3] = {
	{ HEXC(0x3A8AE0), HEXC(0xF0A0C8), HEXC(0xE8708C), HEXC(0xFF8CA0), HEXC(0x1E1218), HEXC(0x7A5040), 3.0f, 0.5f, false },
	{ HEXC(0x3AA070), HEXC(0xB88050), HEXC(0xC8203C), HEXC(0xE87878), HEXC(0x140C10), HEXC(0x4A3024), 7.0f, 0.65f, false },
	{ HEXC(0x8A5A30), HEXC(0xF8C0A0), HEXC(0xF09080), HEXC(0xFF9C90), HEXC(0x2A1A14), HEXC(0x8A6048), 1.5f, 0.4f, true },
};

static void face_fn(Px* p, float x, float y, const TplArgs* args)
{
	const FaceStyle* s = &FACE_STYLES[args->style];
	float xm = x < 64 ? x : 128 - x;
	layer(p, s->blush, 0.3f * expf(-((xm - 31) * (xm - 31) + (y - 84) * (y - 84)) / 60.0f));
	const float tilt = 0.12f, ct = cosf(tilt), st = sinf(tilt);
	float px = xm - 41, py = y - 63;
	float ex = px * ct + py * st, ey = -px * st + py * ct;
	float ry = ey < 0 ? 6.8f : 5.0f, rx = 11.5f;
	float de = (sqrtf((ex / rx) * (ex / rx) + (ey / ry) * (ey / ry)) - 1.0f) * ry;
	float sh = expf(-((ex + 1) / 13) * ((ex + 1) / 13) * 2.5f - ((ey + 6) / 6.5f) * ((ey + 6) / 6.5f) * 2.5f);
	layer(p, s->shadow, sh * s->shadowA * (ey < 1 ? 1 : 0));
	if (xm > 28 && xm < 56) {
		float by = 46.5f + 0.018f * (xm - 44) * (xm - 44);
		float th = 0.5f + 1.1f * smoothstepf(28, 54, xm);
		layer(p, s->brow, (fabsf(y - by) < th ? 0.85f : 0) * smoothstepf(28, 32, xm));
	}
	layer(p, HEXC(0xB07A68), 0.35f * expf(-((xm - 61) * (xm - 61) + (y - 87) * (y - 87)) / 2.0f));
	{
		float dx = x - 64, dy = y - 101;
		float yt = -4.4f * (1 - (dx / 12.5f) * (dx / 12.5f)) + 1.3f * expf(-dx * dx / 5.0f);
		float yb = 5.0f * (1 - (dx / 11.5f) * (dx / 11.5f));
		if (fabsf(dx) < 12.5f && dy > yt && dy < 0) layer(p, col_scale(s->lips, 0.85f), 1);
		if (fabsf(dx) < 11.5f && dy >= 0 && dy < yb) layer(p, s->lips, 1);
		if (fabsf(dx) < 11.0f && fabsf(dy) < 0.45f) layer(p, col_scale(s->lips, 0.55f), 0.9f);
		layer(p, HEXC(0xFFFFFF), 0.4f * expf(-((dx * dx) / 6.0f + (dy - 2.2f) * (dy - 2.2f) / 0.8f)));
	}
	if (de < 0) {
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
	if (ey > 1 && fabsf(de) < 0.6f) layer(p, s->liner, 0.35f);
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

// ------------------------------------------------------------------ outfit (front | back)
// Canvas x 0-127 is the front view, 128-255 the back view. Coordinates are
// converted to body metres: X across (0 = centre), Y height above the hips.

#define TOP_W_M 0.34f
#define TOP_H_M 0.68f

static void top_fn(Px* p, float x, float y, const TplArgs* args)
{
	bool back = x >= 128;
	float fx = back ? x - 128 : x;
	float X = (fx / 128.0f - 0.5f) * TOP_W_M, Y = TOP_H_M - y / 256.0f * TOP_H_M;
	float ax = fabsf(X);
	Col c = args->a, light = col_lerp(c, HEXC(0xFFFFFF), 0.45f), dark = col_scale(c, 0.6f);
	const float bx = 0.059f, by = 0.368f; // bust centres
	switch (args->style) {
	case 0: { // seashells with halter straps
		if (!back) {
			float hx = ax - bx, hy = Y - 0.312f;
			float r = sqrtf(hx * hx + hy * hy), a = atan2f(hx, hy);
			float R = 0.07f * (1.0f + 0.05f * cosf(a * 9.0f));
			if (fabsf(a) < 1.08f && r < R) {
				float rib = 0.5f + 0.5f * cosf(a * 9.0f);
				Col sc = col_lerp(dark, light, 0.35f + 0.45f * rib * (r / R) + 0.2f * (Y - 0.31f) / 0.07f);
				layer(p, sc, 1);
				if (R - r < 0.004f) layer(p, light, 0.9f);
			}
			float t;
			if (seg_dist(ax, Y, 0.072f, 0.386f, 0.046f, 0.515f, &t) < 0.0035f) layer(p, c, 1);
		} else {
			if (fabsf(Y - 0.352f) < 0.006f) layer(p, c, 1);
			if (seg_dist(ax, Y, 0.0f, 0.53f, 0.034f, 0.53f, NULL) < 0.004f) layer(p, c, 1);
		}
		break;
	}
	case 1: { // bandeau with pleats and a knot
		float top = 0.405f - 0.012f * (ax / 0.15f), bot = 0.322f;
		if (Y > bot && Y < top) {
			float pleat = 0.5f + 0.5f * sinf((Y - bot) * 520.0f + ax * 40.0f);
			layer(p, col_lerp(c, light, 0.25f * pleat), 1);
			if (Y - bot < 0.004f || top - Y < 0.004f) layer(p, dark, 0.8f);
		}
		if (!back && ((X * X) / (0.02f * 0.02f) + ((Y - 0.365f) * (Y - 0.365f)) / (0.026f * 0.026f) < 1)) layer(p, light, 1);
		break;
	}
	case 2: { // halter triangles, under-band, neck ties
		if (!back) {
			float t;
			float lx = ax - bx;
			float w = 0.055f * (1.0f - (Y - 0.322f) / 0.1f);
			if (Y > 0.322f && Y < 0.42f && fabsf(lx + 0.012f * (Y - 0.322f) / 0.1f) < w) {
				layer(p, col_lerp(c, light, 0.3f * (Y - 0.322f) / 0.1f), 1);
				if (w - fabsf(lx) < 0.004f) layer(p, dark, 0.7f);
			}
			if (seg_dist(ax, Y, bx - 0.012f, 0.415f, 0.044f, 0.515f, &t) < 0.0035f) layer(p, c, 1);
		}
		if (Y > 0.308f && Y < 0.324f) layer(p, dark, 1);
		if (back) {
			float t;
			if (seg_dist(ax, Y, 0, 0.316f, 0.03f, 0.29f, &t) < 0.006f * (1 - t) + 0.002f) layer(p, c, 1);
			if (seg_dist(ax, Y, 0, 0.53f, 0.03f, 0.53f, NULL) < 0.004f) layer(p, c, 1);
		}
		break;
	}
	case 3: { // scale crop top with shoulder straps
		float bot = 0.305f + 0.008f * cosf(X * 140.0f);
		if (Y > bot && Y < 0.425f) {
			const float sx = 0.016f, sy = 0.013f;
			int row = (int)floorf(Y / sy);
			float off = (row & 1) ? sx * 0.5f : 0;
			float cx = floorf((X - off) / sx) * sx + off + sx * 0.5f;
			float d = sqrtf((X - cx) * (X - cx) + (Y - (row + 1) * sy) * (Y - (row + 1) * sy)) / (sx * 0.62f);
			layer(p, col_lerp(dark, c, 0.6f), 1);
			if (d < 1) layer(p, col_lerp(c, light, d * d), 1);
		}
		if (ax > 0.07f && ax < 0.085f && Y > 0.42f && Y < 0.47f) layer(p, c, 1);
		break;
	}
	case 4: { // strings of pearls
		Col pearl = col_lerp(c, HEXC(0xFFFFFF), 0.6f);
		const float pr = 0.0055f;
		for (int k = 0; k < 28; k++) {
			float a = TAU_F * k / 28;
			float px = bx + cosf(a) * 0.05f, py = by + sinf(a) * 0.045f;
			if (back) break;
			float d = sqrtf((ax - px) * (ax - px) + (Y - py) * (Y - py));
			if (d < pr) layer(p, col_lerp(pearl, HEXC(0xFFFFFF), clampf(1.2f - d / pr, 0, 1)), 1);
		}
		for (int k = 0; k < 15; k++) { // necklace / back string
			float px = k * 0.011f;
			float py = back ? 0.36f : 0.49f - 0.08f * (1 - (px / 0.16f) * (px / 0.16f));
			if (!back && px > 0.15f) continue;
			float d = sqrtf((ax - px) * (ax - px) + (Y - py) * (Y - py));
			if (d < pr) layer(p, col_lerp(pearl, HEXC(0xFFFFFF), clampf(1.2f - d / pr, 0, 1)), 1);
		}
		break;
	}
	default: break;
	}
}

// ------------------------------------------------------------------ tail

static float scale_rim(float x, float y)
{
	const float sx = 11, sy = 8.5f, r = 6.8f;
	int row = (int)floorf(y / sy);
	for (int rr = row; rr >= row - 1; rr--) {
		float off = (rr & 1) ? sx * 0.5f : 0;
		float cx = floorf((x - off) / sx) * sx + off + sx * 0.5f;
		for (int k = 0; k < 2; k++) {
			float ccx = cx + (k ? sx : 0) * ((x - cx) > 0 ? 1 : -1);
			float dx = x - ccx, dy = y - rr * sy;
			float d = sqrtf(dx * dx + dy * dy);
			if (dy >= -1.0f && d < r) return d / r;
		}
	}
	return -1;
}

static void tail_fn(Px* p, float x, float y, const TplArgs* args)
{
	if (args->style >= 4) return;
	float v = y / 256.0f;
	Col acc = args->a, light = col_lerp(acc, HEXC(0xFFFFFF), 0.5f);
	float sr = scale_rim(x, y);
	float scaleK = args->style == 0 ? 1.0f : 0.3f;
	if (args->style == 1) layer(p, acc, smoothstepf(0.12f, 0.92f, v) * 0.95f);
	if (args->style == 2) {
		float t = (y + fabsf(x - 64) * 0.7f) / 22.0f;
		float f = t - floorf(t);
		layer(p, acc, smoothstepf(0.0f, 0.06f, f) * (1 - smoothstepf(0.4f, 0.46f, f)) * 0.85f);
	}
	if (sr >= 0) {
		layer(p, acc, (0.18f + 0.35f * sr) * scaleK);
		layer(p, light, smoothstepf(0.72f, 0.95f, sr) * 0.85f * scaleK);
	}
	if (args->style == 3) {
		unsigned h = (unsigned)((int)(x / 3) * 7919 + (int)(y / 3) * 104729);
		h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
		if ((h & 15) == 0) {
			float cx = floorf(x / 3) * 3 + 1.5f, cy = floorf(y / 3) * 3 + 1.5f;
			float dx = fabsf(x - cx), dy = fabsf(y - cy);
			float star = (dx < 0.45f && dy < 1.5f) || (dy < 0.45f && dx < 1.5f) ? 1.0f : 0.0f;
			layer(p, (h & 16) ? HEXC(0xFFFFFF) : HEXC(0xFFE080), star);
		}
	}
	float wave = 11 + 2.0f * sinf(x * 0.2f);
	if (y < wave) layer(p, light, 0.85f * (1 - y / wave));
}

// ------------------------------------------------------------------ fins (the drawing IS the fin)

static float fin_shape(int style, float x, float y)
{
	float dx = x - 64, dy = y;
	float r = sqrtf(dx * dx + dy * dy) / 128.0f, a = atan2f(dx, dy);
	switch (style) {
	case 0: return (fabsf(a) < 1.15f && r < 0.74f + 0.05f * cosf(a * 8)) ? 1 : 0;
	case 1: { // whale-style fluke: two swept lobes
		for (int s = -1; s <= 1; s += 2) {
			float ca = 0.82f * s;
			float ux = sinf(ca), uy = cosf(ca);
			float lx = (dx * ux + dy * uy) / 128.0f, ly = (-dx * uy + dy * ux) / 128.0f;
			if (((lx - 0.36f) * (lx - 0.36f)) / (0.37f * 0.37f) + (ly * ly) / (0.16f * 0.16f) < 1) return 1;
		}
		return (r < 0.22f && fabsf(a) < 0.9f) ? 1 : 0;
	}
	case 2: return (fabsf(a) < 1.42f && r < 0.9f + 0.05f * sinf(a * 6)) ? 1 : 0;
	case 3: {
		float d1 = sqrtf((fabsf(dx) - 36) * (fabsf(dx) - 36) + (dy - 46) * (dy - 46));
		float d2 = sqrtf((fabsf(dx) - 22) * (fabsf(dx) - 22) + (dy - 94) * (dy - 94));
		return (d1 < 36 || d2 < 24 || (r < 0.2f && fabsf(a) < 1.2f)) ? 1 : 0;
	}
	case 4: return (fabsf(a) < 1.3f && r < 0.42f + 0.45f * powf(fabsf(cosf(a * 4.5f)), 3.0f)) ? 1 : 0;
	default: return 0;
	}
}

static void fin_fn(Px* p, float x, float y, const TplArgs* args)
{
	if (args->style >= 5) return;
	float in = fin_shape(args->style, x, y);
	if (in <= 0) return;
	float dx = x - 64, dy = y;
	float r = sqrtf(dx * dx + dy * dy) / 128.0f, a = atan2f(dx, dy);
	Col base = col_lerp(args->a, args->b, smoothstepf(0.2f, 0.95f, r) * 0.6f);
	Col light = col_lerp(base, HEXC(0xFFFFFF), 0.55f);
	float k = a / 0.15f;
	float ray = smoothstepf(0.75f, 1.0f, fabsf(k - floorf(k) - 0.5f) * 2);
	Col c = col_lerp(col_scale(base, 0.85f + 0.3f * r), light, ray * 0.6f);
	// lighter rim along the edge of the drawn shape
	float edge = 0;
	for (int i = 0; i < 4; i++) {
		float ox = (i == 0) - (i == 1), oy = (i == 2) - (i == 3);
		if (fin_shape(args->style, x + ox * 2.5f, y + oy * 2.5f) <= 0) edge = 1;
	}
	c = col_lerp(c, HEXC(0xFFFFFF), edge * 0.35f);
	p->r = ch(c, 0); p->g = ch(c, 1); p->b = ch(c, 2);
	p->a = 0.95f - 0.3f * clampf(r, 0, 1);
	p->r *= p->a; p->g *= p->a; p->b *= p->a; // premultiplied
}

// ------------------------------------------------------------------ dispatch

void tpl_apply(int part, Col* px, int style, Col a, Col b)
{
	TplArgs args = { style, a, b };
	int w = PART_W[part], h = PART_H[part];
	switch (part) {
	case PART_FACE:
		if (style >= 3) memset(px, 0, w * h * sizeof(Col));
		else supersample(px, w, h, 3, face_fn, &args);
		break;
	case PART_TOP: supersample(px, w, h, 2, top_fn, &args); break;
	case PART_TAIL: supersample(px, w, h, 2, tail_fn, &args); break;
	case PART_FIN: supersample(px, w, h, 3, fin_fn, &args); break;
	case PART_LOCK:
		if (style >= 4) memset(px, 0, w * h * sizeof(Col));
		else gen_hair(px, w, h, style, true, a, b);
		break;
	}
}
