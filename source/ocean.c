// ocean.c - see ocean.h. Everything here is generated from a fixed seed, so
// the same reef, kelp and pearls are always in the same places.
#include "ocean.h"
#include "tex.h"
#include <stdio.h>
#include <string.h>

const char* const REGION_NAMES[REGIONS] = { "Home Shallows", "Kelp Forest", "Coral Reef", "The Drop", "Shell Canyon" };

// ------------------------------------------------------------------ noise

static float hashf(int x, int z, int k)
{
	uint32_t h = (uint32_t)x * 374761393u + (uint32_t)z * 668265263u + (uint32_t)k * 2246822519u;
	h = (h ^ (h >> 13)) * 1274126177u;
	return (float)((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}

static float noise(float x, float z)
{
	float fx = floorf(x), fz = floorf(z);
	int ix = (int)fx, iz = (int)fz;
	float tx = x - fx, tz = z - fz;
	tx = tx * tx * (3 - 2 * tx);
	tz = tz * tz * (3 - 2 * tz);
	float a = hashf(ix, iz, 0), b = hashf(ix + 1, iz, 0), c = hashf(ix, iz + 1, 0), d = hashf(ix + 1, iz + 1, 0);
	return (a + (b - a) * tx) + ((c + (d - c) * tx) - (a + (b - a) * tx)) * tz;
}

static float fbm(float x, float z)
{
	return noise(x, z) * 0.57f + noise(x * 2.03f + 17, z * 2.03f + 5) * 0.29f + noise(x * 4.1f + 3, z * 4.1f + 41) * 0.14f;
}

// ------------------------------------------------------------------ regions

typedef struct { float w[REGIONS]; float r; } Mix;

static Mix region_mix(float x, float z)
{
	Mix m;
	m.r = sqrtf(x * x + z * z);
	float a = atan2f(x, z) * 180.0f / PI_F + (noise(x * 0.02f + 40, z * 0.02f) - 0.5f) * 50; // 0 = north
	float out = smoothstepf(14, 30, m.r + (noise(x * 0.05f, z * 0.05f + 9) - 0.5f) * 8);
	static const float CENTRE[4] = { 0, 90, 180, 270 }; // kelp N, reef E, drop S, canyon W
	float tot = 0;
	for (int k = 0; k < 4; k++) {
		float d = fabsf(fmodf(a - CENTRE[k] + 540.0f, 360.0f) - 180.0f);
		m.w[k + 1] = 1 - smoothstepf(30, 60, d);
		tot += m.w[k + 1];
	}
	for (int k = 1; k < REGIONS; k++) m.w[k] = m.w[k] / (tot > 0 ? tot : 1) * out;
	m.w[REGION_HOME] = 1 - out;
	return m;
}

int ocean_region(float x, float z)
{
	Mix m = region_mix(x, z);
	int best = 0;
	for (int k = 1; k < REGIONS; k++)
		if (m.w[k] > m.w[best]) best = k;
	return best;
}

static float ground_mix(float x, float z, const Mix* m)
{
	float h = -0.7f + (fbm(x * 0.04f, z * 0.04f) - 0.5f) * 2.4f + (noise(x * 0.3f, z * 0.3f) - 0.5f) * 0.3f;
	h += 0.2f * fsin(x * 0.45f + z * 0.2f + 3 * noise(x * 0.05f, z * 0.05f)) * (m->w[REGION_HOME] + 0.5f * m->w[REGION_KELP]);
	h -= 0.6f * m->w[REGION_KELP];
	h += m->w[REGION_REEF] * (1.2f * noise(x * 0.18f + 7, z * 0.18f) + 0.5f);
	float ridge = 1 - fabsf(2 * noise(x * 0.07f + 3, z * 0.07f + 11) - 1);
	h += m->w[REGION_CANYON] * (5.0f * ridge * ridge * ridge - 1.4f);
	h -= m->w[REGION_DROP] * smoothstepf(26, 56, m->r) * 16.0f;
	float flat = 1 - smoothstepf(6, 13, m->r);
	h += (-0.9f - h) * flat;
	return fminf(h, OCEAN_SURFACE - 1.8f);
}

float ocean_ground(float x, float z)
{
	Mix m = region_mix(x, z);
	return ground_mix(x, z, &m);
}

static Col ground_col(const Mix* m, float h, float slope)
{
	static const uint32_t SAND[REGIONS] = { 0xCFC5A2, 0xA9A684, 0xE2CCB8, 0x6E7C88, 0xA89C88 };
	float r = 0, g = 0, b = 0;
	for (int k = 0; k < REGIONS; k++) {
		Col c = HEXC(SAND[k]);
		r += (c & 255) * m->w[k]; g += ((c >> 8) & 255) * m->w[k]; b += ((c >> 16) & 255) * m->w[k];
	}
	Col c = RGBA((int)r, (int)g, (int)b, 255);
	c = col_lerp(c, HEXC(0x667680), smoothstepf(0.15f, 0.45f, slope));
	return col_lerp(c, HEXC(0x34485A), smoothstepf(-3, -14, h));
}

// ------------------------------------------------------------------ setup

V3 ocean_spawn(float* yaw)
{
	*yaw = 0;
	return v3(0, ocean_ground(0, -2.5f) + 1.6f, -2.5f);
}

static int cell_index(int i, int j) { return (i + OCEAN_CELLS / 2) * OCEAN_CELLS + (j + OCEAN_CELLS / 2); }

static V3 cell_spot(int i, int j, int k)
{
	float x = (i + 0.15f + 0.7f * hashf(i, j, 10 + k)) * OCEAN_CELL;
	float z = (j + 0.15f + 0.7f * hashf(i, j, 20 + k)) * OCEAN_CELL;
	return v3(x, ocean_ground(x, z), z);
}

static bool find_pearl(int cell, V3* p)
{
	int i = cell / OCEAN_CELLS - OCEAN_CELLS / 2, j = cell % OCEAN_CELLS - OCEAN_CELLS / 2;
	V3 c = cell_spot(i, j, 5);
	if (sqrtf(c.x * c.x + c.z * c.z) > OCEAN_RADIUS - 6) return false;
	static const float CHANCE[REGIONS] = { 0.15f, 0.3f, 0.35f, 0.4f, 0.35f };
	if (hashf(i, j, 99) > CHANCE[ocean_region(c.x, c.z)]) return false;
	c.y += 0.3f;
	if (p) *p = c;
	return true;
}

bool ocean_pearl(const Ocean* o, int cell, V3* p)
{
	if (cell < 0 || cell >= OCEAN_CELLS * OCEAN_CELLS || !((o->hasPearl[cell >> 3] >> (cell & 7)) & 1)) return false;
	if (p) *p = o->pearlAt[cell];
	return true;
}

void ocean_init(Ocean* o)
{
	memset(o, 0, sizeof(*o));
	for (int c = 0; c < OCEAN_CELLS * OCEAN_CELLS; c++)
		if (find_pearl(c, &o->pearlAt[c])) { o->total++; o->hasPearl[c >> 3] |= (uint8_t)(1u << (c & 7)); }
	static const struct { float x, z, r, depth; uint32_t body, fin; int n; } S[OCEAN_SCHOOLS] = {
		{ 6, 8, 6, 1.6f, 0xF0C040, 0x4080F0, 10 },    // near home
		{ -4, 40, 9, 3.0f, 0x80E0F0, 0xF0F0F0, 12 },  // kelp
		{ 42, 6, 8, 1.4f, 0xF08050, 0xFFFFFF, 11 },   // reef clownish
		{ 50, -12, 7, 1.2f, 0x9060F0, 0xF0D040, 9 },  // reef royal
		{ -42, 4, 10, 2.5f, 0xC0D0E0, 0x6080A0, 12 }, // canyon silver
		{ 2, -46, 8, -2.0f, 0x60F0D0, 0x2080A0, 10 }, // drop
	};
	for (int k = 0; k < OCEAN_SCHOOLS; k++) {
		School* s = &o->schools[k];
		s->anchor = v3(S[k].x, 0, S[k].z);
		s->radius = S[k].r;
		s->depth = S[k].depth;
		s->speed = 0.9f / S[k].r * (k & 1 ? -1 : 1);
		s->phase = k * 1.7f;
		s->body = HEXC(S[k].body);
		s->fin = HEXC(S[k].fin);
		s->n = S[k].n;
	}
	for (int j = 0; j < OCEAN_MAP; j++)
		for (int i = 0; i < OCEAN_MAP; i++) {
			float x = ((i + 0.5f) / OCEAN_MAP * 2 - 1) * OCEAN_RADIUS * 1.05f;
			float z = (1 - (j + 0.5f) / OCEAN_MAP * 2) * OCEAN_RADIUS * 1.05f; // row 0 = north
			Mix m = region_mix(x, z);
			float h = ground_mix(x, z, &m);
			static const uint32_t MAPC[REGIONS] = { 0xE8D8A8, 0x5FA860, 0xF08AA0, 0x204A78, 0x9A8C7C };
			float r = 0, gg = 0, b = 0;
			for (int k = 0; k < REGIONS; k++) {
				Col mc = HEXC(MAPC[k]);
				r += (mc & 255) * m.w[k]; gg += ((mc >> 8) & 255) * m.w[k]; b += ((mc >> 16) & 255) * m.w[k];
			}
			Col c = col_lerp(RGBA((int)r, (int)gg, (int)b, 255), HEXC(0x0A2A40), clampf((-1.0f - h) / 16.0f, 0, 0.7f));
			if (sqrtf(x * x + z * z) > OCEAN_RADIUS) c = HEXC(0x061830);
			o->map[j * OCEAN_MAP + i] = c;
		}
}

bool ocean_load(Ocean* o, const char* path)
{
	FILE* f = fopen(path, "rb");
	if (!f) return false;
	char magic[4];
	bool ok = fread(magic, 1, 4, f) == 4 && memcmp(magic, "TTO1", 4) == 0 &&
	          fread(o->collected, 1, sizeof(o->collected), f) == sizeof(o->collected);
	fclose(f);
	if (!ok) { memset(o->collected, 0, sizeof(o->collected)); return false; }
	o->pearls = 0;
	for (int c = 0; c < OCEAN_CELLS * OCEAN_CELLS; c++)
		if ((o->collected[c >> 3] >> (c & 7)) & 1 & (o->hasPearl[c >> 3] >> (c & 7))) o->pearls++;
	return true;
}

void ocean_save(Ocean* o, const char* path)
{
	FILE* f = fopen(path, "wb");
	if (!f) return;
	fwrite("TTO1", 1, 4, f);
	fwrite(o->collected, 1, sizeof(o->collected), f);
	fclose(f);
	o->dirty = false;
}

// ------------------------------------------------------------------ play

void ocean_steer(Ocean* o, Mermaid* m, float dt)
{
	(void)o;
	V3 p = m->pos;
	float g = ocean_ground(p.x, p.z);
	float clear = 0.55f + 0.75f * (1 - m->tilt); // upright, her tail hangs lower
	if (p.y < g + clear) m->vel.y += (g + clear - p.y) * 14 * dt;
	if (p.y < g + 0.3f) { m->pos.y = g + 0.3f; if (m->vel.y < 0) m->vel.y = 0; }
	if (p.y > OCEAN_SURFACE - 0.6f) m->vel.y -= (p.y - OCEAN_SURFACE + 0.6f) * 10 * dt;
	float r = sqrtf(p.x * p.x + p.z * p.z);
	if (r > OCEAN_RADIUS - 4) m->vel = v3madd(m->vel, v3(p.x / r, 0, p.z / r), -(r - OCEAN_RADIUS + 4) * 6 * dt);
}

bool ocean_collect(Ocean* o, const Mermaid* m)
{
	int ci = (int)floorf(m->pos.x / OCEAN_CELL), cj = (int)floorf(m->pos.z / OCEAN_CELL);
	for (int i = ci - 1; i <= ci + 1; i++)
		for (int j = cj - 1; j <= cj + 1; j++) {
			if (i < -OCEAN_CELLS / 2 || j < -OCEAN_CELLS / 2 || i >= OCEAN_CELLS / 2 || j >= OCEAN_CELLS / 2) continue;
			int c = cell_index(i, j);
			if ((o->collected[c >> 3] >> (c & 7)) & 1) continue;
			V3 p;
			if (!ocean_pearl(o, c, &p)) continue;
			float d = fminf(v3dist(p, m->pos), fminf(v3dist(p, m->headC), v3dist(p, m->tail.p[m->tail.n / 2])));
			if (d < 0.75f) {
				o->collected[c >> 3] |= (uint8_t)(1u << (c & 7));
				o->pearls++;
				o->dirty = true;
				o->sparkleT = 1.0f;
				o->sparkleAt = p;
				return true;
			}
		}
	return false;
}

void ocean_lighting(Lighting* L, float time, float camY)
{
	float k = clampf((OCEAN_SURFACE - camY) / 22.0f, 0, 1);
	L->sunDir = v3norm(v3(0.3f, -1.0f, -0.25f));
	float sun = 1.0f - 0.65f * k, amb = 1.0f - 0.45f * k;
	L->ambR = 0.6f * amb; L->ambG = 0.68f * amb; L->ambB = 0.76f * amb;
	L->sunR = 0.8f * sun; L->sunG = 0.76f * sun; L->sunB = 0.64f * sun;
	L->fogR = 0.10f + (0.02f - 0.10f) * k;
	L->fogG = 0.40f + (0.10f - 0.40f) * k;
	L->fogB = 0.55f + (0.22f - 0.55f) * k;
	L->fogDensity = 0.12f + 0.04f * k;
	L->time = time;
	L->knee = 0;
}

// ------------------------------------------------------------------ drawing

static Col fog_col(const Frame3D* f, V3 p, Col c, float extra)
{
	const Lighting* L = &f->light;
	float d = v3dist(p, f->cam.eye) * L->fogDensity;
	float fog = clampf(1.0f - 1.0f / (1.0f + d + d * d * 0.5f) + extra, 0, 1);
	return col_lerp(c, RGBA((int)(L->fogR * 255), (int)(L->fogG * 255), (int)(L->fogB * 255), 255), fog);
}

enum { TN = 26 };
#define TCELL 1.6f

static void draw_terrain(Frame3D* f, V3 cam)
{
	int mat = r3_mat(f, TEX_SAND, MODE_MODULATE, PASS_OPAQUE, 0);
	static float H[(TN + 3) * (TN + 3)];
	static Vtx V[(TN + 1) * (TN + 1)];
	float x0 = floorf(cam.x / TCELL) * TCELL - TN / 2 * TCELL, z0 = floorf(cam.z / TCELL) * TCELL - TN / 2 * TCELL;
	// heights and colours only change when the grid moves a whole cell
	static Col A[(TN + 1) * (TN + 1)];
	static V3 N[(TN + 1) * (TN + 1)];
	static float cx0 = 1e9f, cz0 = 1e9f;
	if (x0 != cx0 || z0 != cz0) {
		cx0 = x0; cz0 = z0;
		static Mix M[(TN + 3) * (TN + 3)];
		for (int j = 0; j < TN + 3; j++)
			for (int i = 0; i < TN + 3; i++) {
				float x = x0 + (i - 1) * TCELL, z = z0 + (j - 1) * TCELL;
				M[j * (TN + 3) + i] = region_mix(x, z);
				H[j * (TN + 3) + i] = ground_mix(x, z, &M[j * (TN + 3) + i]);
			}
		for (int j = 0; j <= TN; j++)
			for (int i = 0; i <= TN; i++) {
				int k = (j + 1) * (TN + 3) + (i + 1);
				V3 n = v3norm(v3(H[k - 1] - H[k + 1], 2 * TCELL, H[k - (TN + 3)] - H[k + (TN + 3)]));
				N[j * (TN + 1) + i] = n;
				A[j * (TN + 1) + i] = ground_col(&M[k], H[k], 1 - n.y);
			}
	}
	float rmax = TN / 2 * TCELL;
	for (int j = 0; j <= TN; j++)
		for (int i = 0; i <= TN; i++) {
			int k = (j + 1) * (TN + 3) + (i + 1);
			float x = x0 + i * TCELL, z = z0 + j * TCELL;
			V3 p = v3(x, H[k], z);
			Vtx v = r3_lit(f, p, N[j * (TN + 1) + i], x * 0.55f, z * 0.55f, A[j * (TN + 1) + i], 1, false, FINISH_MATTE);
			float edge = smoothstepf(rmax - 6, rmax - 0.5f, fmaxf(fabsf(x - cam.x), fabsf(z - cam.z)));
			if (edge > 0) v.c = fog_col(f, p, v.c, edge);
			V[j * (TN + 1) + i] = v;
		}
	for (int j = 0; j < TN; j++)
		for (int i = 0; i < TN; i++) {
			int a = j * (TN + 1) + i;
			r3_quad(f, mat, V[a], V[a + 1], V[a + TN + 2], V[a + TN + 1]);
		}
}

static void draw_surface(Frame3D* f, V3 cam, float t)
{
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	enum { S = 10 };
	const float cell = 5.0f;
	float x0 = floorf(cam.x / cell) * cell - S / 2 * cell, z0 = floorf(cam.z / cell) * cell - S / 2 * cell;
	static Vtx V[(S + 1) * (S + 1)];
	for (int j = 0; j <= S; j++)
		for (int i = 0; i <= S; i++) {
			float x = x0 + i * cell, z = z0 + j * cell;
			float w = 0.5f + 0.5f * fsin(x * 0.7f + t * 1.3f) * fcos(z * 0.6f - t * 1.1f);
			V3 p = v3(x, OCEAN_SURFACE + 0.15f * w, z);
			Col c = col_lerp(HEXC(0x5FC8E0), HEXC(0xD8FAFF), w * 0.8f);
			V[j * (S + 1) + i] = vtx(p, 0, 0, fog_col(f, p, c, 0));
		}
	for (int j = 0; j < S; j++)
		for (int i = 0; i < S; i++) {
			int a = j * (S + 1) + i;
			r3_quad(f, mat, V[a], V[a + 1], V[a + S + 2], V[a + S + 1]);
		}
}

// a lumpy rock or coral head
static void draw_blob(Frame3D* f, int mat, V3 c, V3 r, Col col, int seed, int finish)
{
	enum { LA = 4, LO = 7 };
	Vtx V[(LA + 1) * (LO + 1)];
	for (int a = 0; a <= LA; a++) {
		float lat = -0.35f + (PI_F / 2 + 0.35f) * a / LA;
		for (int o = 0; o <= LO; o++) {
			float lon = TAU_F * o / LO;
			float bump = 1 + 0.18f * (hashf(seed, a * 13 + (o % LO), 3) - 0.5f) * (a < LA);
			V3 n = v3(cosf(lat) * sinf(lon), sinf(lat), cosf(lat) * cosf(lon));
			V3 p = v3add(c, v3(n.x * r.x * bump, n.y * r.y * bump, n.z * r.z * bump));
			V[a * (LO + 1) + o] = r3_lit(f, p, n, 0, 0, col, 1, false, finish);
		}
	}
	for (int a = 0; a < LA; a++)
		for (int o = 0; o < LO; o++) {
			int i = a * (LO + 1) + o;
			r3_quad(f, mat, V[i], V[i + 1], V[i + LO + 2], V[i + LO + 1]);
		}
}

static void draw_kelp_strand(Frame3D* f, int mat, V3 base, float height, float phase, float t)
{
	enum { SEG = 6 };
	Vtx L[SEG + 1], R[SEG + 1];
	V3 side = v3norm(v3cross(v3(0, 1, 0), f->cam.fwd));
	for (int k = 0; k <= SEG; k++) {
		float u = (float)k / SEG;
		float sw = fsin(t * 0.7f + phase + u * 2.2f) * u * u * 0.9f;
		V3 p = v3add(base, v3(sw, height * u, fcos(t * 0.6f + phase * 1.3f + u * 1.7f) * u * u * 0.6f));
		float w = 0.2f + 0.08f * fsin(u * 9 + phase);
		V3 n = v3norm(v3add(v3mul(f->cam.fwd, -1), v3(0, 0.8f, 0)));
		Col c = r3_shade(f, p, n, col_lerp(HEXC(0x4E8A40), HEXC(0xB8E070), u), 1, true);
		L[k] = vtx(v3madd(p, side, -w), 0, u * 3, c);
		R[k] = vtx(v3madd(p, side, w), 1, u * 3, c);
	}
	for (int k = 0; k < SEG; k++) r3_quad(f, mat, L[k], R[k], R[k + 1], L[k + 1]);
}

static void draw_coral(Frame3D* f, int mat, V3 base, int seed, Col col)
{
	int branches = 3 + (int)(hashf(seed, 1, 2) * 3);
	for (int b = 0; b < branches; b++) {
		float a = b * 2.4f + hashf(seed, b, 4) * 2;
		float lean = 0.25f + 0.25f * hashf(seed, b, 5), hgt = 0.5f + 0.6f * hashf(seed, b, 6);
		V3 pts[4];
		float r[4] = { 0.07f, 0.06f, 0.045f, 0.02f };
		for (int i = 0; i < 4; i++) {
			float h = hgt * i / 3.0f;
			pts[i] = v3add(base, v3(sinf(a) * lean * h, h, cosf(a) * lean * h));
		}
		r3_tube(f, mat, pts, r, 4, v3(1, 0, 0), 4, col, FINISH_SATIN);
	}
}

static void draw_fan(Frame3D* f, int mat, V3 base, float a, float s, Col col, float t)
{
	V3 side = v3(cosf(a), 0, -sinf(a));
	float sw = fsin(t * 0.9f + a * 3) * 0.08f;
	V3 n = v3norm(v3add(v3cross(side, v3(0, 1, 0)), v3(0, 0.9f, 0))); // fans glow in the light from above
	Vtx c0 = r3_lit(f, base, n, 0.5f, 1, col, 1, true, FINISH_SATIN);
	Vtx l = r3_lit(f, v3add(base, v3add(v3mul(side, -s * 0.8f), v3(n.x * sw, s * 0.9f, n.z * sw))), n, 0, 0, col, 1, true, FINISH_SATIN);
	Vtx m = r3_lit(f, v3add(base, v3(n.x * sw, s * 1.25f, n.z * sw)), n, 0.5f, 0, col, 1, true, FINISH_SATIN);
	Vtx r = r3_lit(f, v3add(base, v3add(v3mul(side, s * 0.8f), v3(n.x * sw, s * 0.9f, n.z * sw))), n, 1, 0, col, 1, true, FINISH_SATIN);
	r3_tri(f, mat, c0, l, m);
	r3_tri(f, mat, c0, m, r);
}

static void draw_arch(Frame3D* f, int mat)
{
	// the grotto's mouth: a rock arch with the way home behind it
	enum { N = 9 };
	V3 pts[N];
	float r[N];
	for (int i = 0; i < N; i++) {
		float a = PI_F * i / (N - 1);
		float x = -cosf(a) * 2.2f, y = sinf(a) * 2.6f;
		pts[i] = v3(x, ocean_ground(x, -5) - 0.3f + y, -5 + 0.2f * sinf(a * 3));
		r[i] = 0.55f + 0.15f * fsin(i * 2.1f);
	}
	r3_tube(f, mat, pts, r, N, v3(0, 0, 1), 6, HEXC(0x6A7A84), FINISH_MATTE);
	draw_blob(f, mat, v3(-2.6f, ocean_ground(-2.6f, -5.5f), -5.5f), v3(1.0f, 0.9f, 0.9f), HEXC(0x5E6E78), 11, FINISH_MATTE);
	draw_blob(f, mat, v3(2.7f, ocean_ground(2.7f, -5.4f), -5.4f), v3(0.9f, 1.0f, 0.8f), HEXC(0x5E6E78), 12, FINISH_MATTE);
	draw_blob(f, mat, v3(0, ocean_ground(0, -6.6f) - 0.2f, -6.6f), v3(3.2f, 2.8f, 1.2f), HEXC(0x55646E), 13, FINISH_MATTE);
}

static void draw_features(const Ocean* o, Frame3D* f, V3 cam, float t)
{
	int rock = r3_mat(f, TEX_SAND, MODE_MODULATE, PASS_OPAQUE, 0);
	int solid = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	int kelp = r3_mat(f, TEX_HAIR_WAVES, MODE_MODULATE, PASS_CUTOUT, 0);
	int glow = r3_mat(f, TEX_GLOW, MODE_MODULATE, PASS_BLEND, 0);
	int pearl = r3_mat(f, TEX_PEARL, MODE_MODULATE, PASS_CUTOUT, 0);
	static const uint32_t CORAL[6] = { 0xF07890, 0xF0A050, 0xC070E0, 0x60D0C0, 0xF0E060, 0xE85060 };
	int ci = (int)floorf(cam.x / OCEAN_CELL), cj = (int)floorf(cam.z / OCEAN_CELL);
	for (int i = ci - 3; i <= ci + 3; i++)
		for (int j = cj - 3; j <= cj + 3; j++) {
			if (i < -OCEAN_CELLS / 2 || j < -OCEAN_CELLS / 2 || i >= OCEAN_CELLS / 2 || j >= OCEAN_CELLS / 2) continue;
			V3 c = cell_spot(i, j, 0);
			float d = v3dist(v3(c.x, 0, c.z), v3(cam.x, 0, cam.z));
			if (d > 26) continue;
			if (sqrtf(c.x * c.x + c.z * c.z) < 9) continue; // keep the arch clear
			int reg = ocean_region(c.x, c.z);
			int seed = cell_index(i, j);
			float h1 = hashf(i, j, 1), h2 = hashf(i, j, 2);
			switch (reg) {
			case REGION_KELP: {
				int n = 5 + (int)(h1 * 4);
				for (int k = 0; k < n && d < 24; k++) {
					V3 b = cell_spot(i, j, 30 + k);
					float top = OCEAN_SURFACE - 0.8f - b.y;
					draw_kelp_strand(f, kelp, b, fminf(top, 3.5f + 4.0f * hashf(i, j, 40 + k)), k * 1.9f + i, t);
				}
				if (h2 < 0.5f && d < 20) draw_blob(f, rock, cell_spot(i, j, 3), v3(0.7f, 0.45f, 0.6f), HEXC(0x6A7468), seed, FINISH_MATTE);
				break;
			}
			case REGION_REEF:
				if (d < 20) {
					for (int k = 0; k < (d < 12 ? 2 : 1); k++) {
						V3 b = cell_spot(i, j, 50 + k);
						draw_blob(f, solid, b, v3(0.55f, 0.35f, 0.5f), HEXC(CORAL[(seed + k) % 6]), seed + k, FINISH_SATIN);
						draw_coral(f, solid, v3add(b, v3(0.3f, 0.2f, 0.1f)), seed * 3 + k, HEXC(CORAL[(seed + k + 2) % 6]));
						draw_fan(f, solid, cell_spot(i, j, 60 + k), h1 * 6 + k, 0.6f + 0.4f * h2, HEXC(CORAL[(seed + k + 4) % 6]), t);
					}
				}
				break;
			case REGION_CANYON:
				if (d < 24) {
					V3 b = cell_spot(i, j, 3);
					float hgt = 1.2f + 2.2f * h1;
					draw_blob(f, rock, b, v3(1.2f, hgt, 1.0f), HEXC(0x5C6A74), seed, FINISH_MATTE);
					draw_blob(f, rock, v3add(b, v3(0.4f, hgt * 0.8f, 0.2f)), v3(0.8f, hgt * 0.5f, 0.7f), HEXC(0x66747E), seed + 5, FINISH_MATTE);
					if (h2 < 0.6f) draw_coral(f, solid, cell_spot(i, j, 51), seed, HEXC(0xF0E0C0));
				}
				break;
			case REGION_DROP: {
				// glowing jellyfish drift over the deep
				V3 b = cell_spot(i, j, 70);
				float y = fminf(OCEAN_SURFACE - 2.0f, fmaxf(b.y + 3.0f, -4.0f)) + fsin(t * 0.6f + seed) * 0.6f;
				V3 p = v3(b.x + fsin(t * 0.2f + seed) * 1.2f, y, b.z);
				float pulse = 0.75f + 0.25f * fsin(t * 2.2f + seed);
				r3_billboard(f, glow, p, 0.9f * pulse, col_alpha(HEXC(0xA0E8FF), 0.45f));
				r3_billboard(f, glow, v3add(p, v3(0, -0.35f, 0)), 0.5f, col_alpha(HEXC(0xE0A0FF), 0.35f));
				if (d < 18) draw_blob(f, rock, cell_spot(i, j, 3), v3(0.8f, 0.5f, 0.7f), HEXC(0x4C5C68), seed, FINISH_MATTE);
				break;
			}
			default:
				if (d < 20) {
					if (h1 < 0.55f) draw_blob(f, rock, cell_spot(i, j, 3), v3(0.6f + h2 * 0.5f, 0.4f, 0.5f + h1 * 0.4f), HEXC(0x7A8288), seed, FINISH_MATTE);
					if (h2 < 0.4f) draw_coral(f, solid, cell_spot(i, j, 51), seed, HEXC(CORAL[seed % 6]));
					if (h2 > 0.6f) draw_fan(f, solid, cell_spot(i, j, 61), h1 * 6, 0.45f, HEXC(0xF0A0C0), t);
				}
				break;
			}
			int pc = seed;
			V3 pp;
			if (!((o->collected[pc >> 3] >> (pc & 7)) & 1) && ocean_pearl(o, pc, &pp) && d < 24) {
				float bob = fsin(t * 1.8f + seed) * 0.06f;
				pp.y += bob;
				r3_billboard(f, glow, pp, 0.7f + 0.15f * fsin(t * 3 + seed), col_alpha(HEXC(0xFFF0FA), 0.6f));
				r3_billboard(f, pearl, pp, 0.13f, HEXC(0xFFF8FC));
				draw_blob(f, solid, v3(pp.x, pp.y - 0.36f - bob, pp.z), v3(0.32f, 0.08f, 0.26f), HEXC(0xF2C6D6), seed, FINISH_PEARL);
			}
		}
}

static void draw_fish(const Ocean* o, Frame3D* f, float t, V3 player)
{
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	for (int k = 0; k < OCEAN_SCHOOLS; k++) {
		const School* s = &o->schools[k];
		float a = s->phase + t * s->speed;
		V3 centre = v3(s->anchor.x + sinf(a) * s->radius, 0, s->anchor.z + cosf(a) * s->radius);
		centre.y = fmaxf(ocean_ground(centre.x, centre.z) + 1.0f, ocean_ground(s->anchor.x, s->anchor.z) + s->depth) + fsin(t * 0.4f + k) * 0.5f;
		centre.y = fminf(centre.y, OCEAN_SURFACE - 1.0f);
		if (v3dist(centre, f->cam.eye) > 28) continue;
		V3 head = v3norm(v3(cosf(a) * (s->speed > 0 ? 1 : -1), 0, -sinf(a) * (s->speed > 0 ? 1 : -1)));
		for (int i = 0; i < s->n; i++) {
			V3 off = v3((hashf(k, i, 1) - 0.5f) * 2.2f, (hashf(k, i, 2) - 0.5f) * 1.0f, (hashf(k, i, 3) - 0.5f) * 2.2f);
			off = v3add(off, v3(fsin(t * 1.3f + i) * 0.15f, fsin(t * 0.9f + i * 2) * 0.1f, fcos(t * 1.1f + i) * 0.15f));
			V3 p = v3add(centre, off);
			// scatter from the mermaid
			V3 away = v3sub(p, player);
			float dd = v3len(away);
			if (dd < 3.0f && dd > 1e-3f) p = v3madd(p, away, (3.0f - dd) / dd * 0.8f);
			float sc = 0.7f + 0.5f * hashf(k, i, 4);
			V3 up = v3(0, 1, 0);
			V3 side = v3cross(head, up);
			float wig = fsin(t * 9 + i * 1.3f) * 0.05f * sc;
			V3 nose = v3madd(p, head, 0.13f * sc), tailJ = v3madd(p, head, -0.1f * sc);
			Col cb = r3_shade(f, p, side, s->body, 1, true), cf = r3_shade(f, p, side, s->fin, 1, true);
			Vtx vn = vtx(nose, 0, 0, cb), vt = vtx(tailJ, 0, 0, cb);
			Vtx vu = vtx(v3madd(p, up, 0.055f * sc), 0, 0, cb), vd = vtx(v3madd(p, up, -0.045f * sc), 0, 0, cf);
			r3_quad(f, mat, vn, vu, vt, vd);
			V3 tb = v3madd(v3madd(tailJ, head, -0.09f * sc), side, wig);
			r3_tri(f, mat, vt, vtx(v3madd(tb, up, 0.06f * sc), 0, 0, cf), vtx(v3madd(tb, up, -0.06f * sc), 0, 0, cf));
		}
	}
}

static void draw_shafts(Frame3D* f, V3 cam, float t)
{
	int mat = r3_mat(f, TEX_GLOW, MODE_MODULATE, PASS_BLEND, 0);
	const float G = 7.0f;
	int ci = (int)floorf(cam.x / G), cj = (int)floorf(cam.z / G);
	float depthFade = clampf(1 - (OCEAN_SURFACE - cam.y) / 20.0f, 0.2f, 1);
	for (int i = ci - 1; i <= ci + 1; i++)
		for (int j = cj - 1; j <= cj + 1; j++) {
			float x = (i + hashf(i, j, 80)) * G, z = (j + hashf(i, j, 81)) * G;
			float a = (0.07f + 0.05f * (0.5f + 0.5f * fsin(t * 0.5f + i * 2.1f + j))) * depthFade;
			V3 top = v3(x + 1.5f, OCEAN_SURFACE, z - 1.0f);
			V3 bot = v3(x, fmaxf(ocean_ground(x, z), OCEAN_SURFACE - 14), z);
			V3 d = v3norm(v3sub(bot, top));
			V3 w = v3norm(v3cross(d, f->cam.fwd));
			Col ct = col_alpha(HEXC(0xF4FFF8), a), cb = col_alpha(HEXC(0xF4FFF8), 0);
			r3_quad(f, mat, vtx(v3madd(top, w, -0.4f), 0, 0.5f, ct), vtx(v3madd(top, w, 0.4f), 1, 0.5f, ct),
			        vtx(v3madd(bot, w, 1.3f), 1, 0.5f, cb), vtx(v3madd(bot, w, -1.3f), 0, 0.5f, cb));
		}
}

void ocean_draw(const Ocean* o, Frame3D* f, float time, V3 player)
{
	V3 cam = f->cam.eye;
	draw_surface(f, cam, time);
	draw_terrain(f, cam);
	if (v3dist(cam, v3(0, 0, -5)) < 30) draw_arch(f, r3_mat(f, TEX_SAND, MODE_MODULATE, PASS_OPAQUE, 0));
	draw_features(o, f, cam, time);
	draw_fish(o, f, time, player);
	draw_shafts(f, cam, time);
	if (o->sparkleT > 0) {
		int glow = r3_mat(f, TEX_GLOW, MODE_MODULATE, PASS_BLEND, 0);
		float k = o->sparkleT;
		r3_billboard(f, glow, o->sparkleAt, 0.5f + (1 - k) * 2.0f, col_alpha(HEXC(0xFFF4FA), k * 0.8f));
	}
}
