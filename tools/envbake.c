// envbake.c - turn a big textured scene model (Tripo .obj + basecolor) into a
// level for Tail Twins: a simplified mesh the 3DS can draw every frame, its
// own fresh texture atlas baked from the original texture, soft lighting baked
// into the vertex colours, and a height grid so characters can walk on it.
//
// build: gcc -O3 -march=native -o envbake tools/envbake.c -lm
// usage: envbake in.obj texture.rgb texW texH out.bin targetTris atlasSize grid [cutBackdrop]
//   texture.rgb : raw 8-bit RGB pixels of the basecolor image (top row first)
//   out.bin     : "TTE1" file, see source/level.c
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { double x, y, z; } D3;
static D3 d3(double x, double y, double z) { D3 r = { x, y, z }; return r; }
static D3 add(D3 a, D3 b) { return d3(a.x + b.x, a.y + b.y, a.z + b.z); }
static D3 sub(D3 a, D3 b) { return d3(a.x - b.x, a.y - b.y, a.z - b.z); }
static D3 mul(D3 a, double s) { return d3(a.x * s, a.y * s, a.z * s); }
static double dot(D3 a, D3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static D3 cross(D3 a, D3 b) { return d3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static double len(D3 a) { return sqrt(dot(a, a)); }
static D3 nrm(D3 a) { double l = len(a); return l > 1e-20 ? mul(a, 1 / l) : d3(0, 1, 0); }

static void* xalloc(size_t n) { void* p = calloc(1, n ? n : 1); if (!p) { fprintf(stderr, "out of memory\n"); exit(1); } return p; }

// ---------------------------------------------------------------- original
static int onv, ont, onf;
static D3* OP;          // positions
static double* OT;      // uvs (v already flipped to top-left origin)
static int (*OF)[6];    // tris: 3 position ids, 3 uv ids
static D3* OFN;         // face normals
static uint8_t* tex; static int texW, texH;

static void load_obj(const char* path)
{
	FILE* f = fopen(path, "r");
	if (!f) { perror(path); exit(1); }
	int cp = 1 << 16, ct = 1 << 16, cf = 1 << 16;
	OP = xalloc(sizeof(D3) * cp); OT = xalloc(16 * ct); OF = xalloc(sizeof(*OF) * cf);
	char line[1024];
	while (fgets(line, sizeof line, f)) {
		if (line[0] == 'v' && line[1] == ' ') {
			if (onv == cp) OP = realloc(OP, sizeof(D3) * (cp *= 2));
			sscanf(line + 2, "%lf %lf %lf", &OP[onv].x, &OP[onv].y, &OP[onv].z); onv++;
		} else if (line[0] == 'v' && line[1] == 't') {
			if (ont == ct) OT = realloc(OT, 16 * (ct *= 2));
			sscanf(line + 3, "%lf %lf", &OT[ont * 2], &OT[ont * 2 + 1]); OT[ont * 2 + 1] = 1 - OT[ont * 2 + 1]; ont++;
		} else if (line[0] == 'f' && line[1] == ' ') {
			int vi[32], ti[32], n = 0; char* s = line + 2;
			while (*s && n < 32) {
				while (*s == ' ' || *s == '\t') s++;
				if (*s < '0' || *s > '9') break;
				int a = 0, b = 0; sscanf(s, "%d/%d", &a, &b);
				vi[n] = a - 1; ti[n] = b - 1; n++;
				while (*s && *s != ' ' && *s != '\n' && *s != '\r') s++;
			}
			for (int k = 1; k + 1 < n; k++) {
				if (onf == cf) OF = realloc(OF, sizeof(*OF) * (cf *= 2));
				int* t = OF[onf++]; t[0] = vi[0]; t[1] = vi[k]; t[2] = vi[k + 1]; t[3] = ti[0]; t[4] = ti[k]; t[5] = ti[k + 1];
			}
		}
	}
	fclose(f);
	OFN = xalloc(sizeof(D3) * onf);
	for (int i = 0; i < onf; i++) OFN[i] = nrm(cross(sub(OP[OF[i][1]], OP[OF[i][0]]), sub(OP[OF[i][2]], OP[OF[i][0]])));
}

static void tex_sample(double u, double v, double rgb[3])
{
	u -= floor(u); v -= floor(v);
	double x = u * texW - 0.5, y = v * texH - 0.5;
	int x0 = (int)floor(x), y0 = (int)floor(y);
	double fx = x - x0, fy = y - y0;
	for (int c = 0; c < 3; c++) rgb[c] = 0;
	for (int k = 0; k < 4; k++) {
		int xx = x0 + (k & 1), yy = y0 + (k >> 1);
		xx = xx < 0 ? 0 : xx >= texW ? texW - 1 : xx;
		yy = yy < 0 ? 0 : yy >= texH ? texH - 1 : yy;
		double w = ((k & 1) ? fx : 1 - fx) * ((k >> 1) ? fy : 1 - fy);
		const uint8_t* p = tex + ((size_t)yy * texW + xx) * 3;
		for (int c = 0; c < 3; c++) rgb[c] += p[c] * w;
	}
}

// ---------------------------------------------------------------- spatial grid over triangles
typedef struct {
	D3 lo; double cell; int nx, ny, nz;
	int* start; int* items;
} Grid;

static void tri_bounds(D3 a, D3 b, D3 c, D3* lo, D3* hi)
{
	*lo = d3(fmin(a.x, fmin(b.x, c.x)), fmin(a.y, fmin(b.y, c.y)), fmin(a.z, fmin(b.z, c.z)));
	*hi = d3(fmax(a.x, fmax(b.x, c.x)), fmax(a.y, fmax(b.y, c.y)), fmax(a.z, fmax(b.z, c.z)));
}


static void grid_build(Grid* g, int n, const D3* P, const int* tri, int stride, const uint8_t* alive, double cell)
{
	D3 lo = d3(1e30, 1e30, 1e30), hi = d3(-1e30, -1e30, -1e30);
	for (int i = 0; i < n; i++) {
		if (alive && !alive[i]) continue;
		for (int k = 0; k < 3; k++) {
			D3 p = P[tri[i * stride + k]];
			lo = d3(fmin(lo.x, p.x), fmin(lo.y, p.y), fmin(lo.z, p.z));
			hi = d3(fmax(hi.x, p.x), fmax(hi.y, p.y), fmax(hi.z, p.z));
		}
	}
	g->lo = sub(lo, d3(cell, cell, cell)); g->cell = cell;
	g->nx = (int)((hi.x - g->lo.x) / cell) + 2; g->ny = (int)((hi.y - g->lo.y) / cell) + 2; g->nz = (int)((hi.z - g->lo.z) / cell) + 2;
	size_t nc = (size_t)g->nx * g->ny * g->nz;
	int* cnt = xalloc(sizeof(int) * (nc + 1));
	for (int pass = 0; pass < 2; pass++) {
		if (pass) {
			g->start = xalloc(sizeof(int) * (nc + 1));
			for (size_t c = 0; c < nc; c++) g->start[c + 1] = g->start[c] + cnt[c];
			g->items = xalloc(sizeof(int) * (g->start[nc] + 1));
			memset(cnt, 0, sizeof(int) * nc);
		}
		for (int i = 0; i < n; i++) {
			if (alive && !alive[i]) continue;
			D3 a, b;
			tri_bounds(P[tri[i * stride]], P[tri[i * stride + 1]], P[tri[i * stride + 2]], &a, &b);
			int x0 = (int)((a.x - g->lo.x) / cell), x1 = (int)((b.x - g->lo.x) / cell);
			int y0 = (int)((a.y - g->lo.y) / cell), y1 = (int)((b.y - g->lo.y) / cell);
			int z0 = (int)((a.z - g->lo.z) / cell), z1 = (int)((b.z - g->lo.z) / cell);
			for (int z = z0; z <= z1; z++) for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
				size_t c = ((size_t)z * g->ny + y) * g->nx + x;
				if (pass) g->items[g->start[c] + cnt[c]] = i;
				cnt[c]++;
			}
		}
	}
	free(cnt);
}

// closest point on triangle (Ericson), returns barycentrics
static D3 closest_tri(D3 p, D3 a, D3 b, D3 c, double* u, double* v, double* w)
{
	D3 ab = sub(b, a), ac = sub(c, a), ap = sub(p, a);
	double d1 = dot(ab, ap), d2 = dot(ac, ap);
	if (d1 <= 0 && d2 <= 0) { *u = 1; *v = 0; *w = 0; return a; }
	D3 bp = sub(p, b); double d3_ = dot(ab, bp), d4 = dot(ac, bp);
	if (d3_ >= 0 && d4 <= d3_) { *u = 0; *v = 1; *w = 0; return b; }
	double vc = d1 * d4 - d3_ * d2;
	if (vc <= 0 && d1 >= 0 && d3_ <= 0) { double t = d1 / (d1 - d3_); *u = 1 - t; *v = t; *w = 0; return add(a, mul(ab, t)); }
	D3 cp = sub(p, c); double d5 = dot(ab, cp), d6 = dot(ac, cp);
	if (d6 >= 0 && d5 <= d6) { *u = 0; *v = 0; *w = 1; return c; }
	double vb = d5 * d2 - d1 * d6;
	if (vb <= 0 && d2 >= 0 && d6 <= 0) { double t = d2 / (d2 - d6); *u = 1 - t; *v = 0; *w = t; return add(a, mul(ac, t)); }
	double va = d3_ * d6 - d5 * d4;
	if (va <= 0 && (d4 - d3_) >= 0 && (d5 - d6) >= 0) {
		double t = (d4 - d3_) / ((d4 - d3_) + (d5 - d6)); *u = 0; *v = 1 - t; *w = t; return add(b, mul(sub(c, b), t));
	}
	double den = 1 / (va + vb + vc), vv = vb * den, ww = vc * den;
	*u = 1 - vv - ww; *v = vv; *w = ww;
	return add(a, add(mul(ab, vv), mul(ac, ww)));
}

// ---------------------------------------------------------------- simplification (quadric error)
typedef struct { double q[10]; } Quad;
static void quad_add_plane(Quad* Q, D3 n, double d, double w)
{
	double a = n.x, b = n.y, c = n.z;
	double* q = Q->q;
	q[0] += w * a * a; q[1] += w * a * b; q[2] += w * a * c; q[3] += w * a * d;
	q[4] += w * b * b; q[5] += w * b * c; q[6] += w * b * d;
	q[7] += w * c * c; q[8] += w * c * d; q[9] += w * d * d;
}
static double quad_eval(const Quad* Q, D3 p)
{
	const double* q = Q->q;
	double x = p.x, y = p.y, z = p.z;
	return q[0] * x * x + 2 * q[1] * x * y + 2 * q[2] * x * z + 2 * q[3] * x + q[4] * y * y + 2 * q[5] * y * z + 2 * q[6] * y +
	       q[7] * z * z + 2 * q[8] * z + q[9];
}

static int nv, nf;
static D3* P;
static int (*FV)[3];
static uint8_t* falive;
static uint8_t* valive;
static Quad* VQ;
static int* stamp;
// vertex -> faces adjacency (growable lists)
static int** vf; static int* vfn; static int* vfc;
static void vf_add(int v, int f)
{
	if (vfn[v] == vfc[v]) { vfc[v] = vfc[v] ? vfc[v] * 2 : 8; vf[v] = realloc(vf[v], sizeof(int) * vfc[v]); }
	vf[v][vfn[v]++] = f;
}

typedef struct { double cost; int a, b, sa, sb; D3 p; } Edge;
static Edge* heap; static int hn, hc;
static void hpush(Edge e)
{
	if (hn == hc) { hc = hc ? hc * 2 : 1024; heap = realloc(heap, sizeof(Edge) * hc); }
	int i = hn++;
	while (i > 0) { int p = (i - 1) / 2; if (heap[p].cost <= e.cost) break; heap[i] = heap[p]; i = p; }
	heap[i] = e;
}
static Edge hpop(void)
{
	Edge top = heap[0], e = heap[--hn];
	int i = 0;
	for (;;) {
		int c = 2 * i + 1;
		if (c >= hn) break;
		if (c + 1 < hn && heap[c + 1].cost < heap[c].cost) c++;
		if (e.cost <= heap[c].cost) break;
		heap[i] = heap[c]; i = c;
	}
	if (hn) heap[i] = e;
	return top;
}

static int solve3(const double m[9], const double b[3], double x[3])
{
	double det = m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]);
	if (fabs(det) < 1e-12) return 0;
	double id = 1 / det;
	x[0] = id * (b[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (b[1] * m[8] - m[5] * b[2]) + m[2] * (b[1] * m[7] - m[4] * b[2]));
	x[1] = id * (m[0] * (b[1] * m[8] - m[5] * b[2]) - b[0] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * b[2] - b[1] * m[6]));
	x[2] = id * (m[0] * (m[4] * b[2] - b[1] * m[7]) - m[1] * (m[3] * b[2] - b[1] * m[6]) + b[0] * (m[3] * m[7] - m[4] * m[6]));
	return 1;
}

static Edge make_edge(int a, int b)
{
	Quad Q;
	for (int k = 0; k < 10; k++) Q.q[k] = VQ[a].q[k] + VQ[b].q[k];
	Edge e; e.a = a; e.b = b; e.sa = stamp[a]; e.sb = stamp[b];
	double m[9] = { Q.q[0], Q.q[1], Q.q[2], Q.q[1], Q.q[4], Q.q[5], Q.q[2], Q.q[5], Q.q[7] };
	double rhs[3] = { -Q.q[3], -Q.q[6], -Q.q[8] }, x[3];
	D3 mid = mul(add(P[a], P[b]), 0.5);
	D3 best = mid; double bc = quad_eval(&Q, mid);
	if (solve3(m, rhs, x)) {
		D3 o = d3(x[0], x[1], x[2]);
		// only trust the optimum if it stays near the edge
		if (len(sub(o, mid)) < 2 * len(sub(P[a], P[b])) + 1e-9) { double c = quad_eval(&Q, o); if (c < bc) { bc = c; best = o; } }
	}
	double ca = quad_eval(&Q, P[a]), cb = quad_eval(&Q, P[b]);
	if (ca < bc) { bc = ca; best = P[a]; }
	if (cb < bc) { bc = cb; best = P[b]; }
	e.cost = bc; e.p = best;
	return e;
}

static int* mark; static int markId;

static int collapse_ok(int a, int b, D3 np)
{
	// link condition: shared neighbours == faces on the edge
	markId++;
	int shared = 0, edgeFaces = 0;
	for (int i = 0; i < vfn[a]; i++) {
		int f = vf[a][i];
		if (!falive[f]) continue;
		for (int k = 0; k < 3; k++) if (FV[f][k] != a) mark[FV[f][k]] = markId;
	}
	markId++;
	int mb = markId;
	for (int i = 0; i < vfn[b]; i++) {
		int f = vf[b][i];
		if (!falive[f]) continue;
		int hasA = 0;
		for (int k = 0; k < 3; k++) if (FV[f][k] == a) hasA = 1;
		edgeFaces += hasA;
		for (int k = 0; k < 3; k++) {
			int v = FV[f][k];
			if (v == b) continue;
			if (mark[v] == mb - 1) { shared++; mark[v] = mb; }
		}
	}
	if (shared != edgeFaces) return 0;
	// no face may flip or become a sliver
	for (int pass = 0; pass < 2; pass++) {
		int v = pass ? b : a, o = pass ? a : b;
		for (int i = 0; i < vfn[v]; i++) {
			int f = vf[v][i];
			if (!falive[f]) continue;
			int hasO = 0;
			for (int k = 0; k < 3; k++) if (FV[f][k] == o) hasO = 1;
			if (hasO) continue;
			D3 q[3];
			for (int k = 0; k < 3; k++) q[k] = FV[f][k] == v ? np : P[FV[f][k]];
			D3 n0 = cross(sub(P[FV[f][1]], P[FV[f][0]]), sub(P[FV[f][2]], P[FV[f][0]]));
			D3 n1 = cross(sub(q[1], q[0]), sub(q[2], q[0]));
			double l1 = len(n1);
			if (l1 < 1e-14) return 0;
			if (dot(nrm(n0), mul(n1, 1 / l1)) < 0.3) return 0;
			// sliver check: area vs longest edge
			double e0 = len(sub(q[1], q[0])), e1 = len(sub(q[2], q[1])), e2 = len(sub(q[0], q[2]));
			double me = fmax(e0, fmax(e1, e2));
			if (l1 / (me * me + 1e-20) < 0.02) return 0;
		}
	}
	return 1;
}

static void push_edges_of(int a)
{
	markId++;
	for (int i = 0; i < vfn[a]; i++) {
		int f = vf[a][i];
		if (!falive[f]) continue;
		for (int k = 0; k < 3; k++) {
			int v = FV[f][k];
			if (v == a || mark[v] == markId) continue;
			mark[v] = markId;
			hpush(make_edge(a, v));
		}
	}
}

static void simplify(int target)
{
	VQ = xalloc(sizeof(Quad) * nv);
	stamp = xalloc(sizeof(int) * nv);
	mark = xalloc(sizeof(int) * nv);
	vf = xalloc(sizeof(int*) * nv); vfn = xalloc(sizeof(int) * nv); vfc = xalloc(sizeof(int) * nv);
	for (int f = 0; f < nf; f++) {
		if (!falive[f]) continue;
		D3 n = cross(sub(P[FV[f][1]], P[FV[f][0]]), sub(P[FV[f][2]], P[FV[f][0]]));
		double area = len(n) * 0.5;
		n = nrm(n);
		double d = -dot(n, P[FV[f][0]]);
		for (int k = 0; k < 3; k++) { quad_add_plane(&VQ[FV[f][k]], n, d, area); vf_add(FV[f][k], f); }
	}
	// keep open borders (cliff edges, cut planes) from shrinking: a steep wall
	// plane along every boundary edge
	for (int f = 0; f < nf; f++) {
		if (!falive[f]) continue;
		for (int k = 0; k < 3; k++) {
			int a = FV[f][k], b = FV[f][(k + 1) % 3], cnt = 0;
			for (int i = 0; i < vfn[a]; i++) {
				int g = vf[a][i];
				for (int j = 0; j < 3; j++) if (FV[g][j] == b) cnt++;
			}
			if (cnt != 1) continue;
			D3 e = sub(P[b], P[a]);
			D3 fn = nrm(cross(sub(P[FV[f][1]], P[FV[f][0]]), sub(P[FV[f][2]], P[FV[f][0]])));
			D3 n = nrm(cross(e, fn));
			double w = dot(e, e) * 8;
			quad_add_plane(&VQ[a], n, -dot(n, P[a]), w);
			quad_add_plane(&VQ[b], n, -dot(n, P[a]), w);
		}
	}
	valive = xalloc(nv);
	for (int f = 0; f < nf; f++) if (falive[f]) for (int k = 0; k < 3; k++) valive[FV[f][k]] = 1;
	for (int v = 0; v < nv; v++) if (valive[v]) push_edges_of(v);
	int alive = 0;
	for (int f = 0; f < nf; f++) alive += falive[f];
	while (alive > target && hn) {
		Edge e = hpop();
		if (!valive[e.a] || !valive[e.b] || stamp[e.a] != e.sa || stamp[e.b] != e.sb) continue;
		if (!collapse_ok(e.a, e.b, e.p)) continue;
		int a = e.a, b = e.b;
		P[a] = e.p;
		for (int k = 0; k < 10; k++) VQ[a].q[k] += VQ[b].q[k];
		for (int i = 0; i < vfn[b]; i++) {
			int f = vf[b][i];
			if (!falive[f]) continue;
			int hasA = 0;
			for (int k = 0; k < 3; k++) if (FV[f][k] == a) hasA = 1;
			if (hasA) { falive[f] = 0; alive--; continue; }
			for (int k = 0; k < 3; k++) if (FV[f][k] == b) FV[f][k] = a;
			vf_add(a, f);
		}
		valive[b] = 0;
		stamp[a]++; stamp[b]++;
		push_edges_of(a);
	}
	fprintf(stderr, "simplified to %d triangles\n", alive);
}

// ---------------------------------------------------------------- main bake
static float frand(uint32_t* s) { *s = *s * 1664525u + 1013904223u; return (*s >> 8) / 16777216.0f; }

static Grid G; // over the simplified mesh, for ray casts
static int* gmark; static int gmarkId;

static int ray_hit(D3 o, D3 d, double maxT, int skipF)
{
	double step = G.cell * 0.5;
	gmarkId++;
	for (double t = 0; t <= maxT + G.cell; t += step) {
		D3 p = add(o, mul(d, t));
		int x = (int)((p.x - G.lo.x) / G.cell), y = (int)((p.y - G.lo.y) / G.cell), z = (int)((p.z - G.lo.z) / G.cell);
		if (x < 0 || y < 0 || z < 0 || x >= G.nx || y >= G.ny || z >= G.nz) return 0;
		size_t c = ((size_t)z * G.ny + y) * G.nx + x;
		for (int i = G.start[c]; i < G.start[c + 1]; i++) {
			int f = G.items[i];
			if (f == skipF || gmark[f] == gmarkId) continue;
			gmark[f] = gmarkId;
			D3 A = P[FV[f][0]], e1 = sub(P[FV[f][1]], A), e2 = sub(P[FV[f][2]], A);
			D3 h = cross(d, e2); double det = dot(e1, h);
			if (fabs(det) < 1e-14) continue;
			double inv = 1 / det; D3 s = sub(o, A);
			double u = dot(s, h) * inv; if (u < 0 || u > 1) continue;
			D3 q = cross(s, e1); double v = dot(d, q) * inv; if (v < 0 || u + v > 1) continue;
			double tt = dot(e2, q) * inv;
			if (tt > 1e-6 && tt < maxT) return 1;
		}
	}
	return 0;
}

int main(int argc, char** argv)
{
	if (argc < 9) { fprintf(stderr, "usage: envbake in.obj tex.rgb W H out.bin targetTris atlas grid [cutBackdrop]\n"); return 1; }
	load_obj(argv[1]);
	texW = atoi(argv[3]); texH = atoi(argv[4]);
	tex = xalloc((size_t)texW * texH * 3);
	FILE* tf = fopen(argv[2], "rb");
	if (!tf || fread(tex, 1, (size_t)texW * texH * 3, tf) != (size_t)texW * texH * 3) { fprintf(stderr, "bad texture\n"); return 1; }
	fclose(tf);
	int target = atoi(argv[6]), A = atoi(argv[7]), GN = atoi(argv[8]);
	int cutBackdrop = argc > 9 ? atoi(argv[9]) : 0;
	fprintf(stderr, "loaded %d verts, %d tris\n", onv, onf);

	// ---- the working copy, welded on position
	nv = onv; nf = onf;
	P = xalloc(sizeof(D3) * nv); memcpy(P, OP, sizeof(D3) * nv);
	FV = xalloc(sizeof(*FV) * nf); falive = xalloc(nf);
	D3 blo = d3(1e30, 1e30, 1e30), bhi = d3(-1e30, -1e30, -1e30);
	for (int v = 0; v < nv; v++) { blo = d3(fmin(blo.x, P[v].x), fmin(blo.y, P[v].y), fmin(blo.z, P[v].z)); bhi = d3(fmax(bhi.x, P[v].x), fmax(bhi.y, P[v].y), fmax(bhi.z, P[v].z)); }
	{
		// weld duplicate positions so the simplifier sees one surface
		int* remap = xalloc(sizeof(int) * nv);
		int hsz = 1; while (hsz < nv * 2) hsz <<= 1;
		int* ht = xalloc(sizeof(int) * hsz); memset(ht, -1, sizeof(int) * hsz);
		for (int v = 0; v < nv; v++) {
			long kx = lround(P[v].x * 1e5), ky = lround(P[v].y * 1e5), kz = lround(P[v].z * 1e5);
			uint64_t h = (uint64_t)(kx * 73856093L) ^ (uint64_t)(ky * 19349663L) ^ (uint64_t)(kz * 83492791L);
			int s = (int)(h & (hsz - 1));
			remap[v] = v;
			while (ht[s] >= 0) {
				int o = ht[s];
				if (lround(P[o].x * 1e5) == kx && lround(P[o].y * 1e5) == ky && lround(P[o].z * 1e5) == kz) { remap[v] = o; break; }
				s = (s + 1) & (hsz - 1);
			}
			if (remap[v] == v) ht[s] = v;
		}
		int cut = 0;
		for (int f = 0; f < nf; f++) {
			for (int k = 0; k < 3; k++) FV[f][k] = remap[OF[f][k]];
			falive[f] = FV[f][0] != FV[f][1] && FV[f][1] != FV[f][2] && FV[f][0] != FV[f][2];
			if (cutBackdrop && falive[f]) {
				// large flat cards standing on the model's outer bounds are backdrops
				D3 n = OFN[f], c = mul(add(add(OP[OF[f][0]], OP[OF[f][1]]), OP[OF[f][2]]), 1.0 / 3);
				double area = len(cross(sub(OP[OF[f][1]], OP[OF[f][0]]), sub(OP[OF[f][2]], OP[OF[f][0]]))) * 0.5;
				double e = 0.02 * (bhi.x - blo.x);
				int onSide = (fabs(n.z) > 0.9 && (c.z < blo.z + e || c.z > bhi.z - e)) || (fabs(n.x) > 0.9 && (c.x < blo.x + e || c.x > bhi.x - e));
				if (onSide && area > 1e-4) { falive[f] = 0; cut++; }
			}
		}
		fprintf(stderr, "cut %d backdrop triangles\n", cut);
		free(ht); free(remap);
	}
	simplify(target);

	// ---- the simplified triangles
	int nt = 0;
	int* T = xalloc(sizeof(int) * nf);
	for (int f = 0; f < nf; f++) if (falive[f]) T[nt++] = f;
	D3* FN = xalloc(sizeof(D3) * nf);
	double* FA = xalloc(sizeof(double) * nf);
	for (int i = 0; i < nt; i++) {
		int f = T[i];
		D3 n = cross(sub(P[FV[f][1]], P[FV[f][0]]), sub(P[FV[f][2]], P[FV[f][0]]));
		FA[f] = len(n) * 0.5; FN[f] = nrm(n);
	}
	// corner normals: smooth across gentle bends, crisp at sharp edges
	D3* CN = xalloc(sizeof(D3) * nt * 3);
	for (int i = 0; i < nt; i++) {
		int f = T[i];
		for (int k = 0; k < 3; k++) {
			int v = FV[f][k];
			D3 acc = d3(0, 0, 0);
			for (int j = 0; j < vfn[v]; j++) {
				int g = vf[v][j];
				if (!falive[g]) continue;
				int has = 0;
				for (int q = 0; q < 3; q++) if (FV[g][q] == v) has = 1;
				if (!has) continue;
				if (dot(FN[g], FN[f]) > 0.6) acc = add(acc, mul(FN[g], FA[g]));
			}
			CN[i * 3 + k] = nrm(len(acc) > 0 ? acc : FN[f]);
		}
	}

	// ---- atlas: every triangle gets a half of a square cell sized to its area
	// (two triangles share a cell), shelf-packed into an A x A texture
	double totalArea = 0;
	for (int i = 0; i < nt; i++) totalArea += FA[T[i]];
	int* order = xalloc(sizeof(int) * nt);
	for (int i = 0; i < nt; i++) order[i] = i;
	// sort by area, largest first (simple shell sort on keys)
	for (int gap = nt / 2; gap > 0; gap /= 2)
		for (int i = gap; i < nt; i++) {
			int t = order[i], j = i;
			while (j >= gap && FA[T[order[j - gap]]] < FA[T[t]]) { order[j] = order[j - gap]; j -= gap; }
			order[j] = t;
		}
	int* cellX = xalloc(sizeof(int) * nt); int* cellY = xalloc(sizeof(int) * nt); int* cellS = xalloc(sizeof(int) * nt); int* half = xalloc(sizeof(int) * nt);
	double scale = 1.6 * sqrt((double)A * A * 0.5 / totalArea); // texels per unit length: start high, shrink until it fits
	for (int tries = 0; tries < 200; tries++) {
		int x = 0, y = 0, rowH = 0, okFit = 1;
		for (int k = 0; k < nt; k += 2) {
			int i = order[k];
			// a right triangle of leg s holds area s^2/2; the triangle itself
			// is stretched into it, so size the leg from its area
			int s = (int)ceil(sqrt(2 * FA[T[i]]) * scale) + 2;
			if (s < 4) s = 4;
			if (s > A / 4) s = A / 4;
			if (x + s > A) { x = 0; y += rowH; rowH = 0; }
			if (y + s > A) { okFit = 0; break; }
			cellX[i] = x; cellY[i] = y; cellS[i] = s; half[i] = 0;
			if (k + 1 < nt) { int j = order[k + 1]; cellX[j] = x; cellY[j] = y; cellS[j] = s; half[j] = 1; }
			x += s; if (s > rowH) rowH = s;
		}
		if (okFit) {
			fprintf(stderr, "atlas scale %.1f texels/unit (try %d)\n", scale, tries);
			break;
		}
		scale *= 0.985;
	}
	// UVs of each corner within its cell. Half 0: (0,0),(1,0),(0,1) ; half 1: (1,1),(0,1),(1,0)
	// with a 1.5 texel inset so filtering never reaches the neighbour
	float* UV = xalloc(sizeof(float) * nt * 6);
	for (int i = 0; i < nt; i++) {
		double s = cellS[i], in = 1.5, hi = s - in - 1.0;
		double cx[3], cy[3];
		if (!half[i]) { cx[0] = in; cy[0] = in; cx[1] = hi; cy[1] = in; cx[2] = in; cy[2] = hi; }
		else { cx[0] = s - in; cy[0] = s - in; cx[1] = s - hi; cy[1] = s - in; cx[2] = s - in; cy[2] = s - hi; }
		for (int k = 0; k < 3; k++) { UV[i * 6 + k * 2] = (float)((cellX[i] + cx[k]) / A); UV[i * 6 + k * 2 + 1] = (float)((cellY[i] + cy[k]) / A); }
	}

	// ---- bake the atlas from the original texture
	Grid OG;
	double diag = len(sub(bhi, blo));
	int* otri = xalloc(sizeof(int) * onf * 3);
	for (int f = 0; f < onf; f++) for (int k = 0; k < 3; k++) otri[f * 3 + k] = OF[f][k];
	grid_build(&OG, onf, OP, otri, 3, NULL, diag / 160);
	int* omark = xalloc(sizeof(int) * onf); int omarkId = 0;
	uint8_t* atlas = xalloc((size_t)A * A * 3);
	uint8_t* filled = xalloc((size_t)A * A);
	for (int i = 0; i < nt; i++) {
		int f = T[i];
		D3 V0 = P[FV[f][0]], V1 = P[FV[f][1]], V2 = P[FV[f][2]];
		double x0 = UV[i * 6] * A, y0 = UV[i * 6 + 1] * A, x1 = UV[i * 6 + 2] * A, y1 = UV[i * 6 + 3] * A, x2 = UV[i * 6 + 4] * A, y2 = UV[i * 6 + 5] * A;
		int bx0 = cellX[i], by0 = cellY[i], bs = cellS[i];
		double den = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2);
		for (int py = by0; py < by0 + bs && py < A; py++)
			for (int px = bx0; px < bx0 + bs && px < A; px++) {
				double sx = px + 0.5, sy = py + 0.5;
				double l0 = ((y1 - y2) * (sx - x2) + (x2 - x1) * (sy - y2)) / den;
				double l1 = ((y2 - y0) * (sx - x2) + (x0 - x2) * (sy - y2)) / den;
				double l2 = 1 - l0 - l1;
				// texels in this triangle's half (plus a gutter) belong to it
				int mine = half[i] ? (px - bx0) + (py - by0) >= bs - 1 : (px - bx0) + (py - by0) <= bs - 1;
				if (!mine) continue;
				double m = -0.08;
				if (l0 < m || l1 < m || l2 < m) { /* gutter: clamp onto the triangle */ }
				l0 = fmax(0, l0); l1 = fmax(0, l1); l2 = fmax(0, l2);
				double sl = l0 + l1 + l2; l0 /= sl; l1 /= sl; l2 /= sl;
				D3 p = add(add(mul(V0, l0), mul(V1, l1)), mul(V2, l2));
				// the nearest original surface facing the same way
				double best = 1e30, bu = 0, bv = 0;
				int found = 0;
				for (int ring = 1; ring <= 3 && !found; ring++) {
					int cx = (int)((p.x - OG.lo.x) / OG.cell), cy = (int)((p.y - OG.lo.y) / OG.cell), cz = (int)((p.z - OG.lo.z) / OG.cell);
					omarkId++;
					for (int z = cz - ring; z <= cz + ring; z++) for (int y = cy - ring; y <= cy + ring; y++) for (int x = cx - ring; x <= cx + ring; x++) {
						if (x < 0 || y < 0 || z < 0 || x >= OG.nx || y >= OG.ny || z >= OG.nz) continue;
						size_t c = ((size_t)z * OG.ny + y) * OG.nx + x;
						for (int it = OG.start[c]; it < OG.start[c + 1]; it++) {
							int g = OG.items[it];
							if (omark[g] == omarkId) continue;
							omark[g] = omarkId;
							double u, v, w;
							D3 q = closest_tri(p, OP[OF[g][0]], OP[OF[g][1]], OP[OF[g][2]], &u, &v, &w);
							double d = len(sub(q, p));
							double agree = dot(OFN[g], FN[f]);
							d += (agree < 0.2 ? 0.6 : 0.0) * OG.cell + (1 - agree) * 0.1 * OG.cell;
							if (d < best) {
								best = d; found = 1;
								int t0 = OF[g][3], t1 = OF[g][4], t2 = OF[g][5];
								if (t0 < 0 || t1 < 0 || t2 < 0) { bu = bv = 0; continue; }
								bu = OT[t0 * 2] * u + OT[t1 * 2] * v + OT[t2 * 2] * w;
								bv = OT[t0 * 2 + 1] * u + OT[t1 * 2 + 1] * v + OT[t2 * 2 + 1] * w;
							}
						}
					}
				}
				double rgb[3] = { 128, 128, 128 };
				if (found) tex_sample(bu, bv, rgb);
				uint8_t* o = atlas + ((size_t)py * A + px) * 3;
				for (int c = 0; c < 3; c++) o[c] = (uint8_t)fmin(255, fmax(0, rgb[c] + 0.5));
				filled[(size_t)py * A + px] = 1;
			}
	}

	// ---- lighting into the vertex colours: sky + sun, with soft ambient occlusion
	grid_build(&G, nf, P, &FV[0][0], 3, falive, diag / 90);
	gmark = xalloc(sizeof(int) * nf);
	uint8_t* VC = xalloc((size_t)nt * 3 * 4);
	D3 sun = nrm(d3(-0.45, 0.8, 0.4));
	uint32_t rs = 1234567;
	for (int i = 0; i < nt; i++) {
		int f = T[i];
		for (int k = 0; k < 3; k++) {
			D3 n = CN[i * 3 + k];
			D3 p = add(add(mul(P[FV[f][k]], 0.9), mul(add(add(P[FV[f][0]], P[FV[f][1]]), P[FV[f][2]]), 0.1 / 3)), mul(n, diag * 0.002));
			// ambient occlusion from a few hemisphere rays
			int open = 0, rays = 20;
			for (int r = 0; r < rays; r++) {
				D3 d;
				do d = d3(frand(&rs) * 2 - 1, frand(&rs) * 2 - 1, frand(&rs) * 2 - 1); while (dot(d, d) > 1 || dot(d, d) < 0.01);
				d = nrm(d);
				if (dot(d, n) < 0) d = mul(d, -1);
				open += !ray_hit(p, d, diag * 0.06, f);
			}
			double ao = 0.35 + 0.65 * open / (double)rays;
			double sunK = fmax(0, dot(n, sun));
			if (sunK > 0 && ray_hit(p, sun, diag * 0.25, f)) sunK *= 0.35; // soft shadows
			double sky = 0.55 + 0.25 * n.y;
			double lr = (sky * 0.92 + sunK * 0.62) * ao, lg = (sky * 0.97 + sunK * 0.58) * ao, lb = (sky * 1.08 + sunK * 0.5) * ao;
			uint8_t* c = VC + (i * 3 + k) * 4;
			c[0] = (uint8_t)fmin(255, lr * 200); c[1] = (uint8_t)fmin(255, lg * 200); c[2] = (uint8_t)fmin(255, lb * 200); c[3] = 255;
		}
	}

	// ---- walking: the highest upward-facing surface over each grid cell
	float* H = xalloc(sizeof(float) * GN * GN);
	for (int gz = 0; gz < GN; gz++)
		for (int gx = 0; gx < GN; gx++) {
			double x = blo.x + (gx + 0.5) / GN * (bhi.x - blo.x), z = blo.z + (gz + 0.5) / GN * (bhi.z - blo.z);
			D3 o = d3(x, bhi.y + 0.01, z), d = d3(0, -1, 0);
			double bestY = -1e9;
			int cx = (int)((x - G.lo.x) / G.cell), cz = (int)((z - G.lo.z) / G.cell);
			gmarkId++;
			for (int cy = G.ny - 1; cy >= 0; cy--) {
				if (cx < 0 || cz < 0 || cx >= G.nx || cz >= G.nz) break;
				size_t c = ((size_t)cz * G.ny + cy) * G.nx + cx;
				for (int it = G.start[c]; it < G.start[c + 1]; it++) {
					int f = G.items[it];
					if (gmark[f] == gmarkId) continue;
					gmark[f] = gmarkId;
					D3 a = P[FV[f][0]], e1 = sub(P[FV[f][1]], a), e2 = sub(P[FV[f][2]], a);
					D3 h = cross(d, e2); double det = dot(e1, h);
					if (fabs(det) < 1e-14) continue;
					double inv = 1 / det; D3 s = sub(o, a);
					double u = dot(s, h) * inv; if (u < 0 || u > 1) continue;
					D3 q = cross(s, e1); double v = dot(d, q) * inv; if (v < 0 || u + v > 1) continue;
					double t = dot(e2, q) * inv;
					if (t <= 0) continue;
					double y = o.y - t;
					if (fabs(FN[f].y) < 0.35) continue; // walls aren't ground
					if (y > bestY) bestY = y;
				}
			}
			H[gz * GN + gx] = (float)bestY;
		}

	// ---- write
	FILE* o = fopen(argv[5], "wb");
	fwrite("TTE1", 1, 4, o);
	uint32_t hdr[4] = { (uint32_t)(nt * 3), (uint32_t)nt, (uint32_t)A, (uint32_t)GN };
	fwrite(hdr, 4, 4, o);
	float b[6] = { (float)blo.x, (float)blo.y, (float)blo.z, (float)bhi.x, (float)bhi.y, (float)bhi.z };
	fwrite(b, 4, 6, o);
	for (int i = 0; i < nt; i++) {
		int f = T[i];
		for (int k = 0; k < 3; k++) {
			float pv[5] = { (float)P[FV[f][k]].x, (float)P[FV[f][k]].y, (float)P[FV[f][k]].z, UV[i * 6 + k * 2], UV[i * 6 + k * 2 + 1] };
			fwrite(pv, 4, 5, o);
			fwrite(VC + (i * 3 + k) * 4, 1, 4, o);
		}
	}
	// texture as RGB565, rows from the top
	for (int y = 0; y < A; y++)
		for (int x = 0; x < A; x++) {
			const uint8_t* p = atlas + ((size_t)y * A + x) * 3;
			uint16_t c = (uint16_t)(((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3));
			fwrite(&c, 2, 1, o);
		}
	fwrite(H, 4, (size_t)GN * GN, o);
	fclose(o);
	// a preview of the atlas for checking
	char pp[512]; snprintf(pp, sizeof pp, "%s.atlas.ppm", argv[5]);
	o = fopen(pp, "wb"); fprintf(o, "P6 %d %d 255\n", A, A); fwrite(atlas, 1, (size_t)A * A * 3, o); fclose(o);
	fprintf(stderr, "wrote %d tris, atlas %d, grid %d\n", nt, A, GN);
	return 0;
}
