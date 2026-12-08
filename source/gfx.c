#include "gfx.h"
#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

float v2len(V2 a) { return sqrtf(a.x * a.x + a.y * a.y); }

V2 v2norm(V2 a)
{
	float l = v2len(a);
	return l > 1e-6f ? v2mul(a, 1.0f / l) : v2(0, 1);
}

V2 v2rot(V2 a, float ang)
{
	float c = cosf(ang), s = sinf(ang);
	return v2(a.x * c - a.y * s, a.x * s + a.y * c);
}

// ---------------------------------------------------------------- colours

static inline int ch(Col c, int i) { return (c >> (i * 8)) & 255; }
static inline int clampi(int v) { return v < 0 ? 0 : (v > 255 ? 255 : v); }

Col col_lerp(Col a, Col b, float t)
{
	t = clampf(t, 0, 1);
	int r = (int)(ch(a, 0) + (ch(b, 0) - ch(a, 0)) * t);
	int g = (int)(ch(a, 1) + (ch(b, 1) - ch(a, 1)) * t);
	int bl = (int)(ch(a, 2) + (ch(b, 2) - ch(a, 2)) * t);
	int al = (int)(ch(a, 3) + (ch(b, 3) - ch(a, 3)) * t);
	return RGBA(r, g, bl, al);
}

Col col_scale(Col c, float k)
{
	return RGBA(clampi((int)(ch(c, 0) * k)), clampi((int)(ch(c, 1) * k)),
	            clampi((int)(ch(c, 2) * k)), ch(c, 3));
}

Col col_alpha(Col c, float a)
{
	return (c & 0x00FFFFFFu) | ((Col)clampi((int)(a * 255.0f)) << 24);
}

Col col_mulalpha(Col c, float a)
{
	return (c & 0x00FFFFFFu) | ((Col)clampi((int)(ch(c, 3) * a)) << 24);
}

Col col_light(Col c, float mul, Col add, float amt)
{
	return RGBA(clampi((int)(ch(c, 0) * mul + ch(add, 0) * amt)),
	            clampi((int)(ch(c, 1) * mul + ch(add, 1) * amt)),
	            clampi((int)(ch(c, 2) * mul + ch(add, 2) * amt)), ch(c, 3));
}

Col col_hsv(float h, float s, float v, float a)
{
	h = fmodf(h, 1.0f);
	if (h < 0) h += 1.0f;
	float r, g, b;
	int i = (int)(h * 6.0f);
	float f = h * 6.0f - i;
	float p = v * (1 - s), q = v * (1 - f * s), t = v * (1 - (1 - f) * s);
	switch (i % 6) {
	case 0: r = v; g = t; b = p; break;
	case 1: r = q; g = v; b = p; break;
	case 2: r = p; g = v; b = t; break;
	case 3: r = p; g = q; b = v; break;
	case 4: r = t; g = p; b = v; break;
	default: r = v; g = p; b = q; break;
	}
	return RGBA((int)(r * 255), (int)(g * 255), (int)(b * 255), clampi((int)(a * 255)));
}

void col_to_hsv(Col c, float* h, float* s, float* v)
{
	float r = ch(c, 0) / 255.0f, g = ch(c, 1) / 255.0f, b = ch(c, 2) / 255.0f;
	float mx = r > g ? (r > b ? r : b) : (g > b ? g : b);
	float mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
	float d = mx - mn;
	*v = mx;
	*s = mx > 1e-6f ? d / mx : 0;
	if (d < 1e-6f) { *h = 0; return; }
	float hh;
	if (mx == r) hh = (g - b) / d;
	else if (mx == g) hh = 2 + (b - r) / d;
	else hh = 4 + (r - g) / d;
	hh /= 6.0f;
	*h = hh < 0 ? hh + 1 : hh;
}

// ---------------------------------------------------------------- draw list

void dl_clear(DrawList* dl)
{
	dl->ntri = 0;
	dl->ntext = 0;
	dl->nimg = 0;
	dl->depth = 0;
}

void dl_tri(DrawList* dl, V2 a, Col ca, V2 b, Col cb, V2 c, Col cc)
{
	if (dl->ntri >= DL_MAX_TRIS) return;
	if (((ca | cb | cc) >> 24) == 0) return; // fully transparent
	Tri* t = &dl->tris[dl->ntri++];
	t->x[0] = a.x; t->y[0] = a.y; t->c[0] = ca;
	t->x[1] = b.x; t->y[1] = b.y; t->c[1] = cb;
	t->x[2] = c.x; t->y[2] = c.y; t->c[2] = cc;
	t->depth = dl->depth;
}

void dl_quad(DrawList* dl, V2 a, Col ca, V2 b, Col cb, V2 c, Col cc, V2 d, Col cd)
{
	dl_tri(dl, a, ca, b, cb, c, cc);
	dl_tri(dl, a, ca, c, cc, d, cd);
}

void dl_rect(DrawList* dl, float x, float y, float w, float h, Col tl, Col tr, Col bl, Col br)
{
	dl_quad(dl, v2(x, y), tl, v2(x + w, y), tr, v2(x + w, y + h), br, v2(x, y + h), bl);
}

void dl_rect_solid(DrawList* dl, float x, float y, float w, float h, Col c)
{
	dl_rect(dl, x, y, w, h, c, c, c, c);
}

void dl_ellipse(DrawList* dl, V2 c, float rx, float ry, float ang, Col inner, Col outer, int segs)
{
	float ca = cosf(ang), sa = sinf(ang);
	V2 prev = { 0, 0 };
	for (int i = 0; i <= segs; i++) {
		float a = (float)i / segs * 2.0f * (float)M_PI;
		float lx = cosf(a) * rx, ly = sinf(a) * ry;
		V2 p = v2(c.x + lx * ca - ly * sa, c.y + lx * sa + ly * ca);
		if (i > 0) dl_tri(dl, c, inner, prev, outer, p, outer);
		prev = p;
	}
}

void dl_circle(DrawList* dl, V2 c, float r, Col inner, Col outer, int segs)
{
	dl_ellipse(dl, c, r, r, 0, inner, outer, segs);
}

void dl_ring(DrawList* dl, V2 c, float r0, float r1, Col c0, Col c1, int segs)
{
	for (int i = 0; i < segs; i++) {
		float a0 = (float)i / segs * 2.0f * (float)M_PI;
		float a1 = (float)(i + 1) / segs * 2.0f * (float)M_PI;
		V2 d0 = v2(cosf(a0), sinf(a0)), d1 = v2(cosf(a1), sinf(a1));
		dl_quad(dl, v2add(c, v2mul(d0, r0)), c0, v2add(c, v2mul(d0, r1)), c1,
		        v2add(c, v2mul(d1, r1)), c1, v2add(c, v2mul(d1, r0)), c0);
	}
}

static void corner(DrawList* dl, V2 c, float r, float a0, Col col)
{
	const int segs = 4;
	for (int i = 0; i < segs; i++) {
		float t0 = a0 + (float)i / segs * (float)M_PI * 0.5f;
		float t1 = a0 + (float)(i + 1) / segs * (float)M_PI * 0.5f;
		dl_tri(dl, c, col, v2(c.x + cosf(t0) * r, c.y + sinf(t0) * r), col,
		       v2(c.x + cosf(t1) * r, c.y + sinf(t1) * r), col);
	}
}

void dl_roundrect(DrawList* dl, float x, float y, float w, float h, float r, Col c)
{
	if (r * 2 > w) r = w / 2;
	if (r * 2 > h) r = h / 2;
	dl_rect_solid(dl, x + r, y, w - 2 * r, h, c);
	dl_rect_solid(dl, x, y + r, r, h - 2 * r, c);
	dl_rect_solid(dl, x + w - r, y + r, r, h - 2 * r, c);
	const float hp = (float)M_PI * 0.5f;
	corner(dl, v2(x + r, y + r), r, (float)M_PI, c);
	corner(dl, v2(x + w - r, y + r), r, -hp, c);
	corner(dl, v2(x + w - r, y + h - r), r, 0, c);
	corner(dl, v2(x + r, y + h - r), r, hp, c);
}

void dl_line(DrawList* dl, V2 a, V2 b, float w, Col ca, Col cb)
{
	V2 n = v2mul(v2perp(v2norm(v2sub(b, a))), w * 0.5f);
	dl_quad(dl, v2add(a, n), ca, v2add(b, n), cb, v2sub(b, n), cb, v2sub(a, n), ca);
}

void dl_ribbon(DrawList* dl, const V2* pts, int n, const float* widths, const Col* cols, float edgeShade)
{
	if (n < 2) return;
	V2 L[64], R[64];
	if (n > 64) n = 64;
	for (int i = 0; i < n; i++) {
		V2 d;
		if (i == 0) d = v2sub(pts[1], pts[0]);
		else if (i == n - 1) d = v2sub(pts[n - 1], pts[n - 2]);
		else d = v2add(v2norm(v2sub(pts[i], pts[i - 1])), v2norm(v2sub(pts[i + 1], pts[i])));
		V2 nrm = v2mul(v2perp(v2norm(d)), widths[i] * 0.5f);
		L[i] = v2add(pts[i], nrm);
		R[i] = v2sub(pts[i], nrm);
	}
	for (int i = 0; i < n - 1; i++) {
		Col c0 = cols[i], c1 = cols[i + 1];
		if (edgeShade > 0) {
			// left edge darker (shadow side), right edge slightly darker, centre bright
			Col l0 = col_scale(c0, 1.0f - edgeShade), l1 = col_scale(c1, 1.0f - edgeShade);
			Col r0 = col_scale(c0, 1.0f - edgeShade * 0.45f), r1 = col_scale(c1, 1.0f - edgeShade * 0.45f);
			Col m0 = col_scale(c0, 1.0f + edgeShade * 0.25f), m1 = col_scale(c1, 1.0f + edgeShade * 0.25f);
			dl_quad(dl, L[i], l0, L[i + 1], l1, pts[i + 1], m1, pts[i], m0);
			dl_quad(dl, pts[i], m0, pts[i + 1], m1, R[i + 1], r1, R[i], r0);
		} else {
			dl_quad(dl, L[i], c0, L[i + 1], c1, R[i + 1], c1, R[i], c0);
		}
	}
}

void dl_star(DrawList* dl, V2 c, float r0, float r1, int points, float ang, Col inner, Col outer)
{
	int n = points * 2;
	V2 prev = { 0, 0 };
	for (int i = 0; i <= n; i++) {
		float a = ang + (float)i / n * 2.0f * (float)M_PI;
		float r = (i & 1) ? r0 : r1;
		V2 p = v2(c.x + cosf(a) * r, c.y + sinf(a) * r);
		if (i > 0) dl_tri(dl, c, inner, prev, outer, p, outer);
		prev = p;
	}
}

void dl_text(DrawList* dl, float x, float y, float scale, Col col, int flags, const char* str)
{
	if (dl->ntext >= DL_MAX_TEXTS) return;
	TextCmd* t = &dl->texts[dl->ntext++];
	strncpy(t->str, str, sizeof(t->str) - 1);
	t->str[sizeof(t->str) - 1] = 0;
	t->x = x; t->y = y; t->scale = scale; t->col = col; t->flags = flags; t->depth = dl->depth;
}

void dl_image(DrawList* dl, int tex, float x, float y, float w, float h)
{
	if (dl->nimg >= DL_MAX_IMGS) return;
	ImgCmd* m = &dl->imgs[dl->nimg++];
	m->tex = tex; m->x = x; m->y = y; m->w = w; m->h = h; m->atTri = dl->ntri;
}
