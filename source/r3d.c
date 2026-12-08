#include "r3d.h"
#include <stdlib.h>

void r3_begin(Frame3D* f, const Camera* cam)
{
	f->ntri = 0;
	f->nmat = 0;
	f->nbatch = 0;
	f->cam = *cam;
	f->cam.fwd = v3norm(v3sub(cam->target, cam->eye));
	f->cam.right = v3norm(v3cross(f->cam.fwd, v3(0, 1, 0)));
	f->cam.up = v3cross(f->cam.right, f->cam.fwd);
}

int r3_mat(Frame3D* f, int tex, int mode, int pass, Col base)
{
	for (int i = 0; i < f->nmat; i++) {
		Material* m = &f->mats[i];
		if (m->tex == tex && m->mode == mode && m->pass == pass && m->base == base) return i;
	}
	if (f->nmat >= R3_MAX_MATS) return 0;
	Material* m = &f->mats[f->nmat];
	m->tex = (uint8_t)tex; m->mode = (uint8_t)mode; m->pass = (uint8_t)pass; m->base = base;
	return f->nmat++;
}

void r3_tri(Frame3D* f, int mat, Vtx a, Vtx b, Vtx c)
{
	if (f->ntri >= R3_MAX_TRIS) return;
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
static int cmp_tris(const void* a, const void* b)
{
	const Tri3* ta = &sortFrame->tris[*(const uint16_t*)a];
	const Tri3* tb = &sortFrame->tris[*(const uint16_t*)b];
	return ta->key < tb->key ? -1 : (ta->key > tb->key ? 1 : 0);
}

void r3_finish(Frame3D* f)
{
	// Opaque and cut-out triangles are grouped by material (few state changes);
	// translucent ones are drawn last, far to near.
	for (int i = 0; i < f->ntri; i++) {
		Tri3* t = &f->tris[i];
		const Material* m = &f->mats[t->mat];
		if (m->pass == PASS_BLEND) {
			V3 c = v3(t->v[0].x + t->v[1].x + t->v[2].x, t->v[0].y + t->v[1].y + t->v[2].y,
			          t->v[0].z + t->v[1].z + t->v[2].z);
			c = v3mul(c, 1.0f / 3.0f);
			float d = v3dot(v3sub(c, f->cam.eye), f->cam.fwd);
			t->key = 1000.0f - d + 2000.0f; // after all opaque keys, far first
		} else {
			t->key = (float)(m->pass * 100 + t->mat);
		}
		f->order[i] = (uint16_t)i;
	}
	sortFrame = f;
	qsort(f->order, f->ntri, sizeof(uint16_t), cmp_tris);
	f->nbatch = 0;
	for (int i = 0; i < f->ntri; i++) {
		int mat = f->tris[f->order[i]].mat;
		if (f->nbatch > 0 && f->batches[f->nbatch - 1].mat == mat) {
			f->batches[f->nbatch - 1].count += 3;
		} else if (f->nbatch < (int)(sizeof(f->batches) / sizeof(f->batches[0]))) {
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

Col r3_shade(const Frame3D* f, V3 p, V3 n, Col albedo, float alpha, bool twoSided)
{
	const Lighting* L = &f->light;
	float nd = -v3dot(n, L->sunDir);
	if (twoSided) nd = fabsf(nd) * 0.85f;
	if (nd < 0) nd = 0;
	float up = n.y * 0.5f + 0.5f;
	if (twoSided) up = 0.75f;
	float caus = r3_caustic(p.x + p.y * 0.3f, p.z, L->time) * 0.55f * up;
	float r = (albedo & 255) / 255.0f, g = ((albedo >> 8) & 255) / 255.0f, b = ((albedo >> 16) & 255) / 255.0f;
	float lr = L->ambR * (0.7f + 0.3f * up) + L->sunR * (nd + caus);
	float lg = L->ambG * (0.7f + 0.3f * up) + L->sunG * (nd + caus);
	float lb = L->ambB * (0.7f + 0.3f * up) + L->sunB * (nd + caus);
	r *= lr; g *= lg; b *= lb;
	float d = v3dist(p, f->cam.eye);
	float fog = 1.0f - 1.0f / (1.0f + d * L->fogDensity + d * d * L->fogDensity * L->fogDensity * 0.5f);
	r = r + (L->fogR - r) * fog;
	g = g + (L->fogG - g) * fog;
	b = b + (L->fogB - b) * fog;
	r = clampf(r, 0, 1); g = clampf(g, 0, 1); b = clampf(b, 0, 1);
	return RGBA((int)(r * 255), (int)(g * 255), (int)(b * 255), (int)(clampf(alpha, 0, 1) * 255));
}

void r3_tube(Frame3D* f, int mat, const V3* pts, const float* r, int n, V3 ref, int sides, Col albedo)
{
	static V3 P[24 * 13];
	static Col C[24 * 13];
	if (n > 24) n = 24;
	if (sides > 12) sides = 12;
	for (int i = 0; i < n; i++) {
		V3 T = v3norm(v3sub(pts[i < n - 1 ? i + 1 : i], pts[i > 0 ? i - 1 : i]));
		V3 X = v3norm(v3madd(ref, T, -v3dot(ref, T)));
		V3 Z = v3cross(T, X);
		for (int s = 0; s <= sides; s++) {
			float a = TAU_F * s / sides;
			V3 d = v3add(v3mul(X, cosf(a)), v3mul(Z, sinf(a)));
			int k = i * (sides + 1) + s;
			P[k] = v3madd(pts[i], d, r[i]);
			C[k] = r3_shade(f, P[k], d, albedo, 1, false);
		}
	}
	for (int i = 0; i + 1 < n; i++)
		for (int s = 0; s < sides; s++) {
			int a = i * (sides + 1) + s, b = a + 1, c = a + sides + 1, d = c + 1;
			r3_quad(f, mat, vtx(P[a], 0, 0, C[a]), vtx(P[b], 0, 0, C[b]), vtx(P[d], 0, 0, C[d]), vtx(P[c], 0, 0, C[c]));
		}
}
