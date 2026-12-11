// mermaid.c - procedural 3D mermaid. Units are metres; body-local axes are
// x = side, y = spine (up), z = chest forward. The hip (top of the tail) is the origin.
#include "mermaid.h"
#include "tex.h"
#include "custom.h"
#include <string.h>
#ifdef TT_COUNT
#include <stdio.h>
#endif

#define DEG (PI_F / 180.0f)
#define NECK_PIVOT 0.60f

// ------------------------------------------------------------------ shapes

typedef struct { float rx, ry, rz, jaw, chin, cheek, back, crown; } HeadDef;
static const HeadDef HEADS[HEAD_SHAPES] = {
	/* oval  */ { 0.086f, 0.114f, 0.096f, 0.45f, 0.08f, 0.02f, 1.06f, 1.00f },
	/* heart */ { 0.090f, 0.112f, 0.095f, 0.62f, 0.12f, 0.07f, 1.06f, 1.02f },
	/* round */ { 0.093f, 0.108f, 0.098f, 0.22f, 0.04f, 0.04f, 1.04f, 1.00f },
	/* elfin */ { 0.083f, 0.117f, 0.094f, 0.64f, 0.14f, 0.03f, 1.10f, 1.05f },
	/* regal */ { 0.084f, 0.121f, 0.097f, 0.40f, 0.10f, 0.07f, 1.05f, 1.00f },
};

typedef struct { float bust, waist, hip, shoulder; } FigureDef;
static const FigureDef FIGURES_DEF[FIGURES] = {
	{ 0.020f, 0.92f, 0.95f, 0.97f }, { 0.028f, 1.0f, 1.0f, 1.0f }, { 0.038f, 1.03f, 1.1f, 1.0f },
};

// Unit-sphere direction -> shaped skull (no facial features). k scales outward.
static V3 head_shape_pt(const HeadDef* h, float lat, float lon, float k)
{
	float yn = sinf(lat), cl = cosf(lat);
	float x = sinf(lon) * cl, z = cosf(lon) * cl;
	float jawK = yn < -0.12f ? 1.0f - h->jaw * powf(smoothstepf(-0.12f, -1.0f, yn), 1.1f) : 1.0f;
	float cheekK = 1.0f + h->cheek * expf(-((yn + 0.1f) / 0.2f) * ((yn + 0.1f) / 0.2f)) * (z > 0 ? z : 0);
	float zk = z < 0 ? h->back : 1.0f;
	if (yn < -0.3f) zk *= 1.0f - 0.12f * smoothstepf(-0.3f, -1.0f, yn);
	float yk = yn > 0 ? h->crown : 1.0f;
	V3 p = v3(x * h->rx * jawK * cheekK, yn * h->ry * yk, z * h->rz * zk);
	if (z > 0) p.z += h->chin * h->rz * smoothstepf(-0.55f, -0.95f, yn) * z * z;
	return v3mul(p, k);
}

// Nose, brow, cheeks, lips and eye sockets, pushed forward only (so painted
// features, which are projected straight on, stay where they were painted).
static V3 face_detail(const HeadDef* h, V3 p)
{
	if (p.z <= 0) return p;
	float xn = p.x / h->rx, yn = p.y / h->ry, ax = fabsf(xn);
	float front = smoothstepf(0.0f, 0.6f, p.z / h->rz);
	float ridge = clampf((0.06f - yn) / 0.28f, 0, 1) * (1 - smoothstepf(-0.24f, -0.3f, yn));
	float dz = 0.015f * expf(-(xn * xn) / (0.07f * 0.07f)) * ridge;
	dz += 0.007f * expf(-(xn * xn) / (0.12f * 0.12f) - ((yn + 0.22f) * (yn + 0.22f)) / (0.05f * 0.05f));
	dz -= 0.007f * expf(-((ax - 0.36f) * (ax - 0.36f)) / (0.15f * 0.15f) - (yn * yn) / (0.11f * 0.11f));
	dz += 0.004f * expf(-((ax - 0.3f) * (ax - 0.3f)) / (0.22f * 0.22f) - ((yn - 0.2f) * (yn - 0.2f)) / (0.06f * 0.06f));
	dz += 0.005f * expf(-(xn * xn) / (0.2f * 0.2f) - ((yn + 0.5f) * (yn + 0.5f)) / (0.07f * 0.07f));
	dz += 0.005f * expf(-((ax - 0.5f) * (ax - 0.5f)) / (0.2f * 0.2f) - ((yn + 0.22f) * (yn + 0.22f)) / (0.14f * 0.14f));
	p.z += dz * front;
	return p;
}

void head_outline_uv(int shape, float a, float* u, float* v)
{
	const HeadDef* h = &HEADS[shape < 0 || shape >= HEAD_SHAPES ? 0 : shape];
	float lat = asinf(clampf(sinf(a), -1, 1));
	float lon = cosf(a) >= 0 ? PI_F * 0.5f : -PI_F * 0.5f;
	V3 p = head_shape_pt(h, lat, lon, 1.0f);
	*u = 0.5f + p.x / (2 * h->rx);
	*v = 0.5f - p.y / (2 * h->ry);
}

void tail_profile(float u, float* hw, float* hd)
{
	static const float U[8] = { 0.0f, 0.1f, 0.28f, 0.48f, 0.68f, 0.84f, 0.94f, 1.0f };
	static const float W[8] = { 0.118f, 0.127f, 0.108f, 0.078f, 0.054f, 0.037f, 0.030f, 0.034f };
	static const float D[8] = { 0.083f, 0.089f, 0.077f, 0.060f, 0.043f, 0.030f, 0.024f, 0.020f };
	for (int i = 0; i < 7; i++)
		if (u <= U[i + 1]) {
			float t = (u - U[i]) / (U[i + 1] - U[i]);
			t = t * t * (3 - 2 * t);
			*hw = W[i] + (W[i + 1] - W[i]) * t;
			*hd = D[i] + (D[i + 1] - D[i]) * t;
			return;
		}
	*hw = W[7]; *hd = D[7];
}

// torso cross-sections: y, half-width, front depth, back depth
static const float TS[][4] = {
	{ -0.04f, 0.112f, 0.076f, 0.080f }, { 0.00f, 0.118f, 0.080f, 0.085f }, { 0.05f, 0.108f, 0.072f, 0.078f },
	{ 0.10f, 0.088f, 0.062f, 0.066f }, { 0.14f, 0.080f, 0.058f, 0.060f }, { 0.19f, 0.084f, 0.062f, 0.062f },
	{ 0.25f, 0.095f, 0.068f, 0.065f }, { 0.30f, 0.105f, 0.072f, 0.068f }, { 0.35f, 0.111f, 0.073f, 0.068f },
	{ 0.40f, 0.117f, 0.070f, 0.068f }, { 0.44f, 0.127f, 0.064f, 0.066f }, { 0.465f, 0.131f, 0.058f, 0.062f },
	{ 0.49f, 0.104f, 0.050f, 0.055f }, { 0.51f, 0.070f, 0.044f, 0.048f }, { 0.53f, 0.046f, 0.040f, 0.043f },
	{ 0.57f, 0.038f, 0.036f, 0.039f }, { 0.61f, 0.036f, 0.035f, 0.037f }, { 0.65f, 0.035f, 0.034f, 0.036f },
};
#define NTS ((int)(sizeof(TS) / sizeof(TS[0])))

static void torso_section(const FigureDef* fg, float y, float* hw, float* zf, float* zb)
{
	int i = 0;
	while (i < NTS - 2 && y > TS[i + 1][0]) i++;
	float t = clampf((y - TS[i][0]) / (TS[i + 1][0] - TS[i][0]), 0, 1);
	t = t * t * (3 - 2 * t);
	*hw = TS[i][1] + (TS[i + 1][1] - TS[i][1]) * t;
	*zf = TS[i][2] + (TS[i + 1][2] - TS[i][2]) * t;
	*zb = TS[i][3] + (TS[i + 1][3] - TS[i][3]) * t;
	float k = 1.0f + (fg->hip - 1.0f) * (1 - smoothstepf(0.0f, 0.12f, y));
	k *= 1.0f + (fg->waist - 1.0f) * expf(-((y - 0.14f) / 0.06f) * ((y - 0.14f) / 0.06f));
	k *= 1.0f + (fg->shoulder - 1.0f) * smoothstepf(0.4f, 0.465f, y) * (1 - smoothstepf(0.5f, 0.53f, y));
	*hw *= k;
	*zf *= 0.5f + 0.5f * k;
	*zb *= 0.5f + 0.5f * k;
}

float torso_halfwidth(int figure, float y)
{
	float hw, zf, zb;
	torso_section(&FIGURES_DEF[figure < 0 || figure >= FIGURES ? 1 : figure], y, &hw, &zf, &zb);
	return hw;
}

static float angdiff(float a, float b)
{
	float d = a - b;
	while (d > PI_F) d -= TAU_F;
	while (d < -PI_F) d += TAU_F;
	return d;
}

static float bump(float th, float y, float thc, float yc, float sth, float sy)
{
	float a = angdiff(th, thc) / sth, b = (y - yc) / sy;
	return expf(-a * a - b * b);
}

// Torso surface point. th = 0 at her +x side, pi/2 at the front centre.
static V3 torso_point(const FigureDef* fg, float y, float th)
{
	float hw, zf, zb;
	torso_section(fg, y, &hw, &zf, &zb);
	float c = cosf(th), s = sinf(th);
	float zd = s > 0 ? zf : zb;
	V3 p = v3(hw * c, y, zd * s);
	V3 d = v3norm(v3(c / hw, 0, s / zd));
	float above = smoothstepf(0.0f, 0.04f, y);
	float off = 0;
	off += fg->bust * (bump(th, y, PI_F * 0.5f - 0.56f, 0.365f, 0.38f, 0.038f) + bump(th, y, PI_F * 0.5f + 0.56f, 0.365f, 0.38f, 0.038f));
	off += 0.007f * (bump(th, y, -PI_F * 0.5f - 0.7f, 0.40f, 0.45f, 0.05f) + bump(th, y, -PI_F * 0.5f + 0.7f, 0.40f, 0.45f, 0.05f));
	off -= 0.005f * bump(th, y, -PI_F * 0.5f, 0.27f, 0.12f, 0.17f);
	off += 0.003f * (bump(th, y, PI_F * 0.5f - 0.6f, 0.475f, 0.35f, 0.008f) + bump(th, y, PI_F * 0.5f + 0.6f, 0.475f, 0.35f, 0.008f));
	off += 0.004f * bump(th, y, PI_F * 0.5f, 0.06f, 0.7f, 0.04f);
	return v3madd(p, d, off * above);
}

// ------------------------------------------------------------------ frames

V3 mermaid_local(const Mermaid* m, V3 l) { return bpt(&m->body, m->pos, l); }
static V3 head_local(const Mermaid* m, V3 l) { return bpt(&m->head, m->headC, l); }
static const HeadDef* headdef(const Mermaid* m) { return &HEADS[m->look->head]; }
static const FigureDef* figdef(const Mermaid* m) { return &FIGURES_DEF[m->look->figure]; }
static float s01(uint8_t v) { return v / 100.0f; }

static void update_frames(Mermaid* m)
{
	const Look* l = m->look;
	V3 H = v3(sinf(m->yaw), 0, cosf(m->yaw));
	V3 Y = v3(0, 1, 0);
	V3 X = v3cross(Y, H);
	float a = m->tilt * (PI_F * 0.5f - m->pitch) + m->undul;
	float sway = fsin(m->t * 0.6f + m->phase) * (0.01f + 0.05f * s01(l->sway)) * (1 - m->tilt) + m->bank;
	m->body.x = X;
	m->body.y = v3rot(Y, X, a);
	m->body.z = v3rot(H, X, a);
	m->body.y = v3rot(m->body.y, m->body.z, sway);
	m->body.x = v3cross(m->body.y, m->body.z);
	float nod = -m->tilt * 1.05f + fsin(m->t * 0.7f + m->phase) * 0.04f + m->lookPitch;
	float turn = fsin(m->t * 0.45f + m->phase * 3) * 0.1f * (1 - m->tilt) + m->lookYaw;
	Basis h;
	h.x = m->body.x;
	h.y = v3rot(m->body.y, m->body.x, nod);
	h.z = v3rot(m->body.z, m->body.x, nod);
	h.x = v3rot(h.x, h.y, turn);
	h.z = v3rot(h.z, h.y, turn);
	m->head = h;
	V3 pivot = mermaid_local(m, v3(0, NECK_PIVOT, 0));
	m->headC = v3add(v3madd(pivot, h.y, 0.085f), v3mul(h.z, 0.012f));
	const HeadDef* hd = headdef(m);
	m->headEll.c = v3madd(m->headC, h.z, -0.004f);
	m->headEll.b = h;
	m->headEll.r = v3(hd->rx * 1.05f, hd->ry * hd->crown * 1.05f, hd->rz * 1.08f);
}

// ------------------------------------------------------------------ hair layouts

static uint32_t hairRng;
static float rj(void) { return rng_float(&hairRng) * 2.0f - 1.0f; } // -1..1

static CardDef* add_card(Mermaid* m, float lonDeg, float latDeg, V3 fall, float width, float len, float shade, int cols)
{
	if (m->ncards >= MAX_CARDS) return NULL;
	const Look* l = m->look;
	float w = s01(l->hairWild), vol = 0.75f + s01(l->hairVolume) * 0.65f;
	CardDef* c = &m->cards[m->ncards++];
	memset(c, 0, sizeof(*c));
	c->lon = (lonDeg + rj() * 10.0f * (0.3f + w)) * DEG;
	c->lat = (latDeg + rj() * 6.0f * (0.3f + w)) * DEG;
	c->fall = v3norm(v3add(fall, v3(rj() * 0.3f * w, 0, rj() * 0.25f * w)));
	c->width = width * (1.0f + rj() * 0.35f * (0.4f + w)) * vol;
	c->len = len * (1.0f + rj() * 0.22f * (0.4f + w));
	c->curve = (0.06f + 0.4f * w) * rj();
	c->phase = rng_float(&hairRng) * TAU_F;
	c->twist = rj() * 1.4f * w;
	c->shade = shade * (0.9f + 0.1f * rng_float(&hairRng));
	c->vOff = rng_float(&hairRng) * 0.12f;
	c->flipU = rng_float(&hairRng) < 0.5f;
	c->cols = (uint8_t)cols;
	return c;
}

static V3 fallv(float x, float y, float z) { return v3norm(v3(x, y, z)); }

static void fringe(Mermaid* m, float lonDeg, float latDeg, V3 fall, float width, float len, int cols)
{
	CardDef* c = add_card(m, lonDeg, latDeg, fall, width, len, 1.0f, cols);
	if (!c) return;
	c->lon = (lonDeg + rj() * 2.0f) * DEG;
	c->lat = (latDeg + rj() * 1.5f) * DEG;
	c->width *= cols == 1 ? 1.0f : 1.3f;
	c->twist *= 0.3f;
	c->fringe = 1;
}

static void pulled_back(Mermaid* m, float targetLon, float targetLat, float len)
{
	// short locks hugging the scalp, combed toward a tie point
	(void)targetLon; (void)targetLat;
	for (int i = 0; i < 6; i++) {
		float lon = -75 + i * 30.0f;
		CardDef* c = add_card(m, lon, 50, v3(-sinf(lon * DEG) * 0.25f, -0.5f, -1), 0.12f, len, 1.0f, 2);
		if (c) { c->curve *= 0.3f; c->twist = 0; }
	}
}

static void build_cards(Mermaid* m)
{
	const Look* l = m->look;
	m->ncards = 0;
	m->hasBraid = false;
	hairRng = 0x51ED27u + m->twin * 7919u + l->back * 131u + l->front * 17u + l->hairWild * 3u + 1u;
	const float L0 = 0.18f + s01(l->hairLen) * 0.8f;
	const float w = s01(l->hairWild);
	bool swept = l->back == BACK_SWEPT;
	// Fewer, broader locks: each card is a wide ribbon of hair, layered so
	// they overlap and cross as they fall.
	switch (l->back) {
	case BACK_LONG:
	case BACK_SWEPT: {
		for (int i = 0; i < 5; i++) { // under layer
			float lon = 112 + i * 34.0f;
			V3 f = v3(sinf(lon * DEG) * 0.2f + (swept ? 0.45f : 0), -1, -0.25f);
			add_card(m, lon, 4, f, 0.17f, L0, 0.62f, 2);
		}
		for (int i = 0; i < 6; i++) { // mid layer
			float lon = 80 + i * 40.0f;
			float sn = sinf(lon * DEG);
			V3 f = v3(sn * 0.35f, -1, -0.12f);
			if (swept) { f.x += 0.5f; if (sn > 0.1f) f.z += 0.55f; }
			add_card(m, lon, 28, f, 0.16f, L0 * 0.97f, 0.82f, 2);
		}
		for (int i = 0; i < 5; i++) { // crown layer
			float lon = 112 + i * 34.0f;
			V3 f = v3(sinf(lon * DEG) * 0.3f + (swept ? 0.25f : 0), -0.85f, -0.45f);
			add_card(m, lon, 56, f, 0.14f, L0 * 0.9f, 0.95f, 2);
		}
		for (int i = 0; i < 4; i++) { // top, swept back from the hairline
			float lon = -54 + i * 36.0f;
			CardDef* c = add_card(m, lon, 72, v3(sinf(lon * DEG) * 0.3f + (swept ? 0.2f : 0), -0.7f, -0.7f), 0.13f, L0 * 0.85f, 1.0f, 2);
			if (c) c->curve *= 0.5f;
		}
		for (int s = -1; s <= 1; s += 2) // locks over the shoulders
			add_card(m, swept ? 66.0f : s * 66.0f, 22, v3(swept ? 0.35f : s * 0.2f, -1, 0.45f), 0.11f, L0 * 0.85f, 0.95f, 2);
		for (int i = 0; i < 3; i++) { // a few loose strands
			float lon = 90 + rng_float(&hairRng) * 180;
			add_card(m, lon, 15 + rng_float(&hairRng) * 40, v3(sinf(lon * DEG) * 0.4f + (swept ? 0.4f : 0), -1, -0.2f),
			         0.035f, L0 * (0.85f + 0.2f * rng_float(&hairRng)), 0.95f, 1);
		}
		break;
	}
	case BACK_PONY: {
		pulled_back(m, 180, 40, 0.16f);
		V3 root = head_shape_pt(headdef(m), 40 * DEG, PI_F, 1.0f);
		for (int i = 0; i < 7; i++) {
			CardDef* c = add_card(m, 180, 40, v3(rj() * 0.25f, -1, -0.35f), 0.11f, L0 * 0.95f, 0.75f + 0.25f * (i & 1), 2);
			if (!c) break;
			c->useRoot = true;
			c->rootLocal = v3add(root, v3(rj() * 0.012f, rj() * 0.012f, -0.01f));
			c->hasStart = true;
			c->start = fallv(rj() * 0.3f, 0.45f, -1);
		}
		for (int i = 0; i < 2; i++)
			add_card(m, 130 + i * 100.0f, 20, v3(0, -1, -0.2f), 0.03f, L0 * 0.7f, 0.95f, 1);
		break;
	}
	case BACK_PIGTAILS: {
		pulled_back(m, 180, 30, 0.14f);
		for (int s = -1; s <= 1; s += 2) {
			V3 root = head_shape_pt(headdef(m), 36 * DEG, s * 100 * DEG, 1.0f);
			for (int i = 0; i < 4; i++) {
				CardDef* c = add_card(m, s * 100.0f, 36, v3(s * 0.3f + rj() * 0.15f, -1, -0.05f), 0.1f, L0 * 0.85f, 0.75f + 0.25f * (i & 1), 2);
				if (!c) break;
				c->useRoot = true;
				c->rootLocal = v3add(root, v3(s * 0.008f, rj() * 0.01f, rj() * 0.01f));
				c->hasStart = true;
				c->start = fallv(s * 1.0f, 0.35f, -0.15f);
			}
		}
		break;
	}
	case BACK_BUN:
		pulled_back(m, 180, 58, 0.17f);
		for (int i = 0; i < 2; i++)
			add_card(m, 160 + i * 40.0f, -5, v3(0, -1, -0.1f), 0.03f, 0.22f, 0.9f, 1);
		break;
	case BACK_BRAID:
		pulled_back(m, 180, 0, 0.2f);
		m->hasBraid = true;
		break;
	}

	switch (l->front) {
	case FRONT_SIDE:
		for (int i = 0; i < 3; i++)
			fringe(m, -42 + i * 30.0f, 56, v3(0.6f, -0.9f, 0.22f), 0.075f, 0.19f + 0.03f * rng_float(&hairRng), 2);
		break;
	case FRONT_BLUNT:
		for (int i = 0; i < 4; i++) {
			float lon = -48 + i * 32.0f;
			fringe(m, lon, 56, v3(sinf(lon * DEG) * 0.15f, -1, 0.28f), 0.08f, 0.13f, 2);
		}
		break;
	case FRONT_CURTAIN:
		for (int s = -1; s <= 1; s += 2)
			for (int i = 0; i < 2; i++)
				fringe(m, s * (24 + i * 24.0f), 56, v3(s * 0.5f, -1, 0.18f), 0.07f, 0.21f, 2);
		break;
	case FRONT_WISPY:
		for (int i = 0; i < 6; i++) {
			float lon = -50 + i * 20.0f;
			fringe(m, lon, 56, v3(rj() * 0.2f, -1, 0.28f), 0.035f, 0.11f + 0.04f * rng_float(&hairRng), 1);
		}
		break;
	case FRONT_FRAMING:
		for (int s = -1; s <= 1; s += 2)
			fringe(m, s * 45.0f, 45, v3(s * 0.15f, -1, 0.5f), 0.08f, L0 * 0.75f, 2);
		break;
	default:
		for (int i = 0; i < 3; i++)
			fringe(m, -27 + i * 27.0f, 56, v3(0, -0.5f, -1), 0.1f, 0.25f, 2);
		break;
	}
	(void)w;
}

static int card_nodes(const CardDef* c, float* seg)
{
	int n = 4 + (int)(c->len / 0.065f);
	if (n > CHAIN_MAX) n = CHAIN_MAX;
	*seg = c->len / (n - 1);
	return n;
}

static V3 card_root(const Mermaid* m, const CardDef* c)
{
	if (c->useRoot) return head_local(m, c->rootLocal);
	return head_local(m, head_shape_pt(headdef(m), c->lat, c->lon, 0.985f));
}

static Sphere body_spheres[10];

static void update_spheres(const Mermaid* m)
{
	const FigureDef* fg = figdef(m);
	static const float S[10][4] = {
		{ 0, 0.545f, -0.005f, 0.048f }, { -0.105f, 0.445f, -0.01f, 0.065f }, { 0.105f, 0.445f, -0.01f, 0.065f },
		{ 0, 0.40f, -0.03f, 0.09f }, { 0, 0.33f, 0.02f, 0.10f }, { -0.058f, 0.365f, 0.07f, 0.045f },
		{ 0.058f, 0.365f, 0.07f, 0.045f }, { 0, 0.20f, 0, 0.085f }, { 0, 0.03f, 0, 0.115f }, { 0, -0.2f, 0, 0.12f },
	};
	for (int i = 0; i < 10; i++) {
		float k = (i == 5 || i == 6) ? 0.8f + fg->bust * 8 : 1.0f;
		body_spheres[i].c = mermaid_local(m, v3(S[i][0], S[i][1], S[i][2] + ((i == 5 || i == 6) ? fg->bust * 0.5f : 0)));
		body_spheres[i].r = S[i][3] * k;
	}
}

// Body-local direction that carries hair at p forward over her shoulder on
// side sx, then down her front. Used while you paint the back of her top.
static V3 part_dir(const Mermaid* m, V3 p, float sx)
{
	V3 lp = binv(&m->body, v3sub(p, m->pos));
	float front = smoothstepf(-0.03f, 0.05f, lp.z);
	return v3norm(v3lerp(v3(sx * 0.7f, -0.7f, 0.6f), v3(sx * 0.12f, -1.0f, 0.12f), front));
}

// Rest pose of a lock: it leaves the scalp, drapes over the head and body,
// then falls, weaving sideways along an S-curve.
static void card_rest(const Mermaid* m, const CardDef* c, int n, float seg, V3* rest)
{
	rest[0] = card_root(m, c);
	V3 outLocal = binv(&m->body, v3norm(v3sub(rest[0], m->headC)));
	V3 side = v3norm(v3cross(c->fall, outLocal));

	// when she swims, every lock streams back along her body instead
	V3 fall = m->tilt > 0.01f ? v3norm(v3lerp(c->fall, v3(c->fall.x * 0.3f, -1, -0.12f), m->tilt * 0.85f)) : c->fall;
	// long locks can be swept forward over her shoulders (a ponytail all goes over one)
	float part = c->fringe ? 0 : m->part * smoothstepf(0.2f, 0.3f, c->len);
	float sx = (m->look->back == BACK_PONY && c->useRoot) || sinf(c->lon) >= -0.02f ? 1.0f : -1.0f;
	for (int j = 1; j < n; j++) {
		V3 f = part > 0.01f ? v3norm(v3lerp(fall, part_dir(m, rest[j - 1], sx), part)) : fall;
		V3 d = f;
		if (c->hasStart) d = v3norm(v3lerp(c->start, f, smoothstepf(0, 3.0f, (float)j)));
		d = v3norm(v3madd(d, side, c->curve * fsin(c->phase + j * 0.55f)));
		V3 p = v3madd(rest[j - 1], bdir(&m->body, d), seg);
		ellipsoid_push(&m->headEll, 1.07f, &p);
		for (int k = 0; k < 5; k++) { // drape over neck, shoulders and back
			const Sphere* s = &body_spheres[k];
			V3 dd = v3sub(p, s->c);
			float l2 = v3dot(dd, dd), r = s->r * 1.06f;
			if (l2 < r * r && l2 > 1e-10f) p = v3madd(s->c, dd, r / sqrtf(l2));
		}
		V3 dd = v3sub(p, rest[j - 1]);
		float l = v3len(dd);
		rest[j] = l > 1e-6f ? v3madd(rest[j - 1], dd, seg / l) : p;
	}
}

static void build_hair(Mermaid* m)
{
	build_cards(m);
	update_spheres(m);
	for (int i = 0; i < m->ncards; i++) {
		float seg;
		int n = card_nodes(&m->cards[i], &seg);
		Chain* ch = &m->hair[i];
		ch->n = n;
		V3 rest[CHAIN_MAX];
		card_rest(m, &m->cards[i], n, seg, rest);
		for (int j = 0; j < n; j++) { ch->p[j] = ch->o[j] = rest[j]; ch->len[j] = seg; }
	}
	if (m->hasBraid) {
		V3 root = head_local(m, head_shape_pt(headdef(m), -8 * DEG, PI_F, 1.0f));
		float L = 0.25f + s01(m->look->hairLen) * 0.7f;
		chain_init(&m->braid, root, v3mul(m->body.y, -1), 12, L / 11);
	}
}

static uint32_t config_key(const Look* l)
{
	uint32_t k = 2166136261u;
	const uint8_t v[] = { l->back, l->front, l->hairLen, l->hairWild, l->hairVolume, l->head, l->tailLen, l->frills, l->model };
	for (size_t i = 0; i < sizeof(v); i++) { k ^= v[i]; k *= 16777619u; }
	return k;
}

void mermaid_init(Mermaid* m, Look* look, int twin, V3 pos)
{
	memset(m, 0, sizeof(*m));
	m->look = look;
	m->twin = twin;
	m->pos = pos;
	m->phase = twin * 1.7f;
	m->modelSea = MODEL_HERO_SEA;
	m->modelLand = MODEL_HERO_LAND;
	m->texVariant = -1;
	m->scale = 1;
	update_frames(m);
	m->tailLen = custom_uses(m) ? custom_tail_len_of(m) : 0.85f + s01(look->tailLen) * 0.4f;
	chain_init(&m->tail, pos, v3(0, -1, 0), TAIL_NODES, m->tailLen / (TAIL_NODES - 1));
	build_hair(m);
	m->key = config_key(look);
}

// ------------------------------------------------------------------ update

static void cloth_step(V3* P, V3* O, const V3* rest, const float* stiff, int n, const Mermaid* m, float dt, float time, float ripple)
{
	for (int i = 0; i < n; i++) {
		if (stiff[i] >= 1.0f) { O[i] = P[i] = rest[i]; continue; }
		V3 vel = v3mul(v3sub(P[i], O[i]), 0.92f);
		V3 acc = v3madd(v3(0, -0.25f, 0), water_current(P[i], time), 0.1f + 0.9f * ripple);
		O[i] = P[i];
		P[i] = v3add(P[i], v3madd(vel, acc, dt * dt));
		V3 d = v3mul(v3sub(rest[i], P[i]), stiff[i]);
		P[i] = v3add(P[i], d);
		O[i] = v3madd(O[i], d, 0.5f);
	}
	(void)m;
}

static void tail_frame(const Mermaid* m, float u, V3* c, V3* X, V3* T)
{
	int n = m->tail.n;
	float x = clampf(u, 0, 1) * (n - 1);
	int i = (int)x;
	if (i >= n - 1) i = n - 2;
	*c = v3lerp(m->tail.p[i], m->tail.p[i + 1], x - i);
	*T = v3norm(v3sub(m->tail.p[i + 1], m->tail.p[i]));
	*X = v3norm(v3madd(m->body.x, *T, -v3dot(m->body.x, *T)));
}

void mermaid_update(Mermaid* m, float steerYaw, float steerPitch, float thrust, bool swimMode,
                    V3 studioPos, float dt, float time, float waveBoost)
{
	const Look* l = m->look;
	m->t += dt;
	uint32_t key = config_key(l);
	if (key != m->key) {
		m->key = key;
		float newLen = custom_uses(m) ? custom_tail_len_of(m) : 0.85f + s01(l->tailLen) * 0.4f;
		m->chairInit = false;
		if (fabsf(newLen - m->tailLen) > 1e-4f) {
			m->tailLen = newLen;
			for (int i = 0; i < m->tail.n; i++) m->tail.len[i] = newLen / (TAIL_NODES - 1);
		}
		build_hair(m);
		m->finInit = false;
	}
	float ripple = clampf(s01(l->ripple) + waveBoost, 0, 2.0f);
	float flutter = s01(l->flutter);
	m->part += ((swimMode ? 0 : m->partTarget) - m->part) * (1 - expf(-3.0f * dt));

	// --- body motion
	float speed = v3len(m->vel);
	if (m->onLand) {
		// the game walks her; she stays upright
		m->vel = v3(0, 0, 0);
		m->pitch *= expf(-5.0f * dt);
		m->tilt += (0 - m->tilt) * (1 - expf(-6.0f * dt));
	} else if (swimMode) {
		m->yaw -= steerYaw * 1.9f * dt;
		m->pitch = clampf(m->pitch + steerPitch * 1.3f * dt, -1.0f, 1.0f);
		if (fabsf(steerPitch) < 0.1f) m->pitch *= 1.0f - 0.6f * dt;
		V3 dir = v3(sinf(m->yaw) * cosf(m->pitch), sinf(m->pitch), cosf(m->yaw) * cosf(m->pitch));
		m->vel = v3madd(m->vel, dir, thrust * 3.2f * dt);
		m->vel = v3mul(m->vel, expf(-1.4f * dt));
		float r = m->openWater ? 0 : sqrtf(m->pos.x * m->pos.x + m->pos.z * m->pos.z);
		if (r > 4.4f) m->vel = v3madd(m->vel, v3(m->pos.x / r, 0, m->pos.z / r), -(r - 4.4f) * 8 * dt);
		if (!m->openWater && m->pos.y < -0.5f) m->vel.y += (-0.5f - m->pos.y) * 8 * dt;
		if (!m->openWater && m->pos.y > 2.4f) m->vel.y -= (m->pos.y - 2.4f) * 8 * dt;
		float tiltTarget = clampf(0.45f + speed * 0.9f + thrust * 0.3f, 0, 1);
		m->tilt += (tiltTarget - m->tilt) * (1 - expf(-2.5f * dt));
		// lean into turns, and rise and dip with each stroke like a dolphin
		float bankT = clampf(-steerYaw * (0.25f + 0.35f * m->swim), -0.5f, 0.5f);
		m->bank += (bankT - m->bank) * (1 - expf(-3.0f * dt));
		m->vel = v3madd(m->vel, v3cross(m->body.x, dir), fcos(m->kickPhase - 0.4f) * 0.9f * m->swim * dt);
	} else {
		V3 to = v3sub(studioPos, m->pos);
		m->vel = v3madd(m->vel, to, 6.0f * dt);
		m->vel = v3mul(m->vel, expf(-3.5f * dt));
		m->vel.y += fcos(m->t * 1.1f + m->phase) * (0.01f + 0.05f * s01(l->sway)) * dt;
		float dy = angdiff(m->faceYaw, m->yaw);
		m->yaw += dy * (1 - expf(-2.0f * dt));
		m->pitch *= expf(-3.0f * dt);
		m->tilt += (0 - m->tilt) * (1 - expf(-2.5f * dt));
	}
	m->pos = v3madd(m->pos, m->vel, dt);
	float effort = clampf(speed * 0.9f + thrust * 0.6f, 0, 1);
	m->swim += (effort - m->swim) * (1 - expf(-3.0f * dt));
	m->kickPhase += (1.4f + 4.5f * m->swim) * dt;
	if (!swimMode || m->onLand) m->bank *= expf(-4.0f * dt);
	// a wave rolls through her whole body: chest, hips, then down the tail
	float undT = m->onLand ? 0 : (0.2f * m->swim + 0.035f * (1 - m->swim)) * fsin(m->kickPhase + 1.1f);
	m->undul += (undT - m->undul) * (1 - expf(-10.0f * dt));
	update_frames(m);
	update_spheres(m);

	// --- tail: dolphin-kick undulation plus an elegant S-curve when floating
	{
		V3 rest[CHAIN_MAX];
		float stiff[CHAIN_MAX];
		int n = m->tail.n;
		float seg = m->tailLen / (n - 1);
		float amp = (0.03f + 0.14f * s01(l->sway)) * (1 - m->swim) + 0.42f * m->swim;
		V3 down = v3mul(m->body.y, -1);
		rest[0] = m->pos;
		for (int i = 1; i < n; i++) {
			float u = (float)i / (n - 1);
			float curl = (0.2f * u - 0.6f * u * u) * (1 - m->tilt);
			// the kick starts high in the tail and grows toward the fluke
			float wave = amp * fsin(m->kickPhase - i * 0.55f) * (0.45f + 0.55f * u);
			rest[i] = v3madd(rest[i - 1], v3rot(down, m->body.x, curl + wave), seg);
			stiff[i] = 0.45f + (0.1f - 0.45f) * u;
		}
		ChainParams p = { rest, stiff, v3(0, 0, 0), water_current, 0.05f + 0.35f * ripple, time, 0.06f, NULL, 0, NULL, 2,
		                  m->body.x, 0, 0, 0, 0 };
		chain_step(&m->tail, m->pos, &p, dt);
	}

	// --- fin cloth: the painted canvas is a sheet hanging from the tail tip
	{
		V3 c, X, T;
		tail_frame(m, 1.0f, &c, &X, &T);
		m->tipP = m->tail.p[m->tail.n - 1];
		m->tipB.x = X; m->tipB.y = T; m->tipB.z = v3cross(T, X);
		float S = 0.26f + s01(l->finSize) * 0.34f;
		float soft = s01(l->finSoft);
		V3 rest[FIN_N * FIN_N];
		float stiff[FIN_N * FIN_N];
		for (int j = 0; j < FIN_N; j++)
			for (int i = 0; i < FIN_N; i++) {
				float u = (float)i / (FIN_N - 1), v = (float)j / (FIN_N - 1);
				float cu = (u - 0.5f) * 2;
				float wave = flutter * 0.06f * S * v * sqrtf(v) * fsin(m->t * (2.5f + 4.0f * flutter) - v * 5.0f - u * 2.5f);
				float cup = 0.06f * S * cu * cu * v;
				V3 p = v3add(v3madd(m->tipP, X, cu * 0.5f * S), v3mul(T, v * S));
				rest[j * FIN_N + i] = v3madd(p, m->tipB.z, cup + wave);
				float d = clampf(sqrtf(cu * cu * 0.25f + v * v) / 0.9f, 0, 1);
				stiff[j * FIN_N + i] = (j == 0 && fabsf(cu) < 0.3f) ? 1.0f : 0.45f + ((0.2f - 0.17f * soft) - 0.45f) * d;
			}
		if (!m->finInit) { memcpy(m->finP, rest, sizeof(rest)); memcpy(m->finO, rest, sizeof(rest)); }
		cloth_step(m->finP, m->finO, rest, stiff, FIN_N * FIN_N, m, dt, time, ripple);

		// hip frills
		if (l->frills != FRILLS_OFF) {
			float F = l->frills == FRILLS_BIG ? 0.17f : 0.1f;
			for (int s = 0; s < 2; s++) {
				float sg = s ? -1.0f : 1.0f;
				V3 fr[FR_N * FR_N];
				float fs[FR_N * FR_N];
				for (int j = 0; j < FR_N; j++) {
					float t = (float)j / (FR_N - 1);
					V3 cc, XX, TT;
					tail_frame(m, 0.07f + 0.16f * t, &cc, &XX, &TT);
					float hw, hd;
					tail_profile(0.07f + 0.16f * t, &hw, &hd);
					V3 root = v3madd(cc, XX, sg * hw * 0.95f);
					V3 out = v3norm(v3add(v3mul(XX, sg * 0.8f), v3mul(TT, 0.6f)));
					V3 nrm = v3cross(out, TT);
					for (int i = 0; i < FR_N; i++) {
						float si = (float)i / (FR_N - 1);
						float wave = flutter * 0.25f * F * si * fsin(m->t * (3.0f + 4.0f * flutter) - si * 4 - t * 3 + s);
						fr[j * FR_N + i] = v3madd(v3madd(root, out, si * F), nrm, wave);
						fs[j * FR_N + i] = i == 0 ? 1.0f : 0.4f - 0.3f * soft * si;
					}
				}
				if (!m->finInit) { memcpy(m->frP[s], fr, sizeof(fr)); memcpy(m->frO[s], fr, sizeof(fr)); }
				cloth_step(m->frP[s], m->frO[s], fr, fs, FR_N * FR_N, m, dt, time, ripple);
			}
		}
		m->finInit = true;
	}

	// --- hair locks
	if (custom_uses(m)) custom_update(m, dt, time, ripple, flutter);
	else {
		float fl = s01(l->hairFloat), soft = s01(l->hairSoft);
		// Only the first couple of segments hold their shape firmly; past that the
		// locks are nearly free, so they drift, swing and tangle in the water.
		float stiffBase = (0.07f + (0.008f - 0.07f) * soft) * (1.0f - 0.5f * m->tilt);
		for (int i = 0; i < m->ncards; i++) {
			const CardDef* cd = &m->cards[i];
			Chain* c = &m->hair[i];
			V3 rest[CHAIN_MAX];
			float stiff[CHAIN_MAX];
			card_rest(m, cd, c->n, c->len[1], rest);
			for (int j = 1; j < c->n; j++) {
				float u = (float)j / (c->n - 1);
				// fringes, crown locks and short combed-back locks keep their shape near the scalp
				float hold = cd->fringe ? 0.6f * (1 - 0.5f * u)
				           : (cd->lat > 1.1f || cd->len < 0.25f) ? 0.55f * clampf(1 - u / 0.55f, 0, 1) : 0;
				stiff[j] = stiffBase * (1 - u) * (1 - u) + hold + (j == 1 ? 0.5f : j == 2 ? 0.12f : 0);
			}
			V3 out = v3norm(v3sub(rest[0], m->headC));
			ChainParams p = { rest, stiff, v3(0, -1.2f + 1.5f * fl, 0), water_current, 0.25f + 1.6f * ripple,
			                  time + cd->phase * 0.6f, 0.035f, body_spheres, 10, &m->headEll, 2,
			                  out, flutter * (cd->cols == 1 ? 1.6f : 0.8f), 3.5f + 3.0f * flutter, cd->phase, 0 };
			chain_step(c, rest[0], &p, dt);
		}
		if (m->hasBraid) {
			V3 root = head_local(m, head_shape_pt(headdef(m), -8 * DEG, PI_F, 1.0f));
			V3 rest[CHAIN_MAX];
			float stiff[CHAIN_MAX];
			rest[0] = root;
			for (int j = 1; j < m->braid.n; j++) {
				V3 d = v3norm(v3add(v3mul(m->body.y, -1), v3mul(m->body.z, -0.25f)));
				if (m->part > 0.01f) d = v3norm(v3lerp(d, bdir(&m->body, part_dir(m, rest[j - 1], 1.0f)), m->part));
				V3 p = v3madd(rest[j - 1], d, m->braid.len[1]);
				for (int k = 0; k < 5; k++) {
					const Sphere* s = &body_spheres[k];
					V3 dd = v3sub(p, s->c);
					float l2 = v3dot(dd, dd), r = s->r * 1.25f;
					if (l2 < r * r && l2 > 1e-10f) p = v3madd(s->c, dd, r / sqrtf(l2));
				}
				rest[j] = p;
				stiff[j] = 0.12f * (1 - 0.6f * (float)j / m->braid.n) * (1.0f - 0.6f * soft);
			}
			ChainParams p = { rest, stiff, v3(0, -1.0f + fl, 0), water_current, 0.05f + 0.6f * ripple, time, 0.07f,
			                  body_spheres, 10, &m->headEll, 2, m->body.x, flutter * 0.3f, 2.5f, 0, 0 };
			chain_step(&m->braid, root, &p, dt);
		}
	}
}

// ------------------------------------------------------------------ drawing helpers

#define GMAX (40 * 32)
static V3 GP[GMAX], GN[GMAX];
static Vtx GV[GMAX];

// Normals from the grid itself (so sculpted bumps shade correctly), oriented
// away from the given axis point of each ring.
static void grid_normals(int rings, int cols, bool wrap, const V3* axis)
{
	for (int r = 0; r < rings; r++)
		for (int c = 0; c < cols; c++) {
			int c0 = c - 1, c1 = c + 1;
			if (wrap) { if (c0 < 0) c0 = cols - 2; if (c1 > cols - 1) c1 = 1; }
			else { if (c0 < 0) c0 = 0; if (c1 > cols - 1) c1 = cols - 1; }
			int r0 = r > 0 ? r - 1 : r, r1 = r < rings - 1 ? r + 1 : r;
			V3 du = v3sub(GP[r * cols + c1], GP[r * cols + c0]);
			V3 dv = v3sub(GP[r1 * cols + c], GP[r0 * cols + c]);
			V3 n = v3cross(du, dv);
			float l = v3len(n);
			V3 out = v3sub(GP[r * cols + c], axis[r]);
			n = l > 1e-9f ? v3mul(n, 1.0f / l) : v3norm(out);
			if (v3dot(n, out) < 0) n = v3mul(n, -1);
			GN[r * cols + c] = n;
		}
}

static void emit_quad(Frame3D* f, int mat, int a, int b, int c, int d) { r3_quad(f, mat, GV[a], GV[b], GV[c], GV[d]); }

static void emit_grid(Frame3D* f, int mat, int rings, int cols)
{
	for (int r = 0; r + 1 < rings; r++)
		for (int c = 0; c + 1 < cols; c++) {
			int a = r * cols + c;
			emit_quad(f, mat, a, a + 1, a + cols + 1, a + cols);
		}
}

static V3 catmull(V3 a, V3 b, V3 c, V3 d, float t)
{
	float t2 = t * t, t3 = t2 * t;
	V3 r = v3mul(b, 2);
	r = v3add(r, v3mul(v3sub(c, a), t));
	r = v3add(r, v3mul(v3add(v3sub(v3mul(a, 2), v3mul(b, 5)), v3sub(v3mul(c, 4), d)), t2));
	r = v3add(r, v3mul(v3add(v3sub(v3mul(b, 3), a), v3sub(d, v3mul(c, 3))), t3));
	return v3mul(r, 0.5f);
}

V3 mermaid_tail_point(const Mermaid* m, float u)
{
	float x = clampf(u, 0, 1) * (m->tail.n - 1);
	int i = (int)x;
	if (i >= m->tail.n - 1) return m->tail.p[m->tail.n - 1];
	return v3lerp(m->tail.p[i], m->tail.p[i + 1], x - i);
}

static float hairline(float lon) { return (48.0f + (-40.0f - 48.0f) * (1 - cosf(lon)) * 0.5f) * DEG; }

static int hair_finish(const Look* l) { return l->hairShine < 33 ? FINISH_MATTE : l->hairShine < 66 ? FINISH_SATIN : FINISH_GLOSS; }

// ------------------------------------------------------------------ body parts

static void draw_head(const Mermaid* m, Frame3D* f)
{
	enum { LAT = 18, LON = 24 };
	const Look* l = m->look;
	const HeadDef* h = headdef(m);
	int fin = l->finish[FT_SKIN];
	int matFace = r3_mat(f, TEX_PART(m->twin, PART_FACE), MODE_OVERLAY, PASS_OPAQUE, l->skin);
	int matSkin = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	V3 axis[LAT + 1];
	static V3 local[(LAT + 1) * (LON + 1)];
	for (int a = 0; a <= LAT; a++) {
		float lat = -PI_F * 0.5f + PI_F * a / LAT;
		axis[a] = m->headC;
		for (int o = 0; o <= LON; o++) {
			float lon = -PI_F + TAU_F * o / LON;
			V3 p = head_shape_pt(h, lat, lon, 1.0f);
			local[a * (LON + 1) + o] = p;
			GP[a * (LON + 1) + o] = head_local(m, p);
		}
	}
	// Light the face with the smooth skull's normals: the nose and lips are
	// smaller than the mesh, so their own normals would smear grey wedges
	// across the face. They still shape the profile, and the painted face
	// carries the detail.
	grid_normals(LAT + 1, LON + 1, true, axis);
	for (int i = 0; i < (LAT + 1) * (LON + 1); i++) {
		local[i] = face_detail(h, local[i]);
		GP[i] = head_local(m, local[i]);
	}
	static Vtx front[(LAT + 1) * (LON + 1)];
	for (int i = 0; i < (LAT + 1) * (LON + 1); i++) {
		V3 p = local[i];
		float u = 0.5f + p.x / (2 * h->rx), v = 0.5f - p.y / (2 * h->ry);
		r3_lit_both(f, GP[i], GN[i], u, v, l->skin, fin, &front[i], &GV[i]);
	}
	for (int a = 0; a < LAT; a++) {
		float latLo = -PI_F * 0.5f + PI_F * a / LAT;
		for (int o = 0; o < LON; o++) {
			float lonMid = -PI_F + TAU_F * (o + 0.5f) / LON;
			if (latLo > hairline(lonMid) + 0.12f) continue; // hidden under the scalp
			int i0 = a * (LON + 1) + o, i1 = i0 + 1, i2 = i0 + LON + 1, i3 = i2 + 1;
			if (cosf(lonMid) > 0) r3_quad(f, matFace, front[i0], front[i1], front[i3], front[i2]);
			else r3_quad(f, matSkin, GV[i0], GV[i1], GV[i3], GV[i2]);
		}
	}
}

static void draw_ears(const Mermaid* m, Frame3D* f)
{
	const Look* l = m->look;
	if (l->ears == EARS_NONE) return;
	const HeadDef* h = headdef(m);
	int skinMat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	for (int s = -1; s <= 1; s += 2) {
		V3 base = head_shape_pt(h, -0.03f, s * PI_F * 0.5f, 0.96f);
		if (l->ears == EARS_FIN) {
			int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_BLEND, 0);
			V3 root = head_local(m, base);
			for (int r = 0; r < 4; r++) {
				float a0 = (-0.3f + r * 0.35f), a1 = a0 + 0.35f;
				float l0 = 0.04f + 0.012f * sinf(r * 1.3f), l1 = 0.04f + 0.012f * sinf((r + 1) * 1.3f);
				float fl = fsin(m->t * (3 + 3 * s01(l->flutter)) + r) * 0.15f * s01(l->flutter);
				V3 d0 = bdir(&m->head, v3norm(v3(s * 0.55f, sinf(a0 + fl), -cosf(a0 + fl))));
				V3 d1 = bdir(&m->head, v3norm(v3(s * 0.55f, sinf(a1 + fl), -cosf(a1 + fl))));
				V3 nrm = v3norm(v3cross(d0, d1));
				Vtx A = r3_lit(f, root, nrm, 0, 0, l->fins, 0.9f, true, l->finish[FT_FINS]);
				Vtx B = r3_lit(f, v3madd(root, d0, l0), nrm, 0, 0, col_lerp(l->fins, HEXC(0xFFFFFF), 0.3f), 0.55f, true, l->finish[FT_FINS]);
				Vtx C = r3_lit(f, v3madd(root, d1, l1), nrm, 0, 0, col_lerp(l->fins, HEXC(0xFFFFFF), 0.3f), 0.55f, true, l->finish[FT_FINS]);
				r3_tri(f, mat, A, B, C);
			}
			continue;
		}
		enum { R = 6, C = 9 };
		V3 axis[R];
		for (int r = 0; r < R; r++) {
			float t = (float)r / (R - 1); // 0 = bottom (lobe), 1 = top
			float y = -0.024f + t * 0.05f;
			float w = 0.012f * sinf(PI_F * clampf(t * 1.05f, 0, 1)) + 0.004f;
			float back = 0;
			if (l->ears == EARS_ELF && t > 0.5f) { y += (t - 0.5f) * 0.05f; back = (t - 0.5f) * 0.035f; w *= 1.0f - (t - 0.5f) * 1.2f; }
			axis[r] = head_local(m, v3add(base, v3(0, y, -back)));
			for (int c = 0; c < C; c++) {
				float a = PI_F * c / (C - 1);
				V3 p = v3add(base, v3(s * (0.004f + sinf(a) * 0.008f), y, -back + cosf(a) * w));
				GP[r * C + c] = head_local(m, p);
			}
		}
		grid_normals(R, C, false, axis);
		for (int i = 0; i < R * C; i++) GV[i] = r3_lit(f, GP[i], GN[i], 0, 0, l->skin, 1, true, l->finish[FT_SKIN]);
		emit_grid(f, skinMat, R, C);
	}
}

static void draw_scalp(const Mermaid* m, Frame3D* f)
{
	enum { LON = 22, R = 6 };
	const Look* l = m->look;
	int mat = r3_mat(f, TEX_SCALP, MODE_MODULATE, PASS_OPAQUE, 0);
	V3 axis[R + 1];
	for (int r = 0; r <= R; r++) {
		axis[r] = m->headC;
		for (int o = 0; o <= LON; o++) {
			float lon = -PI_F + TAU_F * o / LON;
			float lat = PI_F * 0.5f + (hairline(lon) - PI_F * 0.5f) * ((float)r / R);
			GP[r * (LON + 1) + o] = head_local(m, head_shape_pt(headdef(m), lat, lon, 1.03f));
		}
	}
	grid_normals(R + 1, LON + 1, true, axis);
	for (int r = 0; r <= R; r++)
		for (int o = 0; o <= LON; o++) {
			int i = r * (LON + 1) + o;
			GV[i] = r3_lit(f, GP[i], GN[i], (float)o / LON * 4.0f, (float)r / R, l->hairColor, 1, false, hair_finish(l));
		}
	emit_grid(f, mat, R + 1, LON + 1);
}

static void draw_torso(const Mermaid* m, Frame3D* f)
{
	enum { RINGS = 20, SIDES = 18, COLS = SIDES + 1 };
	const Look* l = m->look;
	const FigureDef* fg = figdef(m);
	int mat = r3_mat_masked(f, TEX_PART(m->twin, PART_TOP), MODE_OVERLAY, PASS_OPAQUE, l->skin);
	V3 pivot = mermaid_local(m, v3(0, NECK_PIVOT, 0));
	V3 axis[RINGS];
	static float lx[RINGS * COLS], ly[RINGS * COLS];
	for (int r = 0; r < RINGS; r++) {
		float y = -0.04f + 0.69f * r / (RINGS - 1);
		float b = smoothstepf(0.5f, 0.63f, y);
		Basis B;
		B.x = v3norm(v3lerp(m->body.x, m->head.x, b));
		B.y = v3norm(v3lerp(m->body.y, m->head.y, b));
		B.z = v3norm(v3lerp(m->body.z, m->head.z, b));
		V3 o = y < 0.5f ? mermaid_local(m, v3(0, y, 0)) : v3madd(pivot, B.y, y - NECK_PIVOT);
		axis[r] = o;
		for (int s = 0; s < COLS; s++) {
			float th = TAU_F * s / SIDES;
			V3 p = torso_point(fg, y, th);
			lx[r * COLS + s] = p.x; ly[r * COLS + s] = y;
			GP[r * COLS + s] = bpt(&B, o, v3(p.x, 0, p.z));
		}
	}
	grid_normals(RINGS, COLS, true, axis);
	for (int i = 0; i < RINGS * COLS; i++) GV[i] = r3_lit_overlay(f, GP[i], GN[i], 0, 0, 1, l->finish[FT_SKIN], l->finish[FT_TOP]);
	// outfit canvas: left half = front view, right half = back view
	for (int r = 0; r + 1 < RINGS; r++)
		for (int s = 0; s < SIDES; s++) {
			bool front = s < SIDES / 2;
			int id[4] = { r * COLS + s, r * COLS + s + 1, (r + 1) * COLS + s + 1, (r + 1) * COLS + s };
			Vtx q[4];
			for (int k = 0; k < 4; k++) {
				q[k] = GV[id[k]];
				float xu = 0.5f + lx[id[k]] / TOP_W_M;
				q[k].u = front ? xu * 0.5f : 0.5f + (1.0f - xu) * 0.5f;
				q[k].v = (TOP_H_M - ly[id[k]]) / TOP_H_M;
			}
			r3_quad(f, mat, q[0], q[1], q[2], q[3]);
		}
}

static void draw_shells(const Mermaid* m, Frame3D* f)
{
	const Look* l = m->look;
	if (!l->shells) return;
	const FigureDef* fg = figdef(m);
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	int fin = l->finish[FT_TOP];
	enum { A = 4, O = 13 };
	for (int s = -1; s <= 1; s += 2) {
		float thc = PI_F * 0.5f - s * 0.56f, yc = 0.366f;
		V3 axis[A + 1];
		for (int a = 0; a <= A; a++) {
			float r = (float)a / A;
			axis[a] = mermaid_local(m, v3(0, yc, 0));
			for (int o = 0; o < O; o++) {
				float ph = TAU_F * o / (O - 1);
				float scal = 1.0f + 0.07f * cosf(ph * 9.0f) * r;
				float th = thc + r * cosf(ph) * 0.42f * scal, y = yc + r * sinf(ph) * 0.052f * scal;
				V3 p = torso_point(fg, y, th);
				V3 out = v3norm(v3(p.x, 0, p.z));
				float lift = 0.004f + 0.012f * (1 - r * r) + 0.0016f * cosf(ph * 9.0f) * r;
				GP[a * O + o] = mermaid_local(m, v3madd(p, out, lift));
			}
		}
		grid_normals(A + 1, O, true, axis);
		for (int i = 0; i < (A + 1) * O; i++) {
			int o = i % O;
			float rib = 0.88f + 0.12f * cosf(TAU_F * o / (O - 1) * 9.0f);
			GV[i] = r3_lit(f, GP[i], GN[i], 0, 0, col_scale(l->top, rib), 1, false, fin);
		}
		emit_grid(f, mat, A + 1, O);
		// halter strap up to the neck
		V3 pts[6];
		float rr[6];
		for (int k = 0; k < 6; k++) {
			float t = k / 5.0f;
			float th = thc - s * 0.38f * t, y = 0.402f + 0.115f * t;
			V3 p = torso_point(fg, y, th);
			pts[k] = mermaid_local(m, v3madd(p, v3norm(v3(p.x, 0, p.z)), 0.004f));
			rr[k] = 0.0035f;
		}
		r3_tube(f, mat, pts, rr, 6, m->body.y, 5, l->top, fin);
	}
	int pm = r3_mat(f, TEX_PEARL, MODE_MODULATE, PASS_CUTOUT, 0);
	V3 pp = mermaid_local(m, v3madd(torso_point(fg, 0.355f, PI_F * 0.5f), v3(0, 0, 1), 0.012f));
	r3_billboard(f, pm, pp, 0.010f, r3_shade(f, pp, m->body.z, HEXC(0xFFF4F8), 1, true));
}

static void draw_hand(const Mermaid* m, Frame3D* f, int mat, V3 wrist, V3 A, float s, Col skin, int fin)
{
	// A = finger direction; palm faces her body, thumb toward the front
	V3 P = v3norm(v3madd(v3mul(m->body.x, -s), A, -v3dot(v3mul(m->body.x, -s), A)));
	V3 W = v3cross(P, A);
	if (v3dot(W, m->body.z) < 0) W = v3mul(W, -1);
	V3 pts[5];
	float rx[5] = { 0.019f, 0.024f, 0.027f, 0.027f, 0.024f }, rz[5] = { 0.012f, 0.011f, 0.010f, 0.009f, 0.008f };
	for (int i = 0; i < 5; i++) pts[i] = v3madd(wrist, A, 0.016f * i);
	// palm: flattened tube (rx across, rz through)
	{
		enum { SIDES = 7 };
		V3 axis[5];
		for (int i = 0; i < 5; i++) {
			axis[i] = pts[i];
			for (int k = 0; k <= SIDES; k++) {
				float a = TAU_F * k / SIDES;
				GP[i * (SIDES + 1) + k] = v3add(pts[i], v3add(v3mul(W, cosf(a) * rx[i]), v3mul(P, sinf(a) * rz[i])));
			}
		}
		grid_normals(5, SIDES + 1, true, axis);
		for (int i = 0; i < 5 * (SIDES + 1); i++) GV[i] = r3_lit(f, GP[i], GN[i], 0, 0, skin, 1, false, fin);
		emit_grid(f, mat, 5, SIDES + 1);
	}
	// fingers curl gently toward the palm
	static const float OFF[4] = { 0.018f, 0.006f, -0.006f, -0.017f }, LEN[4] = { 0.066f, 0.074f, 0.069f, 0.055f };
	float curl = 0.22f + 0.08f * fsin(m->t * 0.8f + s);
	V3 knuckle = v3madd(wrist, A, 0.066f);
	for (int k = 0; k < 4; k++) {
		V3 fp[5];
		float fr[5] = { 0.0068f, 0.0064f, 0.0058f, 0.0050f, 0.0020f };
		V3 d = A;
		fp[0] = v3madd(knuckle, W, OFF[k]);
		for (int j = 1; j < 5; j++) {
			d = v3norm(v3rot(d, W, -curl * (j < 4 ? 1.0f : 0.5f) * (0.8f + 0.1f * k)));
			fp[j] = v3madd(fp[j - 1], d, LEN[k] * (j == 1 ? 0.42f : j == 2 ? 0.3f : j == 3 ? 0.22f : 0.06f));
		}
		r3_tube(f, mat, fp, fr, 5, P, 4, skin, fin);
	}
	// thumb
	{
		V3 tp[4];
		float tr[4] = { 0.0095f, 0.0085f, 0.0070f, 0.0025f };
		V3 d = v3norm(v3add(v3add(v3mul(A, 0.6f), v3mul(W, 0.65f)), v3mul(P, 0.25f)));
		tp[0] = v3madd(v3madd(wrist, A, 0.02f), W, 0.02f);
		for (int j = 1; j < 4; j++) {
			d = v3norm(v3rot(d, A, 0.15f * s));
			tp[j] = v3madd(tp[j - 1], d, j == 3 ? 0.008f : 0.024f);
		}
		r3_tube(f, mat, tp, tr, 4, P, 4, skin, fin);
	}
}

static void draw_arms(const Mermaid* m, Frame3D* f)
{
	const Look* l = m->look;
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	int fin = l->finish[FT_SKIN];
	float t = m->t, k = m->tilt;
	float shoulderX = torso_halfwidth(l->figure, 0.452f) - 0.006f;
	for (int s = -1; s <= 1; s += 2) {
		float a1 = (0.32f + 0.06f * fsin(t * 1.1f + s)) * (1 - k) + 0.12f * k;
		float f1 = (0.16f + 0.08f * fsin(t * 0.9f + s * 0.5f)) * (1 - k) - 0.12f * k;
		float e = (0.6f + 0.18f * fsin(t * 1.3f + s)) * (1 - k) + 0.12f * k;
		V3 sh = v3(s * shoulderX, 0.452f, -0.005f);
		V3 d1 = v3norm(v3(s * sinf(a1), -cosf(a1) * cosf(f1), sinf(f1)));
		V3 el = v3madd(sh, d1, 0.25f);
		V3 d2 = v3norm(v3add(v3mul(d1, cosf(e)), v3mul(v3(0, 0, 1), sinf(e))));
		V3 wr = v3madd(el, d2, 0.215f);
		V3 d3 = v3norm(v3add(d2, v3(s * 0.08f, -0.2f, 0.02f)));
		V3 lp[10] = { v3madd(sh, d1, -0.04f), v3madd(sh, d1, -0.022f), v3madd(sh, d1, 0.0f), v3madd(sh, d1, 0.05f),
		              v3madd(sh, d1, 0.13f), el, v3madd(el, d2, 0.06f), v3madd(el, d2, 0.12f), v3madd(el, d2, 0.18f), wr };
		float rr[10] = { 0.006f, 0.032f, 0.041f, 0.040f, 0.033f, 0.027f, 0.028f, 0.025f, 0.021f, 0.0175f };
		V3 pts[10];
		for (int i = 0; i < 10; i++) pts[i] = mermaid_local(m, lp[i]);
		// smooth arm with 12 sides
		{
			enum { SIDES = 9 };
			V3 axis[10];
			V3 ref = m->body.z;
			for (int i = 0; i < 10; i++) {
				V3 T = v3norm(v3sub(pts[i < 9 ? i + 1 : i], pts[i > 0 ? i - 1 : i]));
				V3 X = v3norm(v3madd(ref, T, -v3dot(ref, T)));
				V3 Z = v3cross(T, X);
				axis[i] = pts[i];
				for (int q = 0; q <= SIDES; q++) {
					float a = TAU_F * q / SIDES;
					GP[i * (SIDES + 1) + q] = v3add(pts[i], v3add(v3mul(X, cosf(a) * rr[i]), v3mul(Z, sinf(a) * rr[i] * 0.92f)));
				}
			}
			grid_normals(10, SIDES + 1, true, axis);
			for (int i = 0; i < 10 * (SIDES + 1); i++) GV[i] = r3_lit(f, GP[i], GN[i], 0, 0, l->skin, 1, false, fin);
			emit_grid(f, mat, 10, SIDES + 1);
		}
		draw_hand(m, f, mat, mermaid_local(m, wr), bdir(&m->body, d3), (float)s, l->skin, fin);
	}
}

static void draw_tail(const Mermaid* m, Frame3D* f)
{
	enum { SUB = 2, SIDES = 16, COLS = SIDES + 1 };
	const Look* l = m->look;
	int fin = l->finish[FT_TAIL];
	int mat = r3_mat(f, TEX_PART(m->twin, PART_TAIL), MODE_OVERLAY, PASS_OPAQUE, l->tail);
	const FigureDef* fg = figdef(m);
	float wk = 0.85f + s01(l->tailWidth) * 0.35f;
	int n = m->tail.n;
	V3 pts[40];
	int np = 0;
	for (int i = 0; i + 1 < n; i++) {
		V3 a = m->tail.p[i > 0 ? i - 1 : 0], b = m->tail.p[i], c = m->tail.p[i + 1], d = m->tail.p[i + 2 < n ? i + 2 : n - 1];
		if (i == 0) a = v3madd(b, m->body.y, 0.08f);
		for (int s = 0; s < SUB; s++) pts[np++] = catmull(a, b, c, d, (float)s / SUB);
	}
	pts[np++] = m->tail.p[n - 1];
	V3 X = m->body.x;
	float total = 0, acc = 0;
	for (int i = 1; i < np; i++) total += v3dist(pts[i], pts[i - 1]);
	V3 axis[40];
	static float us[40 * COLS];
	for (int i = 0; i < np; i++) {
		if (i > 0) acc += v3dist(pts[i], pts[i - 1]);
		float u = acc / total;
		V3 T = i == 0 ? v3mul(m->body.y, -1) : v3norm(v3sub(pts[i < np - 1 ? i + 1 : i], pts[i - 1]));
		X = v3norm(v3madd(X, T, -v3dot(X, T)));
		V3 Z = v3cross(T, X);
		float hw, hd;
		tail_profile(u, &hw, &hd);
		float k = fg->hip + (wk - fg->hip) * smoothstepf(0.0f, 0.25f, u);
		axis[i] = pts[i];
		for (int s = 0; s < COLS; s++) {
			float a = TAU_F * s / SIDES;
			float ca = cosf(a), sa = sinf(a);
			GP[i * COLS + s] = v3add(pts[i], v3add(v3mul(X, ca * hw * k), v3mul(Z, sa * hd * k)));
			us[i * COLS + s] = u;
		}
	}
	grid_normals(np, COLS, true, axis);
	for (int i = 0; i < np; i++)
		for (int s = 0; s < COLS; s++) {
			float hw, hd, u = us[i * COLS + s];
			tail_profile(u, &hw, &hd);
			int id = i * COLS + s;
			GV[id] = r3_lit_overlay(f, GP[id], GN[id], 0.5f + cosf(TAU_F * s / SIDES) * hw / (2 * TAIL_TEX_HALFW), u, 1, fin, fin);
		}
	emit_grid(f, mat, np, COLS);

	if (fin == FINISH_GLITTER) { // twinkling sparkles on the scales
		int sm = r3_mat(f, TEX_SPARK, MODE_MODULATE, PASS_BLEND, 0);
		for (int k = 0; k < 30; k++) {
			uint32_t h = (uint32_t)(k * 2654435761u + m->twin * 97u);
			int i = 1 + (int)((h >> 8) % (uint32_t)(np - 2)), s = (int)((h >> 16) % SIDES);
			V3 p = GP[i * COLS + s], nn = GN[i * COLS + s];
			float facing = v3dot(nn, v3norm(v3sub(f->cam.eye, p)));
			float tw = fsin(m->t * (2.0f + (h & 7) * 0.4f) + (h & 255));
			float a = clampf(facing * 2 - 0.3f, 0, 1) * clampf(tw * 1.5f - 0.5f, 0, 1);
			if (a > 0.02f) r3_billboard(f, sm, v3madd(p, nn, 0.004f), 0.011f + 0.008f * a, col_alpha((h & 1) ? HEXC(0xFFFFFF) : HEXC(0xFFE9A0), a));
		}
	}
}

static void draw_cloth(const Mermaid* m, Frame3D* f, int mat, const V3* P, int nu, int nv, float u0, float u1, float v0, float v1,
                       bool mirrorU, int fin, float alpha)
{
	for (int j = 0; j < nv; j++)
		for (int i = 0; i < nu; i++) GP[j * nu + i] = P[j * nu + i];
	for (int j = 0; j < nv; j++)
		for (int i = 0; i < nu; i++) {
			int i0 = i > 0 ? i - 1 : i, i1 = i < nu - 1 ? i + 1 : i, j0 = j > 0 ? j - 1 : j, j1 = j < nv - 1 ? j + 1 : j;
			V3 n = v3norm(v3cross(v3sub(GP[j * nu + i1], GP[j * nu + i0]), v3sub(GP[j1 * nu + i], GP[j0 * nu + i])));
			float u = (float)i / (nu - 1), v = (float)j / (nv - 1);
			float tu = u0 + (u1 - u0) * u;
			if (mirrorU) tu = u0 + (u1 - u0) * u; // same texels; geometry is mirrored instead
			GV[j * nu + i] = r3_lit(f, GP[j * nu + i], n, tu, v0 + (v1 - v0) * v, HEXC(0xFFFFFF), alpha, true, fin);
		}
	emit_grid(f, mat, nv, nu);
	(void)m;
}

static void draw_fins(const Mermaid* m, Frame3D* f)
{
	const Look* l = m->look;
	int fin = l->finish[FT_FINS];
	int mat = r3_mat(f, TEX_PART(m->twin, PART_FIN), MODE_MODULATE, PASS_BLEND, 0);
	draw_cloth(m, f, mat, m->finP, FIN_N, FIN_N, 0, 1, 0, 1, false, fin, 0.95f);
	if (l->frills != FRILLS_OFF)
		for (int s = 0; s < 2; s++) draw_cloth(m, f, mat, m->frP[s], FR_N, FR_N, 0.5f, 0.98f, 0.06f, 0.9f, s == 1, fin, 0.9f);
	if (fin == FINISH_GLITTER) {
		const Texture* t = &g_tex[TEX_PART(m->twin, PART_FIN)];
		int sm = r3_mat(f, TEX_SPARK, MODE_MODULATE, PASS_BLEND, 0);
		for (int k = 0; k < 18; k++) {
			uint32_t h = (uint32_t)(k * 2246822519u + 7u);
			float u = ((h >> 4) & 255) / 255.0f, v = ((h >> 12) & 255) / 255.0f;
			Col tc = t->px[(int)(v * (t->h - 1)) * t->w + (int)(u * (t->w - 1))];
			if ((tc >> 24) < 80) continue;
			int i = (int)(u * (FIN_N - 1) + 0.5f), j = (int)(v * (FIN_N - 1) + 0.5f);
			float tw = fsin(m->t * (2.0f + (h & 7) * 0.4f) + (h & 255));
			float a = clampf(tw * 1.5f - 0.5f, 0, 1);
			if (a > 0.02f) r3_billboard(f, sm, m->finP[j * FIN_N + i], 0.012f * (0.6f + a), col_alpha(HEXC(0xFFFFFF), a));
		}
	}
}

static void draw_hair(const Mermaid* m, Frame3D* f)
{
	const Look* l = m->look;
	bool painted = l->design == DESIGN_PAINTED;
	int tex = painted ? TEX_PART(m->twin, PART_LOCK) : TEX_HAIR_SILK + l->design;
	int mat = r3_mat(f, tex, MODE_MODULATE, PASS_CUTOUT, 0);
	int fin = hair_finish(l);
	Col root = l->hairColor, tip = l->hairTip;
	V3 toCamAll = v3mul(f->cam.fwd, -1);
	for (int i = 0; i < m->ncards; i++) {
		const CardDef* cd = &m->cards[i];
		const Chain* c = &m->hair[i];
		V3 wprev = m->body.x;
		int cols = cd->cols == 1 ? 2 : 3;
		for (int k = 0; k < c->n; k++) {
			float u = (float)k / (c->n - 1);
			V3 p = c->p[k];
			V3 d = v3norm(v3sub(c->p[k < c->n - 1 ? k + 1 : k], c->p[k > 0 ? k - 1 : k]));
			V3 headN = v3norm(v3sub(p, m->headC));
			V3 rel = v3sub(p, m->pos);
			V3 spine = v3madd(rel, m->body.y, -v3dot(rel, m->body.y));
			spine = v3len(spine) > 0.02f ? v3norm(spine) : headN;
			float below = smoothstepf(-0.05f, -0.2f, v3dot(v3sub(p, m->headC), m->body.y));
			V3 ref = v3add(v3mul(v3norm(v3lerp(headN, spine, below)), 0.6f), v3mul(toCamAll, 0.4f));
			V3 w = v3cross(d, ref);
			w = v3len(w) > 1e-5f ? v3norm(w) : wprev;
			if (v3dot(w, wprev) < 0) w = v3mul(w, -1);
			wprev = w;
			if (cd->twist != 0) w = v3rot(w, d, cd->twist * u);
			V3 nrm = v3norm(v3cross(w, d));
			if (v3dot(nrm, ref) < 0) nrm = v3mul(nrm, -1);
			float rootK = cd->fringe ? 0.85f : 0.5f;
			float hw = cd->width * 0.5f * (rootK + (1 - rootK) * smoothstepf(0, 0.14f, u)) * (1.0f - 0.4f * powf(u, 1.6f));
			Col alb = painted ? HEXC(0xFFFFFF) : col_lerp(root, tip, powf(u, 1.3f));
			alb = col_scale(alb, cd->shade * (0.72f + 0.28f * clampf(k / 2.0f, 0, 1)));
			float tv = cd->vOff + u * (1.0f - cd->vOff);
			float uL = cd->flipU ? 1.0f : 0.0f, uR = 1.0f - uL;
			Vtx* row = &GV[k * 3];
			Vtx mid = r3_lit(f, cols == 2 ? p : v3madd(p, nrm, hw * 0.32f), nrm, 0.5f, tv, alb, 1, true, fin);
			Vtx side = mid;
			side.c = (col_scale(mid.c, 0.8f) & 0x00FFFFFFu) | (mid.c & 0xFF000000u);
			side.s *= 0.5f;
			V3 pl = v3madd(p, w, -hw), pr = v3madd(p, w, hw);
			row[0] = side; row[0].x = pl.x; row[0].y = pl.y; row[0].z = pl.z; row[0].u = uL;
			if (cols == 2) {
				row[1] = side; row[1].x = pr.x; row[1].y = pr.y; row[1].z = pr.z; row[1].u = uR;
			} else {
				row[1] = mid;
				row[2] = side; row[2].x = pr.x; row[2].y = pr.y; row[2].z = pr.z; row[2].u = uR;
			}
		}
		for (int k = 0; k + 1 < c->n; k++)
			for (int q = 0; q + 1 < cols; q++) {
				Vtx* a = &GV[k * 3 + q];
				Vtx* b = &GV[(k + 1) * 3 + q];
				r3_quad(f, mat, a[0], a[1], b[1], b[0]);
			}
	}
	if (l->back == BACK_BUN) { // wrapped bun
		enum { A = 8, O = 14 };
		V3 c = head_local(m, head_shape_pt(headdef(m), 58 * DEG, PI_F, 1.18f));
		int sm = r3_mat(f, TEX_SCALP, MODE_MODULATE, PASS_OPAQUE, 0);
		V3 axis[A + 1];
		for (int a = 0; a <= A; a++) {
			float lat = -PI_F * 0.5f + PI_F * a / A;
			axis[a] = c;
			for (int o = 0; o < O; o++) {
				float lon = TAU_F * o / (O - 1);
				V3 dl = v3(cosf(lat) * sinf(lon), sinf(lat), cosf(lat) * cosf(lon));
				GP[a * O + o] = v3madd(c, bdir(&m->head, dl), 0.055f * (1 + 0.06f * sinf(lon * 3 + lat * 4)));
			}
		}
		grid_normals(A + 1, O, true, axis);
		for (int i = 0; i < (A + 1) * O; i++) {
			int a = i / O, o = i % O;
			GV[i] = r3_lit(f, GP[i], GN[i], o / 13.0f * 3 + a * 0.35f, a / 8.0f, l->hairColor, 1, false, fin);
		}
		emit_grid(f, sm, A + 1, O);
	}
	if (m->hasBraid) { // three strands plaited around the braid's axis
		const Chain* b = &m->braid;
		for (int s = 0; s < 3; s++) {
			V3 pts[24];
			float rr[24];
			int np = 0;
			for (int k = 0; k + 1 < b->n && np < 22; k++)
				for (int q = 0; q < 2; q++) {
					float t = k + q * 0.5f, u = t / (b->n - 1);
					V3 c = v3lerp(b->p[k], b->p[k + 1], q * 0.5f);
					V3 d = v3norm(v3sub(b->p[k + 1], b->p[k]));
					V3 x = v3norm(v3cross(d, m->body.z));
					V3 y = v3cross(d, x);
					float a = t * 1.9f + s * TAU_F / 3.0f;
					float r = 0.012f * (1 - 0.35f * u);
					pts[np] = v3add(c, v3add(v3mul(x, cosf(a) * r), v3mul(y, sinf(a) * r * 0.6f)));
					rr[np++] = 0.013f * (1 - 0.4f * u);
				}
			pts[np] = b->p[b->n - 1];
			rr[np++] = 0.004f;
			int bm = r3_mat(f, TEX_SCALP, MODE_MODULATE, PASS_OPAQUE, 0);
			r3_tube(f, bm, pts, rr, np, m->body.x, 7, col_lerp(root, tip, 0.3f + 0.2f * s), fin);
		}
		int pm = r3_mat(f, TEX_PEARL, MODE_MODULATE, PASS_CUTOUT, 0);
		r3_billboard(f, pm, b->p[b->n - 2], 0.016f, r3_shade(f, b->p[b->n - 2], m->body.z, l->crownCol, 1, true));
	}
}

static void draw_crown(const Mermaid* m, Frame3D* f)
{
	const Look* l = m->look;
	const HeadDef* h = headdef(m);
	Col metal = l->crownCol;
	int fin = l->finish[FT_CROWN];
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	int pm = r3_mat(f, TEX_PEARL, MODE_MODULATE, PASS_CUTOUT, 0);
	if (l->crown == CROWN_TIARA) {
		enum { N = 11 };
		Vtx lo[N], hi[N];
		for (int i = 0; i < N; i++) {
			float lon = (-75 + 150.0f * i / (N - 1)) * DEG;
			V3 n = bdir(&m->head, v3norm(head_shape_pt(h, 50 * DEG, lon, 1.0f)));
			lo[i] = r3_lit(f, head_local(m, head_shape_pt(h, 46 * DEG, lon, 1.08f)), n, 0, 0, metal, 1, true, fin);
			hi[i] = r3_lit(f, head_local(m, head_shape_pt(h, 54 * DEG, lon, 1.08f)), n, 0, 0, metal, 1, true, fin);
		}
		for (int i = 0; i + 1 < N; i++) r3_quad(f, mat, lo[i], lo[i + 1], hi[i + 1], hi[i]);
		static const float H[5] = { 0.016f, 0.026f, 0.042f, 0.026f, 0.016f };
		for (int s = 0; s < 5; s++) {
			float lon = (-50 + 25.0f * s) * DEG;
			V3 b0 = head_local(m, head_shape_pt(h, 53 * DEG, lon - 7 * DEG, 1.08f));
			V3 b1 = head_local(m, head_shape_pt(h, 53 * DEG, lon + 7 * DEG, 1.08f));
			V3 up = bdir(&m->head, v3norm(v3add(v3norm(head_shape_pt(h, 60 * DEG, lon, 1.0f)), v3(0, 0.6f, 0))));
			V3 tp = v3madd(head_local(m, head_shape_pt(h, 53 * DEG, lon, 1.08f)), up, H[s]);
			V3 n = bdir(&m->head, v3norm(head_shape_pt(h, 30 * DEG, lon, 1.0f)));
			r3_tri(f, mat, r3_lit(f, b0, n, 0, 0, metal, 1, true, fin), r3_lit(f, b1, n, 0, 0, metal, 1, true, fin),
			       r3_lit(f, tp, n, 0, 0, col_lerp(metal, HEXC(0xFFFFFF), 0.4f), 1, true, fin));
		}
		V3 g = head_local(m, head_shape_pt(h, 55 * DEG, 0, 1.13f));
		r3_billboard(f, pm, g, 0.012f, r3_shade(f, g, m->head.z, HEXC(0xFF6E9A), 1, true));
	} else if (l->crown == CROWN_PEARLS) {
		for (int i = 0; i < 11; i++) {
			float lon = (-100 + 20.0f * i) * DEG;
			V3 p = head_local(m, head_shape_pt(h, 50 * DEG, lon, 1.1f));
			r3_billboard(f, pm, p, i == 5 ? 0.013f : 0.0095f, r3_shade(f, p, m->head.z, metal, 1, true));
		}
	} else if (l->crown == CROWN_STAR) {
		V3 c = head_local(m, head_shape_pt(h, 35 * DEG, 70 * DEG, 1.1f));
		V3 n = bdir(&m->head, v3norm(head_shape_pt(h, 35 * DEG, 70 * DEG, 1.0f)));
		V3 a = v3norm(v3cross(n, m->head.y)), b = v3cross(n, a);
		Vtx cc = r3_lit(f, v3madd(c, n, 0.006f), n, 0, 0, col_lerp(metal, HEXC(0xFFFFFF), 0.3f), 1, true, fin);
		for (int i = 0; i < 10; i++) {
			float a0 = TAU_F * i / 10 + 0.3f, a1 = TAU_F * (i + 1) / 10 + 0.3f;
			float r0 = (i & 1) ? 0.014f : 0.036f, r1 = (i & 1) ? 0.036f : 0.014f;
			V3 p0 = v3add(c, v3add(v3mul(a, cosf(a0) * r0), v3mul(b, sinf(a0) * r0)));
			V3 p1 = v3add(c, v3add(v3mul(a, cosf(a1) * r1), v3mul(b, sinf(a1) * r1)));
			r3_tri(f, mat, cc, r3_lit(f, p0, n, 0, 0, metal, 1, true, fin), r3_lit(f, p1, n, 0, 0, metal, 1, true, fin));
		}
	}
	// hair ties
	if (l->back == BACK_PONY || l->back == BACK_PIGTAILS) {
		for (int s = -1; s <= 1; s += 2) {
			if (l->back == BACK_PONY && s > 0) break;
			float lon = l->back == BACK_PONY ? PI_F : s * 100 * DEG;
			float lat = (l->back == BACK_PONY ? 40 : 36) * DEG;
			V3 p = head_local(m, head_shape_pt(h, lat, lon, 1.13f));
			r3_billboard(f, pm, p, 0.017f, r3_shade(f, p, m->head.z, metal, 1, true));
		}
	}
}

void mermaid_draw(const Mermaid* m, Frame3D* f)
{
	float knee = f->light.knee;
	if (m->hidden) return;
	// off screen: don't pose, skin or light her at all
	if (!r3_visible(f, m->pos, 2.3f * (m->scale > 0 ? m->scale : 1))) return;
	f->light.knee = 0.8f; // soft highlights keep skin from burning out
	if (custom_uses(m)) {
		custom_draw(m, f);
		f->light.knee = knee;
		return;
	}
#ifdef TT_COUNT
#define CNT(x) do { int n0 = f->ntri; x(m, f); printf("%s %d\n", #x, f->ntri - n0); } while (0)
#else
#define CNT(x) x(m, f)
#endif
	CNT(draw_tail);
	CNT(draw_fins);
	CNT(draw_torso);
	CNT(draw_shells);
	CNT(draw_arms);
	CNT(draw_head);
	CNT(draw_ears);
	CNT(draw_scalp);
	CNT(draw_hair);
	CNT(draw_crown);
#undef CNT
	f->light.knee = knee;
}

static void shift_chain(Chain* c, V3 d)
{
	for (int i = 0; i < c->n; i++) { c->p[i] = v3add(c->p[i], d); c->o[i] = v3add(c->o[i], d); }
}

void mermaid_set_models(Mermaid* m, int sea, int land)
{
	m->modelSea = (int8_t)sea;
	m->modelLand = (int8_t)land;
	m->key = 0; // re-measures her tail and rebuilds her hair next update
	m->chairInit = false;
}

void mermaid_teleport(Mermaid* m, V3 pos, float yaw)
{
	V3 d = v3sub(pos, m->pos);
	m->pos = pos;
	m->vel = v3(0, 0, 0);
	shift_chain(&m->tail, d);
	for (int i = 0; i < m->ncards; i++) shift_chain(&m->hair[i], d);
	shift_chain(&m->braid, d);
	for (int k = 0; k < 8; k++) shift_chain(&m->chair[k], d);
	for (int i = 0; i < FIN_N * FIN_N; i++) { m->finP[i] = v3add(m->finP[i], d); m->finO[i] = v3add(m->finO[i], d); }
	for (int s = 0; s < 2; s++)
		for (int i = 0; i < FR_N * FR_N; i++) { m->frP[s][i] = v3add(m->frP[s][i], d); m->frO[s][i] = v3add(m->frO[s][i], d); }
	m->tipP = v3add(m->tipP, d);
	m->headC = v3add(m->headC, d);
	m->yaw = yaw;
	m->pitch = 0;
}
