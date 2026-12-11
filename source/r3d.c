#include "r3d.h"
#include <stdlib.h>
#include <string.h>

typedef struct { float spec, env, rim, diffuse; int exp; bool metal, irid; } FinishDef;
static const FinishDef FINISH[FINISHES] = {
	/* matte   */ { 0.00f, 0.00f, 0.10f, 1.00f, 8, false, false },
	/* satin   */ { 0.24f, 0.10f, 0.20f, 1.00f, 8, false, false },
	/* gloss   */ { 0.85f, 0.30f, 0.25f, 0.95f, 32, false, false },
	/* pearl   */ { 0.45f, 0.22f, 0.45f, 1.00f, 16, false, true },
	/* metal   */ { 0.95f, 0.50f, 0.15f, 0.55f, 16, true, false },
	/* glitter */ { 0.35f, 0.15f, 0.25f, 1.00f, 16, false, false },
};

void r3_begin(Frame3D* f, const Camera* cam)
{
	f->ntri = 0;
	f->nmat = 0;
	f->nbatch = 0;
	f->nlevel = 0;
	f->farZ = 60.0f;
	f->cam = *cam;
	f->cam.fwd = v3norm(v3sub(cam->target, cam->eye));
	f->cam.right = v3norm(v3cross(f->cam.fwd, v3(0, 1, 0)));
	f->cam.up = v3cross(f->cam.right, f->cam.fwd);
	// frustum planes, a little generous so nothing pops at the screen edges
	const Camera* c = &f->cam;
	float ty = tanf(c->fovy * 0.5f) * 1.08f, tx = ty * (400.0f / 240.0f);
	V3 n[5] = { c->fwd,
	            v3norm(v3add(c->fwd, v3mul(c->right, 1.0f / tx))), v3norm(v3sub(c->fwd, v3mul(c->right, 1.0f / tx))),
	            v3norm(v3add(c->fwd, v3mul(c->up, 1.0f / ty))), v3norm(v3sub(c->fwd, v3mul(c->up, 1.0f / ty))) };
	for (int i = 0; i < 5; i++) { f->plN[i] = n[i]; f->plD[i] = -v3dot(n[i], c->eye); }
	f->plD[0] -= 0.04f;
	f->culled = 0;
}

bool r3_visible(const Frame3D* f, V3 c, float r)
{
	for (int i = 0; i < 5; i++)
		if (v3dot(f->plN[i], c) + f->plD[i] < -r) return false;
	return v3dist(c, f->cam.eye) < f->farZ + r;
}

void r3_level(Frame3D* f, const Level* L, float r, float g, float b)
{
	if (!L || !L->ok || f->nlevel >= R3_MAX_LEVELS) return;
	LevelDraw* d = &f->levels[f->nlevel++];
	d->L = L;
	d->tint[0] = r; d->tint[1] = g; d->tint[2] = b;
}

static int find_mat(Frame3D* f, int tex, int mode, int pass, Col base, int mask)
{
	for (int i = 0; i < f->nmat; i++) {
		Material* m = &f->mats[i];
		if (m->tex == tex && m->mode == mode && m->pass == pass && m->base == base && m->specMask == mask) return i;
	}
	if (f->nmat >= R3_MAX_MATS) return 0;
	Material* m = &f->mats[f->nmat];
	m->tex = (uint8_t)tex; m->mode = (uint8_t)mode; m->pass = (uint8_t)pass; m->base = base; m->specMask = (uint8_t)mask;
	return f->nmat++;
}

int r3_mat(Frame3D* f, int tex, int mode, int pass, Col base) { return find_mat(f, tex, mode, pass, base, 0); }
int r3_mat_masked(Frame3D* f, int tex, int mode, int pass, Col base) { return find_mat(f, tex, mode, pass, base, 1); }

void r3_tri(Frame3D* f, int mat, Vtx a, Vtx b, Vtx c)
{
	if (f->ntri >= R3_MAX_TRIS) return;
	// drop triangles wholly behind the camera or off the left or right edge:
	// the GPU would transform all their vertices only to clip them away
	for (int i = 0; i < 3; i++) {
		V3 n = f->plN[i];
		float d = f->plD[i];
		if (n.x * a.x + n.y * a.y + n.z * a.z + d < 0 && n.x * b.x + n.y * b.y + n.z * b.z + d < 0 &&
		    n.x * c.x + n.y * c.y + n.z * c.z + d < 0) { f->culled++; return; }
	}
	Tri3* t = &f->tris[f->ntri++];
	t->v[0] = a; t->v[1] = b; t->v[2] = c;
	t->mat = (uint8_t)mat;
}

void r3_quad(Frame3D* f, int mat, Vtx a, Vtx b, Vtx c, Vtx d)
{
	r3_tri(f, mat, a, b, c);
	r3_tri(f, mat, a, c, d);
}

void r3_billboard(Frame3D* f, int mat, V3 p, float s, Col c)
{
	V3 r = v3mul(f->cam.right, s), u = v3mul(f->cam.up, s);
	V3 p0 = v3sub(v3sub(p, r), u), p1 = v3sub(v3add(p, r), u);
	V3 p2 = v3add(v3add(p, r), u), p3 = v3add(v3sub(p, r), u);
	r3_quad(f, mat, vtx(p0, 0, 1, c), vtx(p1, 1, 1, c), vtx(p2, 1, 0, c), vtx(p3, 0, 0, c));
}

static Frame3D* sortFrame;
static int cmp_depth(const void* a, const void* b)
{
	float ka = sortFrame->tris[*(const uint16_t*)a].key, kb = sortFrame->tris[*(const uint16_t*)b].key;
	return ka > kb ? -1 : (ka < kb ? 1 : 0); // far first
}

void r3_finish(Frame3D* f)
{
	// Opaque / cut-out triangles: bucket by (pass, material) so state changes are rare.
	// Translucent triangles: drawn last, sorted far to near.
	enum { NB = 3 * R3_MAX_MATS };
	static int count[NB + 1];
	memset(count, 0, sizeof(count));
	int nblend = 0;
	for (int i = 0; i < f->ntri; i++) {
		Tri3* t = &f->tris[i];
		const Material* m = &f->mats[t->mat];
		if (m->pass == PASS_BLEND) {
			V3 c = v3(t->v[0].x + t->v[1].x + t->v[2].x, t->v[0].y + t->v[1].y + t->v[2].y, t->v[0].z + t->v[1].z + t->v[2].z);
			t->key = v3dot(v3sub(v3mul(c, 1.0f / 3.0f), f->cam.eye), f->cam.fwd);
			nblend++;
		} else {
			count[m->pass * R3_MAX_MATS + t->mat]++;
		}
	}
	int pos = 0;
	for (int k = 0; k < NB; k++) { int c = count[k]; count[k] = pos; pos += c; }
	int blendStart = pos, bp = pos;
	for (int i = 0; i < f->ntri; i++) {
		const Material* m = &f->mats[f->tris[i].mat];
		if (m->pass == PASS_BLEND) f->order[bp++] = (uint16_t)i;
		else f->order[count[m->pass * R3_MAX_MATS + f->tris[i].mat]++] = (uint16_t)i;
	}
	sortFrame = f;
	qsort(f->order + blendStart, nblend, sizeof(uint16_t), cmp_depth);

	f->nbatch = 0;
	const int maxb = (int)(sizeof(f->batches) / sizeof(f->batches[0]));
	for (int i = 0; i < f->ntri; i++) {
		int mat = f->tris[f->order[i]].mat;
		if (f->nbatch > 0 && f->batches[f->nbatch - 1].mat == mat) {
			f->batches[f->nbatch - 1].count += 3;
		} else if (f->nbatch < maxb) {
			Batch* b = &f->batches[f->nbatch++];
			b->mat = mat; b->first = i * 3; b->count = 3;
		} else {
			f->batches[f->nbatch - 1].count += 3; // out of batches: degrade gracefully
		}
	}
}

float r3_caustic(float x, float z, float t)
{
	float a = fsin(x * 3.1f + t * 1.6f + fsin(z * 2.3f + t) * 1.5f);
	float b = fsin(z * 3.7f - t * 1.3f + fsin(x * 1.9f - t * 0.7f) * 1.8f);
	float c = (a + b) * 0.5f;
	c = c * c;
	return c * c;
}

// Geometry terms are shared by every finish evaluated at the same vertex.
typedef struct { float ndl, ndv, nh, ry, caus, up, fog, py; } LightGeo;

static LightGeo light_geo(const Frame3D* f, V3 p, V3 n, bool twoSided)
{
	const Lighting* L = &f->light;
	LightGeo g;
	V3 toEye = v3sub(f->cam.eye, p);
	float d = v3len(toEye);
	V3 V = d > 1e-6f ? v3mul(toEye, 1.0f / d) : v3(0, 0, 1);
	float ndv = v3dot(n, V);
	if (twoSided && ndv < 0) { n = v3mul(n, -1); ndv = -ndv; }
	g.ndv = ndv < 0 ? 0 : ndv;
	V3 Ld = v3mul(L->sunDir, -1);
	float ndl = v3dot(n, Ld);
	g.ndl = ndl < 0 ? 0 : ndl;
	g.up = n.y * 0.5f + 0.5f;
	g.caus = L->dry ? 0 : r3_caustic(p.x + p.y * 0.3f, p.z, L->time) * 0.55f * g.up;
	V3 H = v3norm(v3add(Ld, V));
	float nh = v3dot(n, H);
	g.nh = nh < 0 ? 0 : nh;
	g.ry = 2.0f * g.ndv * n.y - V.y; // reflected view ray points at the bright surface
	g.fog = 1.0f - 1.0f / (1.0f + d * L->fogDensity + d * d * L->fogDensity * L->fogDensity * 0.5f);
	g.py = p.y;
	return g;
}

// Rolls bright light off gently instead of clipping, so sunlit skin keeps
// its colour and shape rather than burning out to flat white.
static inline float soft_light(float x, float knee)
{
	const float room = 0.3f;
	if (knee <= 0 || x < knee) return x;
	float t = (x - knee) / room;
	return knee + room * t / (1.0f + t); // same gentle shoulder as 1 - e^-t, without the exp
}

static Light light_eval(const Frame3D* f, const LightGeo* g, int finish)
{
	const Lighting* L = &f->light;
	const FinishDef* fd = &FINISH[finish < 0 || finish >= FINISHES ? 0 : finish];
	Light out;
	float rim = fd->rim * (1 - g->ndv) * (1 - g->ndv);
	float amb = 0.7f + 0.3f * g->up, sun = g->ndl + g->caus;
	out.r = soft_light((L->ambR * amb + L->sunR * sun) * fd->diffuse + rim * 0.75f, L->knee);
	out.g = soft_light((L->ambG * amb + L->sunG * sun) * fd->diffuse + rim * 0.95f, L->knee);
	out.b = soft_light((L->ambB * amb + L->sunB * sun) * fd->diffuse + rim * 1.0f, L->knee);
	out.spec = 0;
	if (fd->spec > 0) {
		float s = g->nh;
		s = s * s; s = s * s; s = s * s; // ^8
		if (fd->exp >= 16) s = s * s;
		if (fd->exp >= 32) s = s * s;
		out.spec = (fd->spec * s * (0.4f + 0.6f * (g->ndl > 0)) + fd->env * smoothstepf(0.05f, 0.9f, g->ry)) * (1 - g->fog);
	}
	out.hue = -1;
	if (fd->irid) {
		float h = 0.12f + (1 - g->ndv) * 0.9f + 0.08f * fsin(L->time * 0.5f + g->py * 3.0f);
		out.hue = h - floorf(h);
	}
	out.fog = g->fog;
	return out;
}

Light r3_light(const Frame3D* f, V3 p, V3 n, bool twoSided, int finish)
{
	LightGeo g = light_geo(f, p, n, twoSided);
	return light_eval(f, &g, finish);
}

static float hue_row(float h) { return h < 0 ? 0.06f : 0.16f + 0.82f * h; }

static Col fogged(const Frame3D* f, float r, float g, float b, float fog, float a)
{
	const Lighting* L = &f->light;
	r += (L->fogR - r) * fog; g += (L->fogG - g) * fog; b += (L->fogB - b) * fog;
	return RGBA((int)(clampf(r, 0, 1) * 255), (int)(clampf(g, 0, 1) * 255), (int)(clampf(b, 0, 1) * 255), (int)(clampf(a, 0, 1) * 255));
}

static Vtx lit_from(const Frame3D* f, const Light* lp, V3 p, float u, float v, Col albedo, float alpha, int finish)
{
	Light l = *lp;
	float ar = (albedo & 255) / 255.0f, ag = ((albedo >> 8) & 255) / 255.0f, ab = ((albedo >> 16) & 255) / 255.0f;
	float r = ar * l.r, g = ag * l.g, b = ab * l.b, white = l.spec;
	if (finish == FINISH_METAL) { // tinted highlights belong in the colour
		r += ar * l.spec; g += ag * l.spec; b += ab * l.spec;
		white = l.spec * 0.2f;
	}
	Vtx o = { p.x, p.y, p.z, u, v, clampf(white, 0, 1), hue_row(l.hue), fogged(f, r, g, b, l.fog, alpha) };
	return o;
}

Vtx r3_lit(const Frame3D* f, V3 p, V3 n, float u, float v, Col albedo, float alpha, bool twoSided, int finish)
{
	Light l = r3_light(f, p, n, twoSided, finish);
	return lit_from(f, &l, p, u, v, albedo, alpha, finish);
}

void r3_lit_both(const Frame3D* f, V3 p, V3 n, float u, float v, Col albedo, int finish, Vtx* overlay, Vtx* plain)
{
	LightGeo g = light_geo(f, p, n, false);
	Light l = light_eval(f, &g, finish);
	*plain = lit_from(f, &l, p, u, v, albedo, 1, finish);
	float sheen = finish == FINISH_METAL ? l.spec : l.spec * 0.35f;
	Vtx o = { p.x, p.y, p.z, u, v, clampf(l.spec, 0, 1), hue_row(l.hue), fogged(f, l.r + sheen, l.g + sheen, l.b + sheen, l.fog, 1) };
	*overlay = o;
}

Vtx r3_lit_overlay(const Frame3D* f, V3 p, V3 n, float u, float v, float alpha, int diffuseFinish, int shineFinish)
{
	LightGeo g = light_geo(f, p, n, false);
	Light l = light_eval(f, &g, diffuseFinish);
	float sheen = diffuseFinish == FINISH_METAL ? l.spec : l.spec * 0.35f; // skin sheen lives in the light colour
	Light s = shineFinish == diffuseFinish ? l : light_eval(f, &g, shineFinish);
	Vtx o = { p.x, p.y, p.z, u, v, clampf(s.spec, 0, 1), hue_row(s.hue),
	          fogged(f, l.r + sheen, l.g + sheen, l.b + sheen, l.fog, alpha) };
	return o;
}

Col r3_shade(const Frame3D* f, V3 p, V3 n, Col albedo, float alpha, bool twoSided)
{
	return r3_lit(f, p, n, 0, 0, albedo, alpha, twoSided, FINISH_MATTE).c;
}

void r3_tube(Frame3D* f, int mat, const V3* pts, const float* r, int n, V3 ref, int sides, Col albedo, int finish)
{
	static Vtx P[24 * 13];
	if (n > 24) n = 24;
	if (sides > 12) sides = 12;
	for (int i = 0; i < n; i++) {
		V3 T = v3norm(v3sub(pts[i < n - 1 ? i + 1 : i], pts[i > 0 ? i - 1 : i]));
		V3 X = v3norm(v3madd(ref, T, -v3dot(ref, T)));
		V3 Z = v3cross(T, X);
		for (int s = 0; s <= sides; s++) {
			float a = TAU_F * s / sides;
			V3 d = v3add(v3mul(X, cosf(a)), v3mul(Z, sinf(a)));
			P[i * (sides + 1) + s] = r3_lit(f, v3madd(pts[i], d, r[i]), d, (float)s / sides, (float)i / (n - 1), albedo, 1, false, finish);
		}
	}
	for (int i = 0; i + 1 < n; i++)
		for (int s = 0; s < sides; s++) {
			int a = i * (sides + 1) + s, b = a + 1, c = a + sides + 1, d = c + 1;
			r3_quad(f, mat, P[a], P[b], P[d], P[c]);
		}
}
