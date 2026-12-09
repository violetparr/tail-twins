// custom.c - see custom.h. File layout is written by tools/import_model.py.
#include "custom.h"
#include "tex.h"
#include <stdlib.h>
#include <string.h>

#define MAX_INF 4
#define MAX_CHAINS 8
#define MAX_CHAIN_NODES 8
#define MAX_SPHERES 12
#define MAX_BONES 80

enum { B_BODY, B_HEAD, B_UP_R, B_UP_L, B_FO_R, B_FO_L, B_TAIL };

typedef struct { V3 o, a, b, c; } Frame;

static const uint8_t* blob;
static size_t blobSize;
static bool ok;

static int nv, ntri, nchains, cnodes, nspheres, tailSegs;
static float prm[16];
static float* uv;          // nv * 2
static uint8_t* bone;      // nv * 4
static float* wt;          // nv * 4
static V3* lp;             // nv * 4
static V3* ln;             // nv * 4
static uint16_t* idx;      // ntri * 3
static V3 chainRest[MAX_CHAINS][MAX_CHAIN_NODES]; // head-local
static V3 chainRef[MAX_CHAINS];
static Sphere sphLocal[MAX_SPHERES];

static Frame F[MAX_BONES];
static Vtx* CV;

void custom_set_blob(const void* data, size_t size)
{
	blob = data;
	blobSize = size;
}

static size_t rd;
static bool take(void* dst, size_t n)
{
	if (rd + n > blobSize) return false;
	memcpy(dst, blob + rd, n);
	rd += n;
	return true;
}

static void parse(void)
{
	static bool tried;
	if (tried) return;
	tried = true;
	if (!blob || blobSize < 100 || memcmp(blob, "TTM1", 4) != 0) return;
	rd = 4;
	uint32_t h[8];
	if (!take(h, sizeof h) || !take(prm, sizeof prm)) return;
	nv = (int)h[0]; ntri = (int)h[1];
	int tw = (int)h[2], th = (int)h[3];
	nchains = (int)h[4]; cnodes = (int)h[5]; nspheres = (int)h[6]; tailSegs = (int)h[7];
	if (nv <= 0 || nv > 8000 || ntri <= 0 || nchains > MAX_CHAINS || cnodes > MAX_CHAIN_NODES || cnodes < 2 ||
	    nspheres > MAX_SPHERES || tailSegs != TAIL_NODES - 1 || tw > 1024 || th > 1024)
		return;
	if (B_TAIL + tailSegs + nchains * (cnodes - 1) > MAX_BONES) return;
	uv = malloc(sizeof(float) * 2 * nv);
	bone = malloc(4 * (size_t)nv);
	wt = malloc(sizeof(float) * 4 * nv);
	lp = malloc(sizeof(V3) * 4 * nv);
	ln = malloc(sizeof(V3) * 4 * nv);
	idx = malloc(sizeof(uint16_t) * 3 * ntri);
	CV = malloc(sizeof(Vtx) * nv);
	if (!uv || !bone || !wt || !lp || !ln || !idx || !CV) return;
	for (int v = 0; v < nv; v++) {
		float f3[3];
		if (!take(&uv[v * 2], 8) || !take(&bone[v * 4], 4) || !take(&wt[v * 4], 16)) return;
		for (int k = 0; k < 4; k++) { if (!take(f3, 12)) return; lp[v * 4 + k] = v3(f3[0], f3[1], f3[2]); }
		for (int k = 0; k < 4; k++) { if (!take(f3, 12)) return; ln[v * 4 + k] = v3(f3[0], f3[1], f3[2]); }
		for (int k = 0; k < 4; k++)
			if (bone[v * 4 + k] >= MAX_BONES) return;
	}
	if (!take(idx, sizeof(uint16_t) * 3 * ntri)) return;
	if (ntri % 2) rd += 2;
	for (int i = 0; i < ntri * 3; i++)
		if (idx[i] >= nv) return;
	for (int k = 0; k < nchains; k++) {
		float f3[3];
		for (int j = 0; j < cnodes; j++) { if (!take(f3, 12)) return; chainRest[k][j] = v3(f3[0], f3[1], f3[2]); }
		if (!take(f3, 12)) return;
		chainRef[k] = v3(f3[0], f3[1], f3[2]);
	}
	for (int s = 0; s < nspheres; s++) {
		float f4[4];
		if (!take(f4, 16)) return;
		sphLocal[s].c = v3(f4[0], f4[1], f4[2]);
		sphLocal[s].r = f4[3];
	}
	if (rd + (size_t)tw * th * 3 > blobSize) return;
	Texture* t = &g_tex[TEX_MODEL];
	Col* px = malloc(sizeof(Col) * tw * th);
	if (!px) return;
	for (int i = 0; i < tw * th; i++) {
		const uint8_t* p = blob + rd + i * 3;
		px[i] = RGBA(p[0], p[1], p[2], 255);
	}
	free(t->px);
	t->px = px;
	t->w = tw;
	t->h = th;
	t->clamp = false;
	tex_touch(TEX_MODEL);
	ok = true;
}

bool custom_available(void)
{
	parse();
	return ok;
}

float custom_tail_len(void) { return custom_available() ? prm[0] : 1.0f; }

static V3 pivot_world(const Mermaid* m) { return mermaid_local(m, v3(0, prm[1], prm[2])); }

static V3 head_point(const Mermaid* m, V3 pivotW, V3 l) { return v3add(pivotW, bdir(&m->head, l)); }

// Arms hang relaxed and drift, and sweep back along the body while swimming
// (the same pose the built-in body uses).
static void arm_dirs(const Mermaid* m, float s, V3* d1, V3* d2)
{
	float t = m->t, k = m->tilt;
	float a1 = (0.32f + 0.06f * fsin(t * 1.1f + s)) * (1 - k) + 0.12f * k;
	float f1 = (0.16f + 0.08f * fsin(t * 0.9f + s * 0.5f)) * (1 - k) - 0.12f * k;
	float e = (0.6f + 0.18f * fsin(t * 1.3f + s)) * (1 - k) + 0.12f * k;
	*d1 = v3norm(v3(s * sinf(a1), -cosf(a1) * cosf(f1), sinf(f1)));
	*d2 = v3norm(v3add(v3mul(*d1, cosf(e)), v3mul(v3(0, 0, 1), sinf(e))));
}

static Frame seg_frame(V3 a, V3 b, V3 ref)
{
	Frame fr;
	V3 t = v3norm(v3sub(b, a));
	V3 x = v3madd(ref, t, -v3dot(ref, t));
	x = v3len(x) > 1e-5f ? v3norm(x) : v3norm(v3cross(t, v3(0, 0, 1)));
	fr.o = a; fr.a = x; fr.b = t; fr.c = v3cross(t, x);
	return fr;
}

static Ellipsoid head_ellipsoid(const Mermaid* m, V3 pivotW)
{
	Ellipsoid e;
	e.c = head_point(m, pivotW, v3(0, prm[7], prm[8]));
	e.b = m->head;
	e.r = v3(prm[9], prm[10], prm[11]);
	return e;
}

void custom_update(Mermaid* m, float dt, float time, float ripple, float flutter)
{
	if (!custom_available()) return;
	const Look* l = m->look;
	V3 pivotW = pivot_world(m);
	if (!m->chairInit) {
		for (int k = 0; k < nchains; k++) {
			Chain* c = &m->chair[k];
			c->n = cnodes;
			for (int j = 0; j < cnodes; j++) {
				c->p[j] = c->o[j] = head_point(m, pivotW, chainRest[k][j]);
				c->len[j] = j ? v3dist(chainRest[k][j], chainRest[k][j - 1]) : 0;
			}
		}
		m->chairInit = true;
	}
	Sphere sph[MAX_SPHERES];
	for (int s = 0; s < nspheres; s++) { sph[s].c = mermaid_local(m, sphLocal[s].c); sph[s].r = sphLocal[s].r; }
	Ellipsoid he = head_ellipsoid(m, pivotW);
	float fl = l->hairFloat / 100.0f, soft = l->hairSoft / 100.0f;
	float stiffBase = (0.06f + (0.006f - 0.06f) * soft) * (1.0f - 0.5f * m->tilt);
	for (int k = 0; k < nchains; k++) {
		Chain* c = &m->chair[k];
		V3 rest[CHAIN_MAX];
		float stiff[CHAIN_MAX];
		for (int j = 0; j < cnodes; j++) rest[j] = head_point(m, pivotW, chainRest[k][j]);
		for (int j = 1; j < cnodes; j++) {
			float u = (float)j / (cnodes - 1);
			stiff[j] = stiffBase * (1 - u) * (1 - u) + (j == 1 ? 0.45f : 0);
		}
		ChainParams p = { rest, stiff, v3(0, -1.2f + 1.5f * fl, 0), water_current, 0.35f + 2.2f * ripple,
		                  time + k * 0.9f, 0.035f, sph, nspheres, &he, 2,
		                  bdir(&m->head, chainRef[k]), flutter * 0.6f, 3.0f + 2.5f * flutter, k * 1.3f };
		chain_step(c, rest[0], &p, dt);
	}
}

static void build_frames(const Mermaid* m)
{
	F[B_BODY].o = m->pos; F[B_BODY].a = m->body.x; F[B_BODY].b = m->body.y; F[B_BODY].c = m->body.z;
	V3 pivotW = pivot_world(m);
	F[B_HEAD].o = pivotW; F[B_HEAD].a = m->head.x; F[B_HEAD].b = m->head.y; F[B_HEAD].c = m->head.z;
	for (int side = 0; side < 2; side++) {
		float s = side ? -1.0f : 1.0f;
		V3 d1, d2;
		arm_dirs(m, s, &d1, &d2);
		V3 sh = mermaid_local(m, v3(s * prm[3], prm[4], prm[5]));
		for (int seg = 0; seg < 2; seg++) {
			V3 A = bdir(&m->body, seg ? d2 : d1);
			V3 Fw = v3norm(v3madd(m->body.z, A, -v3dot(m->body.z, A)));
			V3 U = v3mul(v3cross(Fw, A), s);
			Frame* fr = &F[(seg ? B_FO_R : B_UP_R) + side];
			fr->o = seg ? v3madd(sh, bdir(&m->body, d1), prm[6]) : sh;
			fr->a = A; fr->b = U; fr->c = Fw;
		}
	}
	for (int i = 0; i < tailSegs; i++) F[B_TAIL + i] = seg_frame(m->tail.p[i], m->tail.p[i + 1], m->body.x);
	int base = B_TAIL + tailSegs;
	for (int k = 0; k < nchains; k++) {
		V3 ref = bdir(&m->head, chainRef[k]);
		for (int j = 0; j + 1 < cnodes; j++)
			F[base + k * (cnodes - 1) + j] = seg_frame(m->chair[k].p[j], m->chair[k].p[j + 1], ref);
	}
}

void custom_draw(const Mermaid* m, Frame3D* f)
{
	if (!custom_available() || !m->chairInit) return;
	build_frames(m);
	int mat = r3_mat(f, TEX_MODEL, MODE_MODULATE, PASS_OPAQUE, 0);
	int fin = m->look->finish[FT_SKIN];
	for (int v = 0; v < nv; v++) {
		V3 p = v3(0, 0, 0), n = v3(0, 0, 0);
		for (int k = 0; k < MAX_INF; k++) {
			float w = wt[v * 4 + k];
			if (w <= 0) continue;
			const Frame* fr = &F[bone[v * 4 + k]];
			V3 a = lp[v * 4 + k], b = ln[v * 4 + k];
			V3 q = v3add(fr->o, v3add(v3add(v3mul(fr->a, a.x), v3mul(fr->b, a.y)), v3mul(fr->c, a.z)));
			V3 r = v3add(v3add(v3mul(fr->a, b.x), v3mul(fr->b, b.y)), v3mul(fr->c, b.z));
			p = v3madd(p, q, w);
			n = v3madd(n, r, w);
		}
		CV[v] = r3_lit(f, p, v3norm(n), uv[v * 2], uv[v * 2 + 1], HEXC(0xFFFFFF), 1, true, fin);
	}
	for (int i = 0; i < ntri; i++)
		r3_tri(f, mat, CV[idx[i * 3]], CV[idx[i * 3 + 1]], CV[idx[i * 3 + 2]]);
}
