// mermaid.c - procedural 3D mermaid. Units are metres; body-local axes are
// x = side, y = spine (up), z = chest forward. Hip (top of the tail) is the origin.
#include "mermaid.h"
#include "tex.h"
#include <string.h>

#define DEG (PI_F / 180.0f)
#define HEAD_RX 0.088f
#define HEAD_RY 0.114f
#define HEAD_RZ 0.097f
#define NECK_PIVOT 0.60f

// ------------------------------------------------------------------ shared shapes

void tail_profile(float u, float* hw, float* hd)
{
	static const float U[7] = { 0.0f, 0.12f, 0.3f, 0.5f, 0.7f, 0.88f, 1.0f };
	static const float W[7] = { 0.118f, 0.126f, 0.104f, 0.074f, 0.052f, 0.036f, 0.030f };
	static const float D[7] = { 0.083f, 0.088f, 0.075f, 0.058f, 0.042f, 0.030f, 0.024f };
	for (int i = 0; i < 6; i++)
		if (u <= U[i + 1]) {
			float t = (u - U[i]) / (U[i + 1] - U[i]);
			t = t * t * (3 - 2 * t);
			*hw = W[i] + (W[i + 1] - W[i]) * t;
			*hd = D[i] + (D[i + 1] - D[i]) * t;
			return;
		}
	*hw = W[6]; *hd = D[6];
}

int fin_layout(int shape, float* ang, float* len, uint8_t* lobe)
{
	static const float fanA[5] = { -0.95f, -0.48f, 0.0f, 0.48f, 0.95f };
	static const float fanL[5] = { 0.85f, 0.97f, 0.72f, 0.97f, 0.85f };
	static const float forkA[6] = { -1.05f, -0.72f, -0.32f, 0.32f, 0.72f, 1.05f };
	static const float forkL[6] = { 1.0f, 0.9f, 0.5f, 0.5f, 0.9f, 1.0f };
	static const float veilA[7] = { -1.25f, -0.85f, -0.42f, 0.0f, 0.42f, 0.85f, 1.25f };
	static const float veilL[7] = { 1.2f, 1.38f, 1.5f, 1.55f, 1.5f, 1.38f, 1.2f };
	int n;
	const float *A, *L;
	switch (shape) {
	case FIN_FORK: n = 6; A = forkA; L = forkL; break;
	case FIN_VEIL: n = 7; A = veilA; L = veilL; break;
	default: n = 5; A = fanA; L = fanL; break;
	}
	for (int i = 0; i < n; i++) {
		ang[i] = A[i];
		len[i] = L[i];
		lobe[i] = (shape == FIN_FORK && i >= 3) ? 1 : 0;
	}
	return n;
}

V3 mermaid_local(const Mermaid* m, V3 l) { return bpt(&m->body, m->pos, l); }

static V3 head_local(const Mermaid* m, V3 l) { return bpt(&m->head, m->headC, l); }

static V3 radial(float lon, float lat) { return v3(sinf(lon) * cosf(lat), sinf(lat), cosf(lon) * cosf(lat)); }

static V3 head_surface(float lon, float lat, float k)
{
	return v3(sinf(lon) * cosf(lat) * HEAD_RX * k, sinf(lat) * HEAD_RY * k, cosf(lon) * cosf(lat) * HEAD_RZ * k);
}

// ------------------------------------------------------------------ hair layouts

static void add_card(Mermaid* m, float lonDeg, float latDeg, V3 d0, V3 d1, float width, float lenK, float absLen, float shade)
{
	if (m->ncards >= MAX_CARDS) return;
	CardDef* c = &m->cards[m->ncards++];
	c->lon = lonDeg * DEG; c->lat = latDeg * DEG;
	c->d1 = v3norm(d1);
	c->d0 = v3norm(v3add(v3mul(v3norm(d0), 0.45f), c->d1));
	c->width = width; c->lenK = lenK; c->absLen = absLen; c->shade = shade;
}

static void build_cards(Mermaid* m)
{
	const Look* l = m->look;
	m->ncards = 0;
	switch (l->hairStyle) {
	case HAIR_PONYTAIL:
		for (int i = 0; i < 9; i++) {
			float j = (i - 4) / 4.0f;
			add_card(m, 180 + j * 14, 40 + (i % 3 - 1) * 6, v3(j * 0.3f, 0.7f, -0.7f), v3(j * 0.25f, -1, -0.3f), 0.06f, 0.95f, 0, 0.8f + 0.2f * (i & 1));
		}
		add_card(m, -55, 10, radial(-55 * DEG, 10 * DEG), v3(-0.1f, -1, 0.3f), 0.035f, 0, 0.22f, 1);
		add_card(m, 55, 10, radial(55 * DEG, 10 * DEG), v3(0.1f, -1, 0.3f), 0.035f, 0, 0.22f, 1);
		break;
	case HAIR_PIGTAILS:
		for (int s = -1; s <= 1; s += 2)
			for (int i = 0; i < 6; i++) {
				float j = (i - 2.5f) / 2.5f;
				add_card(m, s * (98 + j * 10), 40 + (i % 2) * 8, v3(s, 0.4f, j * 0.3f), v3(s * 0.35f, -1, -0.05f + j * 0.2f), 0.055f, 0.85f, 0, 0.8f + 0.2f * (i & 1));
			}
		for (int i = -1; i <= 1; i++)
			add_card(m, i * 24, 50, radial(i * 24 * DEG, 50 * DEG), v3(i * 0.2f, -1, 0.55f), 0.06f, 0, 0.13f, 1);
		break;
	default: {
		bool swept = l->hairStyle == HAIR_SWEPT;
		for (int i = 0; i < 9; i++) { // inner back layer
			float lon = 110 + i * 17.5f;
			V3 d1 = v3(sinf(lon * DEG) * 0.15f + (swept ? 0.45f : 0), -1, -0.15f);
			add_card(m, lon, 5, radial(lon * DEG, 5 * DEG), d1, 0.115f, 1.0f, 0, 0.66f);
		}
		for (int i = 0; i < 13; i++) { // outer layer
			float lon = 75 + i * 17.5f;
			float s = sinf(lon * DEG);
			V3 d1 = v3(s * 0.3f, -1, -0.1f);
			if (swept) { d1.x += 0.45f; if (s > 0.2f) d1.z += 0.5f; }
			add_card(m, lon, 28, radial(lon * DEG, 28 * DEG), d1, 0.09f, 0.97f, 0, 0.88f);
		}
		for (int s = -1; s <= 1; s += 2) { // front locks over the shoulders
			if (swept && s < 0) continue;
			add_card(m, s * 62.0f, 15, radial(s * 62 * DEG, 15 * DEG), v3(s * 0.2f, -1, 0.5f), 0.07f, 0.85f, 0, 1.0f);
		}
		for (int i = 0; i < 7; i++) { // crown, sweeping back over the top
			float lon = -67.5f + i * 22.5f + 180;
			float sl = sinf(lon * DEG);
			add_card(m, lon, 62, v3(sl * 0.3f, 0.4f, -1), v3(sl * 0.5f + (swept ? 0.5f : 0), -0.8f, -0.6f), 0.09f, 0.9f, 0, 1.0f);
		}
		for (int i = -1; i <= 1; i++) { // side-swept fringe
			float side = swept ? 1.2f : 0.9f;
			add_card(m, i * 25.0f, 50, v3(side * 0.5f, 0.2f, 1), v3(side, -0.6f, 0.35f), 0.07f, 0, 0.15f, 1.0f);
		}
		break;
	}
	}
}

static int card_nodes(const Mermaid* m, const CardDef* c, float* seg)
{
	float L = c->absLen > 0 ? c->absLen : (0.25f + m->look->hairLen / 100.0f * 0.65f) * c->lenK;
	int n = 4 + (int)(L / 0.07f);
	if (n > CHAIN_MAX) n = CHAIN_MAX;
	*seg = L / (n - 1);
	return n;
}

static V3 card_root(const Mermaid* m, const CardDef* c) { return head_local(m, head_surface(c->lon, c->lat, 0.98f)); }

static V3 card_dir(const Mermaid* m, const CardDef* c, int j)
{
	float k = smoothstepf(0, 2.5f, (float)j);
	return bdir(&m->body, v3norm(v3lerp(c->d0, c->d1, k)));
}

static void build_hair(Mermaid* m)
{
	build_cards(m);
	for (int i = 0; i < m->ncards; i++) {
		float seg;
		int n = card_nodes(m, &m->cards[i], &seg);
		Chain* ch = &m->hair[i];
		ch->n = n;
		V3 p = card_root(m, &m->cards[i]);
		for (int j = 0; j < n; j++) {
			ch->p[j] = ch->o[j] = p;
			ch->len[j] = seg;
			p = v3madd(p, card_dir(m, &m->cards[i], j), seg);
		}
	}
}

static void build_fin(Mermaid* m)
{
	float lenMul[MAX_RAYS];
	m->nrays = fin_layout(m->look->finShape, m->rayAng, lenMul, m->rayLobe);
	m->finBase = 0.2f + m->look->finSize / 100.0f * 0.26f;
	V3 tip = m->tail.p[m->tail.n - 1];
	for (int r = 0; r < m->nrays; r++) {
		m->rayLen[r] = m->finBase * lenMul[r];
		int nodes = m->look->finShape == FIN_VEIL ? 6 : 5;
		V3 dir = v3rot(v3mul(m->body.y, -1), m->body.z, m->rayAng[r]);
		chain_init(&m->rays[r], tip, dir, nodes, m->rayLen[r] / (nodes - 1));
	}
}

static uint32_t config_key(const Look* l)
{
	return (uint32_t)l->hairStyle | ((uint32_t)l->hairLen << 8) | ((uint32_t)l->finShape << 16) | ((uint32_t)l->finSize << 24);
}

static void update_frames(Mermaid* m)
{
	V3 H = v3(sinf(m->yaw), 0, cosf(m->yaw));
	V3 Y = v3(0, 1, 0);
	V3 X = v3cross(Y, H);
	float a = m->tilt * (PI_F * 0.5f - m->pitch);
	float sway = fsin(m->t * 0.6f + m->phase) * 0.035f * (1 - m->tilt);
	m->body.x = X;
	m->body.y = v3rot(Y, X, a);
	m->body.z = v3rot(H, X, a);
	m->body.y = v3rot(m->body.y, m->body.z, sway);
	m->body.x = v3cross(m->body.y, m->body.z);
	// head nods up to look ahead when swimming, and drifts a little when idle
	float nod = -m->tilt * 1.05f + fsin(m->t * 0.7f + m->phase) * 0.04f;
	float turn = fsin(m->t * 0.45f + m->phase * 3) * 0.1f * (1 - m->tilt);
	Basis h;
	h.x = m->body.x;
	h.y = v3rot(m->body.y, m->body.x, nod);
	h.z = v3rot(m->body.z, m->body.x, nod);
	h.x = v3rot(h.x, h.y, turn);
	h.z = v3rot(h.z, h.y, turn);
	m->head = h;
	V3 pivot = mermaid_local(m, v3(0, NECK_PIVOT, 0));
	m->headC = v3add(v3madd(pivot, h.y, 0.085f), v3mul(h.z, 0.012f));
}

void mermaid_init(Mermaid* m, Look* look, int twin, V3 pos)
{
	memset(m, 0, sizeof(*m));
	m->look = look;
	m->twin = twin;
	m->pos = pos;
	m->phase = twin * 1.7f;
	update_frames(m);
	chain_init(&m->tail, pos, v3(0, -1, 0), TAIL_NODES, TAIL_LEN / (TAIL_NODES - 1));
	build_hair(m);
	build_fin(m);
	m->key = config_key(look);
}

// ------------------------------------------------------------------ update

void mermaid_update(Mermaid* m, float steerYaw, float steerPitch, float thrust, bool swimMode,
                    V3 studioPos, float dt, float time)
{
	const Look* l = m->look;
	m->t += dt;
	uint32_t key = config_key(l);
	if (key != m->key) {
		m->key = key;
		build_hair(m);
		build_fin(m);
	}

	// --- body motion
	float speed = v3len(m->vel);
	if (swimMode) {
		m->yaw -= steerYaw * 1.9f * dt;
		m->pitch = clampf(m->pitch + steerPitch * 1.3f * dt, -1.0f, 1.0f);
		m->pitch *= 1.0f - 0.6f * dt * (fabsf(steerPitch) < 0.1f);
		V3 dir = v3(sinf(m->yaw) * cosf(m->pitch), sinf(m->pitch), cosf(m->yaw) * cosf(m->pitch));
		m->vel = v3madd(m->vel, dir, thrust * 3.2f * dt);
		m->vel = v3mul(m->vel, expf(-1.4f * dt));
		// keep her inside the grotto
		float r = sqrtf(m->pos.x * m->pos.x + m->pos.z * m->pos.z);
		if (r > 4.4f) m->vel = v3madd(m->vel, v3(m->pos.x / r, 0, m->pos.z / r), -(r - 4.4f) * 8 * dt);
		if (m->pos.y < -0.7f) m->vel.y += (-0.7f - m->pos.y) * 8 * dt;
		if (m->pos.y > 2.4f) m->vel.y -= (m->pos.y - 2.4f) * 8 * dt;
		float tiltTarget = clampf(0.45f + speed * 0.9f + thrust * 0.3f, 0, 1);
		m->tilt += (tiltTarget - m->tilt) * (1 - expf(-2.5f * dt));
	} else {
		V3 to = v3sub(studioPos, m->pos);
		m->vel = v3madd(m->vel, to, 6.0f * dt);
		m->vel = v3mul(m->vel, expf(-3.5f * dt));
		m->vel.y += fcos(m->t * 1.1f + m->phase) * 0.03f * dt; // gentle bob
		float dy = -m->yaw;
		while (dy > PI_F) dy -= TAU_F;
		while (dy < -PI_F) dy += TAU_F;
		m->yaw += dy * (1 - expf(-2.0f * dt));
		m->pitch *= expf(-3.0f * dt);
		m->tilt += (0 - m->tilt) * (1 - expf(-2.5f * dt));
	}
	m->pos = v3madd(m->pos, m->vel, dt);
	float effort = clampf(speed * 0.9f + thrust * 0.6f, 0, 1);
	m->swim += (effort - m->swim) * (1 - expf(-3.0f * dt));
	m->kickPhase += (1.5f + 4.5f * m->swim) * dt;
	update_frames(m);

	// --- tail: dolphin-kick undulation + elegant S-curve when floating
	{
		V3 rest[CHAIN_MAX];
		float stiff[CHAIN_MAX];
		int n = m->tail.n;
		float seg = TAIL_LEN / (n - 1);
		float amp = 0.10f + 0.36f * m->swim;
		V3 down = v3mul(m->body.y, -1);
		rest[0] = m->pos;
		for (int i = 1; i < n; i++) {
			float u = (float)i / (n - 1);
			float curl = (0.2f * u - 0.6f * u * u) * (1 - m->tilt);
			float wave = amp * fsin(m->kickPhase - i * 0.55f) * (0.15f + 0.85f * u);
			V3 d = v3rot(down, m->body.x, curl + wave);
			rest[i] = v3madd(rest[i - 1], d, seg);
			stiff[i] = 0.45f + (0.1f - 0.45f) * u;
		}
		ChainParams p = { rest, stiff, v3(0, 0, 0), water_current, 0.15f, time, 0.06f, NULL, 0, 2 };
		chain_step(&m->tail, m->pos, &p, dt);
	}

	// --- fin rays fan out from the tail tip
	{
		int n = m->tail.n;
		V3 tip = m->tail.p[n - 1];
		V3 T = v3norm(v3sub(tip, m->tail.p[n - 2]));
		V3 X = v3norm(v3madd(m->body.x, T, -v3dot(m->body.x, T)));
		V3 N = v3cross(T, X);
		float flow = l->finFlow / 100.0f;
		float stiffBase = 0.3f + (0.05f - 0.3f) * flow;
		for (int r = 0; r < m->nrays; r++) {
			Chain* c = &m->rays[r];
			V3 rest[CHAIN_MAX];
			float stiff[CHAIN_MAX];
			rest[0] = tip;
			float seg = m->rayLen[r] / (c->n - 1);
			for (int k = 1; k < c->n; k++) {
				float u = (float)k / (c->n - 1);
				float a = m->rayAng[r] * (0.55f + 0.45f * u);
				float flutter = fsin(m->t * (2.5f + 3.0f * m->swim) + r * 0.7f - k * 0.6f) * (0.08f + 0.2f * flow) * u;
				V3 d = v3norm(v3add(v3add(v3mul(T, cosf(a)), v3mul(X, sinf(a))), v3mul(N, flutter)));
				rest[k] = v3madd(rest[k - 1], d, seg);
				stiff[k] = stiffBase * (1.0f - 0.5f * u);
				c->len[k] = seg;
			}
			ChainParams p = { rest, stiff, v3(0, -0.2f, 0), water_current, 0.2f + 0.4f * flow, time, 0.07f, NULL, 0, 2 };
			chain_step(c, tip, &p, dt);
		}
	}

	// --- hair cards
	{
		float fl = l->hairFloat / 100.0f;
		Sphere col[8];
		col[0].c = m->headC; col[0].r = 0.092f;
		col[1].c = mermaid_local(m, v3(0, 0.54f, -0.005f)); col[1].r = 0.05f;
		col[2].c = mermaid_local(m, v3(-0.1f, 0.445f, -0.01f)); col[2].r = 0.062f;
		col[3].c = mermaid_local(m, v3(0.1f, 0.445f, -0.01f)); col[3].r = 0.062f;
		col[4].c = mermaid_local(m, v3(0, 0.36f, 0.02f)); col[4].r = 0.1f;
		col[5].c = mermaid_local(m, v3(0, 0.22f, 0)); col[5].r = 0.085f;
		col[6].c = mermaid_local(m, v3(0, 0.04f, 0)); col[6].r = 0.115f;
		col[7].c = mermaid_local(m, v3(0, 0.36f, 0.075f)); col[7].r = 0.06f;
		for (int i = 0; i < m->ncards; i++) {
			const CardDef* cd = &m->cards[i];
			Chain* c = &m->hair[i];
			V3 rest[CHAIN_MAX];
			float stiff[CHAIN_MAX];
			rest[0] = card_root(m, cd);
			float seg = c->len[1];
			for (int j = 1; j < c->n; j++) {
				float u = (float)j / (c->n - 1);
				rest[j] = v3madd(rest[j - 1], card_dir(m, cd, j - 1), seg);
				stiff[j] = (0.12f + (0.035f - 0.12f) * fl) * (1.0f - 0.7f * u);
			}
			ChainParams p = { rest, stiff, v3(0, -1.6f + 1.9f * fl, 0), water_current, 0.2f + 0.5f * fl,
			                  time, 0.08f, col, 8, 2 };
			chain_step(c, rest[0], &p, dt);
		}
	}
}

// ------------------------------------------------------------------ drawing helpers

typedef struct { V3 p, n; float u, v; } GV;
static GV grid[40 * 20];

// Emit a grid of rings x cols vertices as quads.
static void emit_grid(Frame3D* f, int mat, int rings, int cols, Col albedo, float alpha, bool twoSided)
{
	static Col shade[40 * 20];
	for (int i = 0; i < rings * cols; i++) shade[i] = r3_shade(f, grid[i].p, grid[i].n, albedo, alpha, twoSided);
	for (int r = 0; r + 1 < rings; r++)
		for (int c = 0; c + 1 < cols; c++) {
			int a = r * cols + c, b = a + 1, d = a + cols, e = d + 1;
			r3_quad(f, mat, vtx(grid[a].p, grid[a].u, grid[a].v, shade[a]), vtx(grid[b].p, grid[b].u, grid[b].v, shade[b]),
			        vtx(grid[e].p, grid[e].u, grid[e].v, shade[e]), vtx(grid[d].p, grid[d].u, grid[d].v, shade[d]));
		}
}

// tube along a path with per-ring radii (rx along ref axis, rz perpendicular)
static void tube(Frame3D* f, int mat, const V3* pts, const float* rx, const float* rz, int n, V3 ref, int sides, Col albedo)
{
	if (n > 40) n = 40;
	if (sides > 19) sides = 19;
	for (int i = 0; i < n; i++) {
		V3 T = v3norm(v3sub(pts[i < n - 1 ? i + 1 : i], pts[i > 0 ? i - 1 : i]));
		V3 X = v3norm(v3madd(ref, T, -v3dot(ref, T)));
		V3 Z = v3cross(T, X);
		for (int s = 0; s <= sides; s++) {
			float a = TAU_F * s / sides;
			float ca = cosf(a), sa = sinf(a);
			GV* g = &grid[i * (sides + 1) + s];
			g->p = v3add(pts[i], v3add(v3mul(X, ca * rx[i]), v3mul(Z, sa * rz[i])));
			g->n = v3norm(v3add(v3mul(X, ca / rx[i]), v3mul(Z, sa / rz[i])));
			g->u = (float)s / sides;
			g->v = (float)i / (n - 1);
		}
	}
	emit_grid(f, mat, n, sides + 1, albedo, 1, false);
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

// ------------------------------------------------------------------ body parts

static void draw_head(const Mermaid* m, Frame3D* f, Col skin)
{
	enum { LAT = 14, LON = 20 };
	int matFace = r3_mat(f, TEX_FACE(m->twin), MODE_OVERLAY, PASS_OPAQUE, skin);
	int matSkin = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	static GV hv[(LAT + 1) * (LON + 1)];
	static Col hc[(LAT + 1) * (LON + 1)], hl[(LAT + 1) * (LON + 1)];
	for (int a = 0; a <= LAT; a++) {
		float lat = -PI_F * 0.5f + PI_F * a / LAT;
		float jaw = lat < -15 * DEG ? 1.0f - 0.45f * powf((-lat - 15 * DEG) / (75 * DEG), 1.2f) : 1.0f;
		float jawz = lat < -15 * DEG ? 1.0f - 0.18f * ((-lat - 15 * DEG) / (75 * DEG)) : 1.0f;
		for (int o = 0; o <= LON; o++) {
			float lon = -PI_F + TAU_F * o / LON;
			V3 l = v3(sinf(lon) * cosf(lat) * HEAD_RX * jaw, sinf(lat) * HEAD_RY, cosf(lon) * cosf(lat) * HEAD_RZ * jawz);
			GV* g = &hv[a * (LON + 1) + o];
			g->p = head_local(m, l);
			g->n = v3norm(bdir(&m->head, v3(l.x / (HEAD_RX * HEAD_RX), l.y / (HEAD_RY * HEAD_RY), l.z / (HEAD_RZ * HEAD_RZ))));
			g->u = 0.5f + l.x / (2 * HEAD_RX);
			g->v = 0.5f - l.y / (2 * HEAD_RY);
			hc[a * (LON + 1) + o] = r3_shade(f, g->p, g->n, HEXC(0xFFFFFF), 1, false);
			hl[a * (LON + 1) + o] = r3_shade(f, g->p, g->n, skin, 1, false);
		}
	}
	for (int a = 0; a < LAT; a++)
		for (int o = 0; o < LON; o++) {
			int i0 = a * (LON + 1) + o, i1 = i0 + 1, i2 = i0 + LON + 1, i3 = i2 + 1;
			float lonMid = -PI_F + TAU_F * (o + 0.5f) / LON;
			bool front = cosf(lonMid) > 0;
			const Col* c = front ? hc : hl;
			int mat = front ? matFace : matSkin;
			r3_quad(f, mat, vtx(hv[i0].p, hv[i0].u, hv[i0].v, c[i0]), vtx(hv[i1].p, hv[i1].u, hv[i1].v, c[i1]),
			        vtx(hv[i3].p, hv[i3].u, hv[i3].v, c[i3]), vtx(hv[i2].p, hv[i2].u, hv[i2].v, c[i2]));
		}
}

static float hairline(float lon) { return (48.0f + (-40.0f - 48.0f) * (1 - cosf(lon)) * 0.5f) * DEG; }

static void draw_scalp(const Mermaid* m, Frame3D* f)
{
	const int LON = 24, R = 6;
	Col hc = PAL_HAIR[m->look->hairColor];
	int mat = r3_mat(f, TEX_SCALP, MODE_MODULATE, PASS_OPAQUE, 0);
	for (int r = 0; r <= R; r++)
		for (int o = 0; o <= LON; o++) {
			float lon = -PI_F + TAU_F * o / LON;
			float t = (float)r / R;
			float lat = PI_F * 0.5f + (hairline(lon) - PI_F * 0.5f) * t;
			GV* g = &grid[r * (LON + 1) + o];
			g->p = head_local(m, head_surface(lon, lat, 1.04f));
			g->n = bdir(&m->head, radial(lon, lat));
			g->u = (float)o / LON * 3.0f;
			g->v = t;
		}
	emit_grid(f, mat, R + 1, LON + 1, hc, 1, false);
}

static void draw_torso(const Mermaid* m, Frame3D* f, Col skin)
{
	// sections: y, half-width, front depth, back depth
	static const float S[][4] = {
		{ 0.00f, 0.118f, 0.080f, 0.085f }, { 0.06f, 0.104f, 0.070f, 0.075f }, { 0.13f, 0.080f, 0.058f, 0.060f },
		{ 0.21f, 0.090f, 0.064f, 0.064f }, { 0.29f, 0.106f, 0.075f, 0.068f }, { 0.35f, 0.112f, 0.092f, 0.068f },
		{ 0.41f, 0.12f, 0.086f, 0.066f }, { 0.44f, 0.132f, 0.066f, 0.062f }, { 0.468f, 0.126f, 0.058f, 0.058f },
		{ 0.495f, 0.086f, 0.050f, 0.050f }, { 0.52f, 0.047f, 0.041f, 0.043f }, { 0.56f, 0.037f, 0.036f, 0.038f },
		{ 0.63f, 0.034f, 0.034f, 0.036f },
	};
	const int NS = sizeof(S) / sizeof(S[0]), SIDES = 14;
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	V3 pivot = mermaid_local(m, v3(0, NECK_PIVOT, 0));
	for (int i = 0; i < NS; i++) {
		float y = S[i][0];
		float b = smoothstepf(0.5f, 0.63f, y);
		Basis B;
		B.x = v3norm(v3lerp(m->body.x, m->head.x, b));
		B.y = v3norm(v3lerp(m->body.y, m->head.y, b));
		B.z = v3norm(v3lerp(m->body.z, m->head.z, b));
		V3 o = y < 0.5f ? mermaid_local(m, v3(0, y, 0)) : v3madd(pivot, B.y, y - NECK_PIVOT);
		for (int s = 0; s <= SIDES; s++) {
			float a = TAU_F * s / SIDES;
			float ca = cosf(a), sa = sinf(a);
			float dz = sa > 0 ? S[i][2] : S[i][3];
			GV* g = &grid[i * (SIDES + 1) + s];
			g->p = bpt(&B, o, v3(ca * S[i][1], 0, sa * dz));
			g->n = v3norm(bdir(&B, v3(ca / S[i][1], 0, sa / dz)));
			g->u = 0; g->v = 0;
		}
	}
	emit_grid(f, mat, NS, SIDES + 1, skin, 1, false);
}

static void draw_shells(const Mermaid* m, Frame3D* f)
{
	Col c = col_lerp(PAL_TAIL[m->look->tailAccent], HEXC(0xFFFFFF), 0.15f);
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	for (int s = -1; s <= 1; s += 2) {
		V3 ctr = v3(s * 0.047f, 0.352f, 0.072f);
		V3 fz = v3norm(v3(s * 0.38f, 0.05f, 1));
		V3 fx = v3norm(v3cross(v3(0, 1, 0), fz));
		V3 fy = v3cross(fz, fx);
		const int A = 4, O = 10;
		for (int a = 0; a <= A; a++)
			for (int o = 0; o <= O; o++) {
				float lat = PI_F * 0.5f * a / A, lon = TAU_F * o / O;
				float rib = 1.0f + 0.06f * cosf(lon * 5); // scalloped shell ribs
				V3 l = v3add(v3add(v3mul(fx, cosf(lon) * cosf(lat) * 0.05f * rib), v3mul(fy, sinf(lon) * cosf(lat) * 0.044f * rib)),
				             v3mul(fz, sinf(lat) * 0.026f));
				GV* g = &grid[a * (O + 1) + o];
				g->p = mermaid_local(m, v3add(ctr, l));
				g->n = bdir(&m->body, v3norm(v3add(v3mul(fz, sinf(lat) + 0.3f), v3mul(v3sub(l, v3mul(fz, v3dot(l, fz))), 12))));
				g->u = 0; g->v = 0;
			}
		emit_grid(f, mat, A + 1, O + 1, c, 1, false);
		// strap to the neck
		V3 a0 = mermaid_local(m, v3(s * 0.06f, 0.38f, 0.07f)), a1 = mermaid_local(m, v3(s * 0.034f, 0.5f, 0.012f));
		V3 w = v3mul(m->body.x, 0.004f);
		Col sc = r3_shade(f, a0, m->body.z, c, 1, true);
		r3_quad(f, mat, vtx(v3sub(a0, w), 0, 0, sc), vtx(v3add(a0, w), 0, 0, sc), vtx(v3add(a1, w), 0, 0, sc), vtx(v3sub(a1, w), 0, 0, sc));
	}
	int pm = r3_mat(f, TEX_PEARL, MODE_MODULATE, PASS_CUTOUT, 0);
	V3 pp = mermaid_local(m, v3(0, 0.352f, 0.092f));
	r3_billboard(f, pm, pp, 0.011f, r3_shade(f, pp, m->body.z, HEXC(0xFFF4F8), 1, true));
}

static void draw_arms(const Mermaid* m, Frame3D* f, Col skin)
{
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	float t = m->t, k = m->tilt;
	for (int s = -1; s <= 1; s += 2) {
		float a1 = (0.32f + 0.06f * fsin(t * 1.1f + s)) * (1 - k) + 0.12f * k;
		float f1 = (0.16f + 0.08f * fsin(t * 0.9f + s * 0.5f)) * (1 - k) - 0.12f * k;
		float e = (0.6f + 0.18f * fsin(t * 1.3f + s)) * (1 - k) + 0.12f * k;
		V3 sh = v3(s * 0.126f, 0.452f, -0.005f);
		V3 d1 = v3norm(v3(s * sinf(a1), -cosf(a1) * cosf(f1), sinf(f1)));
		V3 el = v3madd(sh, d1, 0.25f);
		V3 d2 = v3norm(v3add(v3mul(d1, cosf(e)), v3mul(v3(0, 0, 1), sinf(e))));
		V3 wr = v3madd(el, d2, 0.215f);
		V3 d3 = v3norm(v3add(d2, v3(s * 0.08f, -0.2f, 0.02f)));
		V3 pts[11];
		float rx[11] = { 0.004f, 0.033f, 0.04f, 0.034f, 0.028f, 0.026f, 0.022f, 0.017f, 0.019f, 0.016f, 0.005f };
		float rz[11] = { 0.004f, 0.033f, 0.04f, 0.034f, 0.028f, 0.026f, 0.022f, 0.016f, 0.009f, 0.008f, 0.004f };
		V3 l[11] = { v3madd(sh, d1, -0.035f), v3madd(sh, d1, -0.02f), sh, v3madd(sh, d1, 0.12f), el, v3madd(el, d2, 0.09f),
		             v3madd(el, d2, 0.16f), wr, v3madd(wr, d3, 0.028f), v3madd(wr, d3, 0.055f), v3madd(wr, d3, 0.075f) };
		for (int i = 0; i < 11; i++) pts[i] = mermaid_local(m, l[i]);
		// the hand is flattened, palm toward her body
		tube(f, mat, pts, rx, rz, 11, v3mul(m->body.z, 1), 8, skin);
	}
}

static void draw_tail(const Mermaid* m, Frame3D* f)
{
	const Look* l = m->look;
	int mat = r3_mat(f, TEX_TAIL(m->twin), MODE_OVERLAY, PASS_OPAQUE, PAL_TAIL[l->tailBase]);
	const int SUB = 2, SIDES = 14;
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
	for (int i = 0; i < np; i++) {
		if (i > 0) acc += v3dist(pts[i], pts[i - 1]);
		float u = acc / total;
		V3 T = i == 0 ? v3mul(m->body.y, -1) : v3norm(v3sub(pts[i < np - 1 ? i + 1 : i], pts[i - 1]));
		X = v3norm(v3madd(X, T, -v3dot(X, T)));
		V3 Z = v3cross(T, X);
		float hw, hd;
		tail_profile(u, &hw, &hd);
		for (int s = 0; s <= SIDES; s++) {
			float a = TAU_F * s / SIDES;
			float ca = cosf(a), sa = sinf(a);
			GV* g = &grid[i * (SIDES + 1) + s];
			g->p = v3add(pts[i], v3add(v3mul(X, ca * hw), v3mul(Z, sa * hd)));
			g->n = v3norm(v3add(v3mul(X, ca / hw), v3mul(Z, sa / hd)));
			g->u = 0.5f + ca * hw / (2 * TAIL_TEX_HALFW);
			g->v = u;
		}
	}
	emit_grid(f, mat, np, SIDES + 1, HEXC(0xFFFFFF), 1, false);
}

static void draw_fin(const Mermaid* m, Frame3D* f)
{
	const Look* l = m->look;
	int mat = r3_mat(f, TEX_FIN(m->twin), MODE_OVERLAY, PASS_BLEND, PAL_TAIL[l->finBase]);
	float lmax = m->finBase * 1.6f;
	for (int r = 0; r + 1 < m->nrays; r++) {
		if (m->rayLobe[r] != m->rayLobe[r + 1]) continue;
		const Chain* a = &m->rays[r];
		const Chain* b = &m->rays[r + 1];
		int n = a->n < b->n ? a->n : b->n;
		for (int k = 0; k < n; k++) {
			for (int side = 0; side < 2; side++) {
				const Chain* c = side ? b : a;
				int ri = side ? r + 1 : r;
				float rn = (float)k / (n - 1) * m->rayLen[ri] / lmax;
				GV* g = &grid[k * 2 + side];
				g->p = c->p[k];
				g->u = 0.5f + 0.5f * sinf(m->rayAng[ri]) * rn;
				g->v = cosf(m->rayAng[ri]) * rn;
				V3 along = v3sub(c->p[k < n - 1 ? k + 1 : k], c->p[k > 0 ? k - 1 : k]);
				V3 across = v3sub(b->p[k], a->p[k]);
				g->n = v3norm(v3cross(along, across));
			}
		}
		emit_grid(f, mat, n, 2, HEXC(0xFFFFFF), 0.88f, true);
	}
}

static void draw_hair(const Mermaid* m, Frame3D* f)
{
	const Look* l = m->look;
	int mat = r3_mat(f, TEX_HAIR_SILK + l->hairDesign, MODE_MODULATE, PASS_CUTOUT, 0);
	Col root = PAL_HAIR[l->hairColor], tip = PAL_HAIR[l->hairTip];
	static Col lit[CHAIN_MAX];
	for (int i = 0; i < m->ncards; i++) {
		const CardDef* cd = &m->cards[i];
		const Chain* c = &m->hair[i];
		V3 wprev = m->body.x;
		for (int k = 0; k < c->n; k++) {
			float u = (float)k / (c->n - 1);
			V3 d = v3norm(v3sub(c->p[k < c->n - 1 ? k + 1 : k], c->p[k > 0 ? k - 1 : k]));
			// lay the card tangent to a cylinder around the spine, like layered hair
			V3 rel = v3sub(c->p[k], m->pos);
			V3 rad = v3madd(rel, m->body.y, -v3dot(rel, m->body.y));
			if (k == 0 || v3len(rad) < 0.02f) rad = v3sub(c->p[0], m->headC);
			// blend toward facing the viewer so locks keep their volume from any angle
			V3 toCam = v3norm(v3sub(f->cam.eye, c->p[k]));
			V3 w = v3cross(d, v3add(v3mul(v3norm(rad), 0.45f), toCam));
			w = v3len(w) > 1e-5f ? v3norm(w) : wprev;
			if (v3dot(w, wprev) < 0) w = v3mul(w, -1);
			wprev = w;
			float hw = cd->width * 0.5f * (1.0f - 0.3f * u);
			Col cc = col_scale(col_lerp(root, tip, powf(u, 1.3f)), cd->shade * (0.72f + 0.28f * clampf(k / 2.0f, 0, 1)));
			V3 nrm = v3norm(v3cross(w, d));
			lit[k] = r3_shade(f, c->p[k], nrm, cc, 1, true);
			GV* g = &grid[k * 2];
			g[0].p = v3madd(c->p[k], w, -hw); g[0].u = 0; g[0].v = u; g[0].n = nrm;
			g[1].p = v3madd(c->p[k], w, hw);  g[1].u = 1; g[1].v = u; g[1].n = nrm;
		}
		for (int k = 0; k + 1 < c->n; k++) {
			GV* a = &grid[k * 2];
			GV* b = &grid[k * 2 + 2];
			Col ca = lit[k], cb = lit[k + 1];
			r3_quad(f, mat, vtx(a[0].p, 0, a[0].v, ca), vtx(a[1].p, 1, a[0].v, ca), vtx(b[1].p, 1, b[0].v, cb), vtx(b[0].p, 0, b[0].v, cb));
		}
	}
}

static void draw_crown(const Mermaid* m, Frame3D* f)
{
	const Look* l = m->look;
	if (l->crown == CROWN_NONE) return;
	Col metal = PAL_METAL[l->crownMetal];
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	int pm = r3_mat(f, TEX_PEARL, MODE_MODULATE, PASS_CUTOUT, 0);
	if (l->crown == CROWN_TIARA) {
		const int N = 9;
		V3 lo[9], hi[9];
		for (int i = 0; i < N; i++) {
			float lon = (-75 + 150.0f * i / (N - 1)) * DEG;
			lo[i] = head_local(m, head_surface(lon, 46 * DEG, 1.07f));
			hi[i] = head_local(m, head_surface(lon, 54 * DEG, 1.07f));
		}
		for (int i = 0; i + 1 < N; i++) {
			V3 n = bdir(&m->head, radial((-75 + 150.0f * (i + 0.5f) / (N - 1)) * DEG, 50 * DEG));
			Col c = r3_shade(f, lo[i], n, metal, 1, true);
			r3_quad(f, mat, vtx(lo[i], 0, 0, c), vtx(lo[i + 1], 0, 0, c), vtx(hi[i + 1], 0, 0, c), vtx(hi[i], 0, 0, c));
		}
		static const float H[5] = { 0.016f, 0.026f, 0.042f, 0.026f, 0.016f };
		for (int s = 0; s < 5; s++) {
			float lon = (-50 + 25.0f * s) * DEG;
			V3 b0 = head_local(m, head_surface(lon - 7 * DEG, 53 * DEG, 1.07f));
			V3 b1 = head_local(m, head_surface(lon + 7 * DEG, 53 * DEG, 1.07f));
			V3 up = bdir(&m->head, v3norm(v3add(radial(lon, 60 * DEG), v3(0, 0.6f, 0))));
			V3 tp = v3madd(head_local(m, head_surface(lon, 53 * DEG, 1.07f)), up, H[s]);
			V3 n = bdir(&m->head, radial(lon, 30 * DEG));
			r3_tri(f, mat, vtx(b0, 0, 0, r3_shade(f, b0, n, metal, 1, true)), vtx(b1, 0, 0, r3_shade(f, b1, n, metal, 1, true)),
			       vtx(tp, 0, 0, r3_shade(f, tp, n, col_lerp(metal, HEXC(0xFFFFFF), 0.4f), 1, true)));
		}
		V3 g = head_local(m, head_surface(0, 55 * DEG, 1.12f));
		r3_billboard(f, pm, g, 0.012f, r3_shade(f, g, m->head.z, HEXC(0xFF6E9A), 1, true));
	} else if (l->crown == CROWN_PEARLS) {
		for (int i = 0; i < 11; i++) {
			float lon = (-100 + 20.0f * i) * DEG;
			V3 p = head_local(m, head_surface(lon, 50 * DEG, 1.09f));
			r3_billboard(f, pm, p, i == 5 ? 0.013f : 0.0095f, r3_shade(f, p, m->head.z, metal, 1, true));
		}
	} else if (l->crown == CROWN_STAR) {
		V3 c = head_local(m, head_surface(70 * DEG, 35 * DEG, 1.09f));
		V3 n = bdir(&m->head, radial(70 * DEG, 35 * DEG));
		V3 a = v3norm(v3cross(n, m->head.y)), b = v3cross(n, a);
		Col cc = r3_shade(f, c, n, col_lerp(metal, HEXC(0xFFFFFF), 0.3f), 1, true);
		Col ce = r3_shade(f, c, n, metal, 1, true);
		for (int i = 0; i < 10; i++) {
			float a0 = TAU_F * i / 10 + 0.3f, a1 = TAU_F * (i + 1) / 10 + 0.3f;
			float r0 = (i & 1) ? 0.014f : 0.036f, r1 = (i & 1) ? 0.036f : 0.014f;
			V3 p0 = v3add(c, v3add(v3mul(a, cosf(a0) * r0), v3mul(b, sinf(a0) * r0)));
			V3 p1 = v3add(c, v3add(v3mul(a, cosf(a1) * r1), v3mul(b, sinf(a1) * r1)));
			r3_tri(f, mat, vtx(v3madd(c, n, 0.006f), 0, 0, cc), vtx(p0, 0, 0, ce), vtx(p1, 0, 0, ce));
		}
	}
	// hair ties for ponytail and pigtails
	if (l->hairStyle == HAIR_PONYTAIL || l->hairStyle == HAIR_PIGTAILS) {
		for (int s = -1; s <= 1; s += 2) {
			if (l->hairStyle == HAIR_PONYTAIL && s > 0) break;
			float lon = l->hairStyle == HAIR_PONYTAIL ? PI_F : s * 98 * DEG;
			float lat = (l->hairStyle == HAIR_PONYTAIL ? 40 : 44) * DEG;
			V3 p = head_local(m, head_surface(lon, lat, 1.12f));
			r3_billboard(f, pm, p, 0.016f, r3_shade(f, p, m->head.z, metal, 1, true));
		}
	}
}

void mermaid_draw(const Mermaid* m, Frame3D* f)
{
	Col skin = PAL_SKIN[m->look->skin];
	draw_tail(m, f);
	draw_fin(m, f);
	draw_torso(m, f, skin);
	draw_shells(m, f);
	draw_arms(m, f, skin);
	draw_head(m, f, skin);
	draw_scalp(m, f);
	draw_hair(m, f);
	draw_crown(m, f);
}
