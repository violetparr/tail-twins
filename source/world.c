// world.c - the twins' grotto: sea dome, sand, rock walls, a giant clam vanity,
// coral, kelp, light shafts, bubbles and plankton.
#include "game.h"
#include "tex.h"

#define FLOOR_Y (-1.45f)

void world_lighting(Lighting* L, float time)
{
	L->sunDir = v3norm(v3(0.25f, -1.0f, -0.35f));
	L->ambR = 0.64f; L->ambG = 0.68f; L->ambB = 0.74f;
	L->sunR = 0.78f; L->sunG = 0.72f; L->sunB = 0.62f;
	L->fogR = 0.08f; L->fogG = 0.33f; L->fogB = 0.45f;
	L->fogDensity = 0.075f;
	L->time = time;
	L->knee = 0; // the grotto may glow; mermaids set their own
	L->dry = false;
}

static float floor_h(float x, float z) { return FLOOR_Y + 0.05f * fsin(x * 1.3f) * fcos(z * 1.1f) + 0.03f * fsin(x * 3.1f + z * 2.3f); }

void world_init(Game* g)
{
	for (int i = 0; i < NUM_KELP; i++) {
		float a = TAU_F * i / NUM_KELP + 0.4f;
		float r = 3.0f + (i % 3) * 0.6f;
		V3 base = v3(sinf(a) * r, FLOOR_Y, cosf(a) * r);
		chain_init(&g->kelp[i], base, v3(0, 1, 0), 10, 0.28f + (i % 2) * 0.07f);
	}
	for (int i = 0; i < MAX_MOTES; i++)
		g->motes[i] = v3((rng_float(&g->rng) - 0.5f) * 7, FLOOR_Y + rng_float(&g->rng) * 3.5f, (rng_float(&g->rng) - 0.5f) * 7);
	g->nbubbles = 0;
}

void world_bubbles(Game* g, V3 at, int count, float spread)
{
	for (int i = 0; i < count && g->nbubbles < MAX_BUBBLES; i++) {
		Bubble* b = &g->bubbles[g->nbubbles++];
		b->p = v3add(at, v3((rng_float(&g->rng) - 0.5f) * spread, (rng_float(&g->rng) - 0.5f) * spread, (rng_float(&g->rng) - 0.5f) * spread));
		b->r = 0.012f + rng_float(&g->rng) * 0.03f;
		b->vy = 0.25f + rng_float(&g->rng) * 0.3f + b->r * 4;
		b->wob = rng_float(&g->rng) * TAU_F;
	}
}

void world_update(Game* g, float dt)
{
	float t = g->time;
	for (int i = 0; i < NUM_KELP && !g->swimMode; i++) {
		Chain* c = &g->kelp[i];
		V3 rest[CHAIN_MAX];
		float stiff[CHAIN_MAX];
		rest[0] = c->p[0];
		for (int k = 1; k < c->n; k++) {
			rest[k] = v3madd(rest[k - 1], v3(0, 1, 0), c->len[k]);
			stiff[k] = 0.02f;
		}
		ChainParams p = { rest, stiff, v3(0, 1.5f, 0), water_current, 1.2f, t, 0.05f, NULL, 0, NULL, 1, v3(0, 0, 0), 0, 0, 0, 0 };
		chain_step(c, c->p[0], &p, dt);
	}
	g->bubbleT -= dt;
	if (g->bubbleT <= 0 && !g->swimMode) {
		static const float VX[4] = { -1.6f, 1.9f, -2.6f, 0.0f }, VZ[4] = { -0.9f, -0.5f, 1.4f, -1.55f };
		int k = (int)(rng_next(&g->rng) % 4);
		world_bubbles(g, v3(VX[k], FLOOR_Y + 0.05f, VZ[k]), 1 + (int)(rng_next(&g->rng) % 3), 0.08f);
		g->bubbleT = 0.3f + rng_float(&g->rng) * 0.5f;
	}
	for (int i = 0; i < g->nbubbles; i++) {
		Bubble* b = &g->bubbles[i];
		b->wob += dt * 4;
		b->p.y += b->vy * dt;
		b->p.x += fsin(b->wob) * 0.12f * dt;
		if (b->p.y > (g->swimMode ? OCEAN_SURFACE : 3.2f)) { *b = g->bubbles[--g->nbubbles]; i--; }
	}
	for (int i = 0; i < MAX_MOTES; i++) {
		V3* p = &g->motes[i];
		*p = v3madd(*p, water_current(*p, t), dt * 0.08f);
		p->y += 0.02f * dt;
		if (g->swimMode) {
			// plankton fills a box that travels with the camera
			V3 c = g->camEye;
			if (p->x < c.x - 5) p->x += 10; else if (p->x > c.x + 5) p->x -= 10;
			if (p->z < c.z - 5) p->z += 10; else if (p->z > c.z + 5) p->z -= 10;
			if (p->y < c.y - 3) p->y += 6; else if (p->y > c.y + 3) p->y -= 6;
		} else if (p->y > 2.5f) p->y = FLOOR_Y;
	}
}

static void draw_dome(Frame3D* f)
{
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	enum { LON = 14, LAT = 7 };
	static V3 P[(LAT + 1) * (LON + 1)];
	static Col C[(LAT + 1) * (LON + 1)];
	for (int a = 0; a <= LAT; a++) {
		float lat = (-30.0f + 120.0f * a / LAT) * PI_F / 180.0f;
		float k = clampf((float)a / LAT, 0, 1);
		Col c = col_lerp(RGBA(18, 77, 107, 255), RGBA(150, 225, 240, 255), powf(k, 1.6f));
		for (int o = 0; o <= LON; o++) {
			float lon = TAU_F * o / LON;
			P[a * (LON + 1) + o] = v3add(f->cam.eye, v3(sinf(lon) * cosf(lat) * 16, sinf(lat) * 16, cosf(lon) * cosf(lat) * 16));
			C[a * (LON + 1) + o] = c;
		}
	}
	for (int a = 0; a < LAT; a++)
		for (int o = 0; o < LON; o++) {
			int i = a * (LON + 1) + o;
			r3_quad(f, mat, vtx(P[i], 0, 0, C[i]), vtx(P[i + 1], 0, 0, C[i + 1]), vtx(P[i + LON + 2], 0, 0, C[i + LON + 2]),
			        vtx(P[i + LON + 1], 0, 0, C[i + LON + 1]));
		}
}

static void draw_floor(Frame3D* f)
{
	int mat = r3_mat(f, TEX_SAND, MODE_MODULATE, PASS_OPAQUE, 0);
	enum { R = 8, S = 20 };
	static V3 P[(R + 1) * (S + 1)];
	static Col C[(R + 1) * (S + 1)];
	static float U[(R + 1) * (S + 1)], V[(R + 1) * (S + 1)];
	for (int r = 0; r <= R; r++)
		for (int s = 0; s <= S; s++) {
			float rad = 7.0f * powf((float)r / R, 1.3f), a = TAU_F * s / S;
			float x = sinf(a) * rad, z = cosf(a) * rad;
			int i = r * (S + 1) + s;
			P[i] = v3(x, floor_h(x, z), z);
			U[i] = x * 1.3f; V[i] = z * 1.3f;
			C[i] = r3_shade(f, P[i], v3(0, 1, 0), HEXC(0xC8C0A0), 1, false);
		}
	for (int r = 0; r < R; r++)
		for (int s = 0; s < S; s++) {
			int i = r * (S + 1) + s, j = i + S + 1;
			r3_quad(f, mat, vtx(P[i], U[i], V[i], C[i]), vtx(P[i + 1], U[i + 1], V[i + 1], C[i + 1]),
			        vtx(P[j + 1], U[j + 1], V[j + 1], C[j + 1]), vtx(P[j], U[j], V[j], C[j]));
		}
}

static void draw_walls(Frame3D* f)
{
	int mat = r3_mat(f, TEX_SAND, MODE_MODULATE, PASS_OPAQUE, 0);
	enum { S = 24, R = 5 };
	static V3 P[(R + 1) * (S + 1)];
	static Col C[(R + 1) * (S + 1)];
	for (int r = 0; r <= R; r++) {
		float t = (float)r / R;
		float y = FLOOR_Y - 0.2f + t * 5.0f;
		for (int s = 0; s <= S; s++) {
			float a = TAU_F * s / S;
			float rad = 5.9f + 0.5f * sinf(3 * a) + 0.3f * sinf(7 * a + 1) + 0.25f * sinf(a * 5 + t * 6) - t * t * 1.4f;
			int i = r * (S + 1) + s;
			P[i] = v3(sinf(a) * rad, y, cosf(a) * rad);
			V3 n = v3norm(v3(-sinf(a), 0.3f + t * 0.8f, -cosf(a)));
			C[i] = r3_shade(f, P[i], n, HEXC(0x52707A), 1, false);
		}
	}
	for (int r = 0; r < R; r++)
		for (int s = 0; s < S; s++) {
			int i = r * (S + 1) + s, j = i + S + 1;
			r3_quad(f, mat, vtx(P[i], s * 0.5f, r * 0.7f, C[i]), vtx(P[i + 1], (s + 1) * 0.5f, r * 0.7f, C[i + 1]),
			        vtx(P[j + 1], (s + 1) * 0.5f, (r + 1) * 0.7f, C[j + 1]), vtx(P[j], s * 0.5f, (r + 1) * 0.7f, C[j]));
		}
}

static void draw_clam(Frame3D* f, float t)
{
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	V3 hinge = v3(0, FLOOR_Y + 0.05f, -2.4f);
	Col shell = HEXC(0xF2C6D6), inner = HEXC(0xFBE8F0);
	for (int half = 0; half < 2; half++) {
		// top half stands up behind her like a vanity mirror; bottom lies on the sand
		float open = half ? 1.25f : 0.05f;
		enum { RIBS = 10, RINGS = 4 };
		V3 P[(RINGS + 1) * (RIBS + 1)];
		Col C[(RINGS + 1) * (RIBS + 1)];
		for (int r = 0; r <= RINGS; r++)
			for (int s = 0; s <= RIBS; s++) {
				float a = -1.25f + 2.5f * s / RIBS;
				float rad = 1.4f * r / RINGS * (1.0f + 0.05f * cosf(s * PI_F));
				float bow = 0.12f * sinf(PI_F * r / RINGS) + ((s & 1) ? 0.03f : 0) * r / RINGS;
				V3 l = v3(sinf(a) * rad, bow, cosf(a) * rad);
				V3 w = v3(l.x, l.z * sinf(open) + l.y * cosf(open), l.z * cosf(open) - l.y * sinf(open));
				P[r * (RIBS + 1) + s] = v3add(hinge, w);
				V3 n = v3norm(v3(0, cosf(open), -sinf(open)));
				if (half) n = v3mul(n, -1);
				C[r * (RIBS + 1) + s] = r3_shade(f, P[r * (RIBS + 1) + s], n, (s & 1) ? shell : inner, 1, true);
			}
		for (int r = 0; r < RINGS; r++)
			for (int s = 0; s < RIBS; s++) {
				int i = r * (RIBS + 1) + s, j = i + RIBS + 1;
				r3_quad(f, mat, vtx(P[i], 0, 0, C[i]), vtx(P[i + 1], 0, 0, C[i + 1]), vtx(P[j + 1], 0, 0, C[j + 1]), vtx(P[j], 0, 0, C[j]));
			}
	}
	int glow = r3_mat(f, TEX_GLOW, MODE_MODULATE, PASS_BLEND, 0);
	int pearl = r3_mat(f, TEX_PEARL, MODE_MODULATE, PASS_CUTOUT, 0);
	V3 pp = v3add(hinge, v3(0, 0.14f, 0.55f));
	float pulse = 0.7f + 0.3f * fsin(t * 2.0f);
	r3_billboard(f, glow, pp, 0.45f, col_alpha(HEXC(0xFFF0F8), 0.5f * pulse));
	r3_billboard(f, pearl, pp, 0.11f, HEXC(0xFFF8FC));
}

static void draw_coral(Frame3D* f, float t)
{
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	static const float CX[4] = { -1.7f, 1.8f, -2.5f, 2.6f }, CZ[4] = { -0.9f, -0.6f, 1.2f, 1.0f };
	static const uint32_t CC[4] = { 0xF07890, 0xF0A050, 0xC070E0, 0x60D0C0 };
	for (int k = 0; k < 4; k++) {
		V3 base = v3(CX[k], floor_h(CX[k], CZ[k]) - 0.02f, CZ[k]);
		for (int b = 0; b < 4; b++) {
			float a = b * 1.7f + k;
			float lean = 0.35f + 0.1f * b;
			V3 pts[4];
			float r[4] = { 0.035f, 0.03f, 0.022f, 0.012f };
			for (int i = 0; i < 4; i++) {
				float h = 0.14f * i * (1.0f + 0.15f * b);
				float sw = fsin(t * 1.1f + k + b) * 0.02f * i;
				pts[i] = v3add(base, v3(sinf(a) * lean * h + sw, h * 1.6f, cosf(a) * lean * h));
			}
			r3_tube(f, mat, pts, r, 4, v3(1, 0, 0), 5, HEXC(CC[k]), FINISH_SATIN);
		}
	}
}

static void draw_kelp(Game* g, Frame3D* f)
{
	int mat = r3_mat(f, TEX_HAIR_WAVES, MODE_MODULATE, PASS_CUTOUT, 0);
	for (int i = 0; i < NUM_KELP; i++) {
		Chain* c = &g->kelp[i];
		for (int k = 0; k + 1 < c->n; k++) {
			V3 a = c->p[k], b = c->p[k + 1];
			V3 d = v3norm(v3sub(b, a));
			V3 w = v3mul(v3norm(v3cross(d, f->cam.fwd)), 0.09f);
			float u0 = (float)k / (c->n - 1), u1 = (float)(k + 1) / (c->n - 1);
			Col c0 = r3_shade(f, a, v3mul(f->cam.fwd, -1), col_lerp(HEXC(0x2E7A40), HEXC(0x8CCB6A), u0), 1, true);
			Col c1 = r3_shade(f, b, v3mul(f->cam.fwd, -1), col_lerp(HEXC(0x2E7A40), HEXC(0x8CCB6A), u1), 1, true);
			r3_quad(f, mat, vtx(v3sub(a, w), 0, u0, c0), vtx(v3add(a, w), 1, u0, c0), vtx(v3add(b, w), 1, u1, c1), vtx(v3sub(b, w), 0, u1, c1));
		}
	}
}

static void draw_shafts(Frame3D* f, float t)
{
	int mat = r3_mat(f, TEX_GLOW, MODE_MODULATE, PASS_BLEND, 0);
	static const float SX[6] = { -2.2f, -0.8f, 0.6f, 1.9f, -1.5f, 2.8f }, SZ[6] = { -1.2f, 0.9f, -2.2f, 0.4f, 2.4f, -0.8f };
	for (int i = 0; i < 6; i++) {
		float a = 0.1f + 0.06f * (0.5f + 0.5f * fsin(t * 0.5f + i * 2.1f));
		V3 top = v3(SX[i] + 1.2f, 3.6f, SZ[i] - 0.9f), bot = v3(SX[i], FLOOR_Y, SZ[i]);
		V3 d = v3norm(v3sub(bot, top));
		V3 w = v3norm(v3cross(d, f->cam.fwd));
		float wt = 0.25f + (i % 3) * 0.1f, wb = 0.8f + (i % 2) * 0.4f;
		Col ct = col_alpha(HEXC(0xF4FFF8), a), cb = col_alpha(HEXC(0xF4FFF8), 0);
		r3_quad(f, mat, vtx(v3madd(top, w, -wt), 0, 0.5f, ct), vtx(v3madd(top, w, wt), 1, 0.5f, ct),
		        vtx(v3madd(bot, w, wb), 1, 0.5f, cb), vtx(v3madd(bot, w, -wb), 0, 0.5f, cb));
	}
}

void world_draw(Game* g, Frame3D* f)
{
	float t = g->time;
	draw_dome(f);
	draw_floor(f);
	draw_walls(f);
	draw_clam(f, t);
	draw_coral(f, t);
	draw_kelp(g, f);
	draw_shafts(f, t);
	world_draw_particles(g, f);
}

void world_draw_particles(Game* g, Frame3D* f)
{
	float t = g->time;
	int bm = r3_mat(f, TEX_BUBBLE, MODE_MODULATE, PASS_BLEND, 0);
	for (int i = 0; i < g->nbubbles; i++)
		r3_billboard(f, bm, g->bubbles[i].p, g->bubbles[i].r, col_alpha(HEXC(0xE8FCFF), 0.8f));
	int mm = r3_mat(f, TEX_GLOW, MODE_MODULATE, PASS_BLEND, 0);
	for (int i = 0; i < MAX_MOTES; i++)
		r3_billboard(f, mm, g->motes[i], 0.012f, col_alpha(HEXC(0xE8FFF4), 0.35f + 0.25f * fsin(t * 2 + i)));
}
