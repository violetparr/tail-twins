// custom.c - see custom.h. File layout is written by tools/import_model.py.
#include "custom.h"
#include "tex.h"
#include <stdlib.h>
#include <string.h>

#define MAX_INF 4
#define MAX_CHAINS 8
#define MAX_CHAIN_NODES 12
#define MAX_SPHERES 16
#define MAX_BONES 112

enum { B_BODY, B_HEAD, B_UP_R, B_UP_L, B_FO_R, B_FO_L, B_SH_R, B_SH_L, B_TAIL };

typedef struct { V3 o, a, b, c; } Frame;

// One imported model: the mermaid (kind 0) or the princess on land (kind 1).
typedef struct {
	const uint8_t* blob;
	size_t blobSize;
	bool ok, tried;
	int nv, ntri, nchains, cnodes, nspheres, tailSegs;
	float prm[16];
	float* uv;          // nv * 2
	uint8_t* bone;      // nv * 4
	float* wt;          // nv * 4
	V3* lp;             // nv * 4
	V3* ln;             // nv * 4
	uint16_t* idx;      // ntri * 3
	V3 chainRest[MAX_CHAINS][MAX_CHAIN_NODES]; // head-local
	V3 chainRef[MAX_CHAINS];
	Sphere sphLocal[MAX_SPHERES];
	Vtx* CV;
} Model;

static Model models[MODEL_COUNT];
static Model* M = &models[0]; // the model being worked on
#define blob (M->blob)
#define blobSize (M->blobSize)
#define ok (M->ok)
#define nv (M->nv)
#define ntri (M->ntri)
#define nchains (M->nchains)
#define cnodes (M->cnodes)
#define nspheres (M->nspheres)
#define tailSegs (M->tailSegs)
#define prm (M->prm)
#define uv (M->uv)
#define bone (M->bone)
#define wt (M->wt)
#define lp (M->lp)
#define ln (M->ln)
#define idx (M->idx)
#define chainRest (M->chainRest)
#define chainRef (M->chainRef)
#define sphLocal (M->sphLocal)
#define CV (M->CV)

static Frame F[MAX_BONES];

void custom_set_blob(const void* data, size_t size)
{
	// the model's slot is stored in its header (params[12])
	const size_t kindAt = 4 + 8 * 4 + 12 * 4;
	float kind = 0;
	if (data && size > kindAt + 4) memcpy(&kind, (const uint8_t*)data + kindAt, 4);
	int k = (int)(kind + 0.5f);
	if (k < 0 || k >= MODEL_COUNT) return;
	Model* keep = M;
	M = &models[k];
	blob = data;
	blobSize = size;
	M = keep;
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
	if (M->tried) return;
	M->tried = true;
	if (!blob || blobSize < 100 || memcmp(blob, "TTM3", 4) != 0) return;
	rd = 4;
	uint32_t h[8];
	if (!take(h, sizeof h) || !take(prm, sizeof prm)) return;
	nv = (int)h[0]; ntri = (int)h[1];
	int tw = (int)h[2], th = (int)h[3];
	nchains = (int)h[4]; cnodes = (int)h[5]; nspheres = (int)h[6]; tailSegs = (int)h[7];
	if (nv <= 0 || nv > 8000 || ntri <= 0 || nchains > MAX_CHAINS || cnodes > MAX_CHAIN_NODES || cnodes < 2 || tw < 8 || th < 8 ||
	    nspheres > MAX_SPHERES || (tailSegs != TAIL_NODES - 1 && tailSegs != 0) || tw > 1024 || th > 1024)
		return;
	if (B_TAIL + (tailSegs ? tailSegs : 1) + nchains * (cnodes - 1) > MAX_BONES) return;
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
	int texId = TEX_MODEL + (int)(M - models);
	Texture* t = &g_tex[texId];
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
	tex_touch(texId);
	ok = true;
}

bool custom_model_ok(int k)
{
	if (k < 0 || k >= MODEL_COUNT) return false;
	Model* keep = M;
	M = &models[k];
	parse();
	bool r = ok;
	M = keep;
	return r;
}

bool custom_available(void)
{
	for (int k = 0; k < MODEL_COUNT; k++) custom_model_ok(k);
	return custom_model_ok(MODEL_HERO_SEA);
}

// read a field of model k without disturbing the model being worked on
#define MODEL_FIELD(k, expr) ({ Model* keep_ = M; M = &models[k]; __typeof__(expr) v_ = (expr); M = keep_; v_; })

bool custom_land_available(void) { return custom_available() && custom_model_ok(MODEL_HERO_LAND); }
float custom_land_height(void) { return custom_model_height(MODEL_HERO_LAND); }
float custom_model_height(int k) { return custom_model_ok(k) ? MODEL_FIELD(k, prm[13]) : 1.0f; }
float custom_tail_len(void) { return custom_available() ? MODEL_FIELD(0, prm[0]) : 1.0f; }

// The princess walks on land; the mermaid swims.
static int pick(const Mermaid* m)
{
	if (m->legT > 0.5f && m->modelLand >= 0 && custom_model_ok(m->modelLand)) return m->modelLand;
	if (m->modelSea >= 0 && custom_model_ok(m->modelSea)) return m->modelSea;
	return m->modelLand >= 0 && custom_model_ok(m->modelLand) ? m->modelLand : -1;
}

bool custom_uses(const Mermaid* m) { return !m->procedural && m->look->model && pick(m) >= 0; }

float custom_tail_len_of(const Mermaid* m)
{
	int k = m->modelSea >= 0 && custom_model_ok(m->modelSea) ? m->modelSea : MODEL_HERO_SEA;
	return custom_model_ok(k) ? MODEL_FIELD(k, prm[0]) : 1.0f;
}

int custom_make_variant(int k, int slot, float hue, float sat)
{
	int id = TEX_VARIANT0 + slot;
	if (!custom_model_ok(k) || id > TEX_VARIANT_LAST) return -1;
	const Texture* src = &g_tex[TEX_MODEL + k];
	Texture* t = &g_tex[id];
	Col* px = malloc(sizeof(Col) * src->w * src->h);
	if (!px) return -1;
	for (int i = 0; i < src->w * src->h; i++) {
		Col c = src->px[i];
		float r = (c & 255) / 255.0f, g = ((c >> 8) & 255) / 255.0f, b = ((c >> 16) & 255) / 255.0f;
		float mx = fmaxf(r, fmaxf(g, b)), mn = fminf(r, fminf(g, b)), d = mx - mn;
		float h = 0, s = mx > 0 ? d / mx : 0, v = mx;
		if (d > 1e-5f) {
			if (mx == r) h = (g - b) / d / 6.0f;
			else if (mx == g) h = ((b - r) / d + 2) / 6.0f;
			else h = ((r - g) / d + 4) / 6.0f;
			if (h < 0) h += 1;
		}
		// greys, whites and black (eyes, metal) keep their colour
		if (s > 0.18f) { h += hue; h -= floorf(h); s = clampf(s * sat, 0, 1); }
		float hh = h * 6, f = hh - floorf(hh);
		float p = v * (1 - s), q = v * (1 - s * f), u = v * (1 - s * (1 - f));
		switch ((int)hh % 6) {
		case 0: r = v; g = u; b = p; break;
		case 1: r = q; g = v; b = p; break;
		case 2: r = p; g = v; b = u; break;
		case 3: r = p; g = q; b = v; break;
		case 4: r = u; g = p; b = v; break;
		default: r = v; g = p; b = q; break;
		}
		px[i] = RGBA((int)(r * 255), (int)(g * 255), (int)(b * 255), 255);
	}
	free(t->px);
	t->px = px;
	t->w = src->w;
	t->h = src->h;
	t->clamp = false;
	tex_touch(id);
	return id;
}

static V3 pivot_world(const Mermaid* m) { return mermaid_local(m, v3(0, prm[1], prm[2])); }

static V3 head_point(const Mermaid* m, V3 pivotW, V3 l) { return v3add(pivotW, bdir(&m->head, l)); }

// Arms hang relaxed and drift, and sweep back along the body while swimming
// (the same pose the built-in body uses).
static void arm_dirs(const Mermaid* m, float s, V3* d1, V3* d2)
{
	float t = m->t, k = m->tilt;
	float a1 = (0.13f + 0.04f * fsin(t * 1.1f + s)) * (1 - k) + 0.1f * k;
	float f1 = (0.1f + 0.06f * fsin(t * 0.9f + s * 0.5f)) * (1 - k) - 0.12f * k;
	float e = (0.35f + 0.12f * fsin(t * 1.3f + s)) * (1 - k) + 0.1f * k;
	if (!m->onLand) {
		// swimming strokes: the arms sweep out and back in time with her kicks,
		// and float more freely when she drifts
		float sw = m->swim, ph = m->kickPhase * 0.5f;
		a1 += sw * (0.25f + 0.25f * fsin(ph + s * 0.3f)) + (1 - sw) * 0.05f * fsin(t * 0.8f + s * 2);
		f1 += sw * 0.45f * fsin(ph + 1.2f) + (1 - sw) * 0.08f * fsin(t * 0.6f + s);
		e += sw * 0.35f * (0.5f + 0.5f * fsin(ph + 2.4f));
	}
	if (m->onLand) { // arms swing opposite her steps
		float w = clampf(m->walkSpeed / 2.0f, 0, 1);
		f1 += fsin(m->walkPhase) * s * 0.35f * w;
		e += 0.15f * w;
	}
	*d1 = v3norm(v3(s * sinf(a1), -cosf(a1) * cosf(f1), sinf(f1)));
	*d2 = v3norm(v3add(v3mul(*d1, cosf(e)), v3mul(v3(0, 0, 1), sinf(e))));
	if (m->pose && m->poseW > 0) {
		// acting: upper arm and forearm directions, body-local, for each pose
		float w = clampf(m->poseW, 0, 1), t2 = m->t;
		V3 p1 = *d1, p2 = *d2;
		switch (m->pose) {
		case POSE_TALK: { // arms open, palms up, gesturing as she speaks
			float g = 0.12f * fsin(t2 * 3.1f + s * 1.3f) + 0.08f * fsin(t2 * 1.7f);
			p1 = v3(s * (0.75f + g), -0.45f, 0.45f);
			p2 = v3(s * (0.55f + g), -0.05f + g, 0.85f);
		} break;
		case POSE_FLEX: // double biceps
			p1 = v3(s, 0.12f + 0.04f * fsin(t2 * 6), -0.05f);
			p2 = v3(s * 0.12f, 1, 0.1f);
			break;
		case POSE_VICTORY: // arms up in a V
			p1 = v3(s * 0.55f, 0.84f, 0.05f);
			p2 = v3(s * 0.45f, 0.9f, 0.05f);
			break;
		case POSE_HIPS: // hands on hips
			p1 = v3(s * 0.75f, -0.62f, -0.12f);
			p2 = v3(-s * 0.7f, -0.35f, 0.35f);
			break;
		case POSE_ONEFLEX: // right arm flexed, left hand on hip
			if (s > 0) { p1 = v3(1, 0.1f, 0.1f); p2 = v3(0.1f, 1, 0.15f); }
			else { p1 = v3(-0.75f, -0.62f, -0.12f); p2 = v3(0.7f, -0.35f, 0.35f); }
			break;
		case POSE_CAST: // both hands thrust forward, casting
			p1 = v3(s * 0.25f, 0.05f, 1);
			p2 = v3(s * 0.05f, 0.1f, 1);
			break;
		case POSE_RAISE: // arms raised to the sky, summoning
			p1 = v3(s * 0.4f, 0.9f, 0.2f + 0.1f * fsin(t2 * 2 + s));
			p2 = v3(s * 0.2f, 1, 0.25f);
			break;
		case POSE_BARS: { // gripping the bars of a cage, shaking them
			float sh = 0.15f * fsin(t2 * 9 + s);
			p1 = v3(s * 0.35f, -0.1f + sh, 1);
			p2 = v3(s * 0.15f, 0.35f + sh, 1);
		} break;
		case POSE_SHIELD: // arms up in front of the face
			p1 = v3(s * 0.45f, -0.2f, 0.85f);
			p2 = v3(-s * 0.55f, 0.8f, 0.3f);
			break;
		case POSE_HUG: // hands clasped at the chest
			p1 = v3(s * 0.35f, -0.85f, 0.35f);
			p2 = v3(-s * 0.6f, 0.45f, 0.65f);
			break;
		}
		*d1 = v3norm(v3lerp(*d1, v3norm(p1), w));
		*d2 = v3norm(v3lerp(*d2, v3norm(p2), w));
	}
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

// Slow, wide eddies that turn over time: the whole mane sweeps one way, then
// curls back the other, like hair in a gentle ocean current.
static V3 hair_current(V3 p, float t)
{
	float a = 0.4f * t + 0.9f * p.x - 0.5f * p.z;
	float b = 0.3f * t + 0.8f * p.z + 0.6f * p.y;
	return v3(fsin(a) + 0.5f * fsin(0.61f * t + 2.1f * p.y),
	          0.6f * fsin(b + 1.1f),
	          fcos(a * 0.8f + 0.7f) + 0.5f * fcos(0.53f * t + 1.7f * p.x));
}

void custom_update(Mermaid* m, float dt, float time, float ripple, float flutter)
{
	int pk = pick(m);
	if (pk < 0) return;
	M = &models[pk];
	if (m->chairModel != pk) { m->chairModel = (uint8_t)pk; m->chairInit = false; }
	bool land = tailSegs == 0;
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
	// Everything the hair can touch: her torso, the head and her tail. (The side
	// locks already hang in front of her shoulders, so the arms aren't colliders.)
	Sphere sph[MAX_SPHERES + 12];
	int ns = 0;
	for (int s = 0; s < nspheres; s++) { sph[ns].c = mermaid_local(m, sphLocal[s].c); sph[ns++].r = sphLocal[s].r; }
	for (int i = 1; i <= 6 && tailSegs; i++) { sph[ns].c = m->tail.p[i]; sph[ns++].r = 0.12f - 0.009f * i; }
	Ellipsoid he = head_ellipsoid(m, pivotW);

	// Weightless hair: no shape to spring back to past the roots, almost no
	// gravity, and a slow sweeping current that turns over time, so it drifts
	// and curls freely while the collisions keep it out of her body.
	float fl = l->hairFloat / 100.0f, soft = l->hairSoft / 100.0f, cur = l->finSoft / 100.0f;
	float stiffBase = 0.02f * (1 - soft) + 0.0015f;
	V3 drift = v3add(v3(0, (fl - 0.5f) * 1.2f, 0), v3mul(m->head.z, -0.08f)); // a little lift or sink, and away from her face
	float fieldK = (0.12f + 0.8f * cur) * (0.6f + 0.8f * ripple), drag = 0.018f;
	if (land) {
		// out of the water her hair has weight: it hangs and swings as she
		// walks, with only a light sea breeze through it
		drift = v3add(v3(0, -3.5f, 0), v3mul(m->head.z, -0.15f));
		fieldK = 0.2f + 0.3f * cur;
		drag = 0.035f;
		stiffBase = 0.03f * (1 - soft) + 0.004f;
	}
	for (int k = 0; k < nchains; k++) {
		Chain* c = &m->chair[k];
		V3 rest[CHAIN_MAX];
		float stiff[CHAIN_MAX];
		for (int j = 0; j < cnodes; j++) rest[j] = head_point(m, pivotW, chainRest[k][j]);
		for (int j = 1; j < cnodes; j++) {
			float u = (float)j / (cnodes - 1);
			stiff[j] = stiffBase * (1 - u) + (j == 1 ? 0.6f : j == 2 ? 0.1f : 0);
		}
		ChainParams p = { rest, stiff, drift, hair_current, fieldK,
		                  time + k * 0.7f, drag, sph, ns, &he, 3,
		                  bdir(&m->head, chainRef[k]), (land ? 0.3f : 1.0f) * (0.1f + flutter * 0.6f), 1.6f + 1.8f * flutter, k * 1.1f, 0.3f };
		chain_step(c, rest[0], &p, dt);
#ifdef CUSTOM_NOPHYS
		for (int j = 0; j < cnodes; j++) c->p[j] = c->o[j] = rest[j];
#endif
	}
#ifdef CUSTOM_NOPHYS
	return;
#endif
	// The mane moves as one piece of cloth: blend each section's sway with its
	// neighbours', so the sections ripple together instead of pulling apart
	// and folding the hair between them.
	{
		static V3 dsp[MAX_CHAINS][CHAIN_MAX], tmp[MAX_CHAINS][CHAIN_MAX];
		for (int k = 0; k < nchains; k++)
			for (int j = 0; j < cnodes; j++) dsp[k][j] = v3sub(m->chair[k].p[j], head_point(m, pivotW, chainRest[k][j]));
		for (int k = 0; k < nchains; k++)
			for (int j = 0; j < cnodes; j++) {
				// a gentle pull toward the neighbours each frame: enough to keep the
				// sheet together, light enough that the hair still sweeps freely
				V3 a0 = dsp[k > 0 ? k - 1 : k][j], a2 = dsp[k + 1 < nchains ? k + 1 : k][j];
				tmp[k][j] = v3add(v3mul(dsp[k][j], 0.84f), v3mul(v3add(a0, a2), 0.08f));
			}
		memcpy(dsp, tmp, sizeof dsp);
		for (int k = 0; k < nchains; k++)
			for (int j = 1; j < cnodes; j++) {
				V3 np = v3add(head_point(m, pivotW, chainRest[k][j]), dsp[k][j]);
				m->chair[k].o[j] = v3add(m->chair[k].o[j], v3sub(np, m->chair[k].p[j])); // keep velocity
				m->chair[k].p[j] = np;
			}
	}
	// Locks curve but never kink. Walk each lock from the root, keeping every
	// segment its own length, the first one within a cone around where it
	// leaves the head and every joint under ~18 degrees, so the thick hair
	// rolls in smooth waves instead of folding in on itself.
	const float cone = cosf(30.0f * PI_F / 180.0f), bend = cosf(18.0f * PI_F / 180.0f);
	for (int k = 0; k < nchains; k++) {
		Chain* c = &m->chair[k];
		V3 prev = v3norm(v3sub(head_point(m, pivotW, chainRest[k][1]), head_point(m, pivotW, chainRest[k][0])));
		for (int j = 1; j < cnodes; j++) {
			float lim = j == 1 ? cone : bend;
			V3 d = v3sub(c->p[j], c->p[j - 1]);
			float len = v3len(d);
			d = len > 1e-6f ? v3mul(d, 1 / len) : prev;
			float cd = v3dot(d, prev);
			if (cd < lim) {
				V3 perp = v3madd(d, prev, -cd);
				float pl = v3len(perp);
				perp = pl > 1e-5f ? v3mul(perp, 1 / pl) : bdir(&m->head, chainRef[k]);
				d = v3add(v3mul(prev, lim), v3mul(perp, sqrtf(1 - lim * lim)));
			}
			V3 np = v3madd(c->p[j - 1], d, c->len[j]);
			c->o[j] = v3madd(c->o[j], v3sub(np, c->p[j]), 0.3f); // soften what the corrections add to its speed
			c->p[j] = np;
			// and stay out of her body
			for (int s = 0; s < ns; s++) {
				V3 q = v3sub(c->p[j], sph[s].c);
				float ql = v3len(q);
				if (ql < sph[s].r && ql > 1e-5f) c->p[j] = v3madd(sph[s].c, q, sph[s].r / ql);
			}
			ellipsoid_push(&he, 1.0f, &c->p[j]);
			prev = v3norm(v3sub(c->p[j], c->p[j - 1]));
		}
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
		// the shoulder bone turns halfway, so the skin there bends instead of stretching
		V3 A = v3norm(v3add(v3mul(m->body.x, s), F[B_UP_R + side].a));
		V3 Fw = v3norm(v3madd(m->body.z, A, -v3dot(m->body.z, A)));
		Frame* fr = &F[B_SH_R + side];
		fr->o = sh;
		fr->a = A; fr->b = v3mul(v3cross(Fw, A), s); fr->c = Fw;
	}
	for (int i = 0; i < tailSegs; i++) F[B_TAIL + i] = seg_frame(m->tail.p[i], m->tail.p[i + 1], m->body.x);
	if (!tailSegs) {
		// the gown swings about her waist: it trails as she walks, rocks with
		// her steps and stirs in the breeze
		float w = clampf(m->walkSpeed / 2.0f, 0, 1);
		float back = -0.12f * w + 0.03f * fsin(m->t * 0.9f);
		float side = 0.07f * w * fsin(m->walkPhase) + 0.02f * fsin(m->t * 0.7f + 1.3f);
		Frame* fr = &F[B_TAIL];
		fr->o = m->pos;
		fr->a = v3rot(v3rot(m->body.x, m->body.z, side), m->body.x, back);
		fr->b = v3rot(v3rot(m->body.y, m->body.z, side), m->body.x, back);
		fr->c = v3rot(v3rot(m->body.z, m->body.z, side), m->body.x, back);
	}
	int base = B_TAIL + (tailSegs ? tailSegs : 1);
	for (int k = 0; k < nchains; k++) {
		// carry each segment's sideways axis on to the next (parallel transport),
		// so the hair never flips over when a lock floats out sideways
		V3 ref = bdir(&m->head, chainRef[k]);
		for (int j = 0; j + 1 < cnodes; j++) {
			Frame* fr = &F[base + k * (cnodes - 1) + j];
			*fr = seg_frame(m->chair[k].p[j], m->chair[k].p[j + 1], ref);
			ref = fr->a;
		}
	}
}

void custom_draw(const Mermaid* m, Frame3D* f)
{
	int pk = pick(m);
	if (pk < 0 || !m->chairInit || m->hidden) return;
	M = &models[pk];
	if (m->chairModel != pk) return; // her hair catches up next frame
	build_frames(m);
	int tex = m->texVariant >= TEX_VARIANT0 && m->texVariant <= TEX_VARIANT_LAST ? m->texVariant : TEX_MODEL + pk;
	int mat = r3_mat(f, tex, MODE_MODULATE, PASS_OPAQUE, 0);
	int fin = m->look->finish[FT_SKIN];
	float sc = m->scale > 0 ? m->scale : 1.0f;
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
		if (sc != 1.0f) p = v3madd(m->pos, v3sub(p, m->pos), sc);
		CV[v] = r3_lit(f, p, v3norm(n), uv[v * 2], uv[v * 2 + 1], HEXC(0xFFFFFF), 1, true, fin);
	}
	for (int i = 0; i < ntri; i++)
		r3_tri(f, mat, CV[idx[i * 3]], CV[idx[i * 3 + 1]], CV[idx[i * 3 + 2]]);
}

V3 custom_face(const Mermaid* m)
{
	int pk = pick(m);
	if (pk < 0 || m->procedural) return m->headC;
	Model* keep = M;
	M = &models[pk];
	V3 pw = pivot_world(m);
	V3 c = head_point(m, pw, v3(0, prm[7], prm[8] + 0.03f));
	M = keep;
	float sc = m->scale > 0 ? m->scale : 1.0f;
	return v3madd(m->pos, v3sub(c, m->pos), sc);
}
