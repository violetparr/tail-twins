// Desktop test harness: runs the real game code with scripted input and renders
// both screens in software (mimicking the 3DS GPU setup) for preview images.
#include "../source/game.h"
#include "../source/tex.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SS 2

typedef struct { float r, g, b; } RGB;
static RGB* fb;
static float* zb;
static int FW, FH;

static void fb_new(int w, int h, Col clear)
{
	FW = w * SS; FH = h * SS;
	fb = realloc(fb, sizeof(RGB) * FW * FH);
	zb = realloc(zb, sizeof(float) * FW * FH);
	RGB c = { (clear & 255) / 255.0f, ((clear >> 8) & 255) / 255.0f, ((clear >> 16) & 255) / 255.0f };
	for (int i = 0; i < FW * FH; i++) { fb[i] = c; zb[i] = 0; }
}

static void sample(const Texture* t, float u, float v, float out[4])
{
	float x = u * t->w - 0.5f, y = v * t->h - 0.5f;
	int x0 = (int)floorf(x), y0 = (int)floorf(y);
	float fx = x - x0, fy = y - y0;
	for (int k = 0; k < 4; k++) out[k] = 0;
	for (int j = 0; j < 2; j++)
		for (int i = 0; i < 2; i++) {
			int xx = x0 + i, yy = y0 + j;
			if (t->clamp) {
				xx = xx < 0 ? 0 : (xx >= t->w ? t->w - 1 : xx);
				yy = yy < 0 ? 0 : (yy >= t->h ? t->h - 1 : yy);
			} else {
				xx = ((xx % t->w) + t->w) % t->w;
				yy = ((yy % t->h) + t->h) % t->h;
			}
			float wgt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
			Col c = t->px[yy * t->w + xx];
			for (int k = 0; k < 4; k++) out[k] += ((c >> (k * 8)) & 255) / 255.0f * wgt;
		}
}

typedef struct { float x, y, w; float a[7]; } SV; // screen pos, 1/z, attrs/z: u v r g b a

static void raster_tri(const SV* p, const Material* m, bool writeZ, bool alphaTest)
{
	const Texture* t = &g_tex[m->tex];
	float area = (p[1].x - p[0].x) * (p[2].y - p[0].y) - (p[2].x - p[0].x) * (p[1].y - p[0].y);
	if (fabsf(area) < 1e-8f) return;
	int x0 = (int)fmaxf(0, floorf(fminf(p[0].x, fminf(p[1].x, p[2].x))));
	int x1 = (int)fminf(FW - 1, ceilf(fmaxf(p[0].x, fmaxf(p[1].x, p[2].x))));
	int y0 = (int)fmaxf(0, floorf(fminf(p[0].y, fminf(p[1].y, p[2].y))));
	int y1 = (int)fminf(FH - 1, ceilf(fmaxf(p[0].y, fmaxf(p[1].y, p[2].y))));
	float br = (m->base & 255) / 255.0f, bg = ((m->base >> 8) & 255) / 255.0f, bb = ((m->base >> 16) & 255) / 255.0f;
	for (int y = y0; y <= y1; y++)
		for (int x = x0; x <= x1; x++) {
			float sx = x + 0.5003f, sy = y + 0.5007f;
			float w0 = ((p[1].x - sx) * (p[2].y - sy) - (p[2].x - sx) * (p[1].y - sy)) / area;
			float w1 = ((p[2].x - sx) * (p[0].y - sy) - (p[0].x - sx) * (p[2].y - sy)) / area;
			float w2 = 1 - w0 - w1;
			if (w0 < 0 || w1 < 0 || w2 < 0) continue;
			float iw = w0 * p[0].w + w1 * p[1].w + w2 * p[2].w;
			int idx = y * FW + x;
			if (iw <= zb[idx]) continue;
			float at[7];
			for (int k = 0; k < 7; k++) at[k] = (w0 * p[0].a[k] + w1 * p[1].a[k] + w2 * p[2].a[k]) / iw;
			float tc[4];
			sample(t, at[0], at[1], tc);
			float r, g, b, a;
			if (m->mode == MODE_OVERLAY) {
				r = (br + (tc[0] - br) * tc[3]) * at[2];
				g = (bg + (tc[1] - bg) * tc[3]) * at[3];
				b = (bb + (tc[2] - bb) * tc[3]) * at[4];
				a = at[5];
			} else {
				r = tc[0] * at[2]; g = tc[1] * at[3]; b = tc[2] * at[4]; a = tc[3] * at[5];
			}
			if (alphaTest && a < 0x60 / 255.0f) continue;
			if (m->pass == PASS_OPAQUE) a = 1;
			RGB* d = &fb[idx];
			d->r += (r - d->r) * a; d->g += (g - d->g) * a; d->b += (b - d->b) * a;
			if (writeZ) zb[idx] = iw;
		}
}

static void render3d(const Frame3D* f, float eyeShift)
{
	const Camera* c = &f->cam;
	V3 eye = v3madd(c->eye, c->right, eyeShift);
	float th = tanf(c->fovy * 0.5f), aspect = 400.0f / 240.0f, nearZ = 0.03f;
	for (int oi = 0; oi < f->ntri; oi++) {
		const Tri3* t = &f->tris[f->order[oi]];
		const Material* m = &f->mats[t->mat];
		// view space
		float vx[3], vy[3], vz[3];
		for (int k = 0; k < 3; k++) {
			V3 d = v3sub(v3(t->v[k].x, t->v[k].y, t->v[k].z), eye);
			vx[k] = v3dot(d, c->right); vy[k] = v3dot(d, c->up); vz[k] = v3dot(d, c->fwd);
		}
		// clip against the near plane (polygon of up to 4 verts)
		float poly[4][10];
		int np = 0;
		for (int k = 0; k < 3; k++) {
			int j = (k + 1) % 3;
			const Vtx* a = &t->v[k];
			const Vtx* b = &t->v[j];
			float A[10] = { vx[k], vy[k], vz[k], a->u, a->v, (a->c & 255) / 255.0f, ((a->c >> 8) & 255) / 255.0f, ((a->c >> 16) & 255) / 255.0f, ((a->c >> 24) & 255) / 255.0f, 0 };
			float B[10] = { vx[j], vy[j], vz[j], b->u, b->v, (b->c & 255) / 255.0f, ((b->c >> 8) & 255) / 255.0f, ((b->c >> 16) & 255) / 255.0f, ((b->c >> 24) & 255) / 255.0f, 0 };
			bool ina = A[2] >= nearZ, inb = B[2] >= nearZ;
			if (ina) memcpy(poly[np++], A, sizeof(A));
			if (ina != inb && np < 4) {
				float s = (nearZ - A[2]) / (B[2] - A[2]);
				for (int q = 0; q < 10; q++) poly[np][q] = A[q] + (B[q] - A[q]) * s;
				np++;
			}
		}
		if (np < 3) continue;
		SV sv[4];
		for (int k = 0; k < np; k++) {
			float z = poly[k][2];
			sv[k].x = (FW * 0.5f) + (poly[k][0] / z) / (th * aspect) * (FW * 0.5f);
			sv[k].y = (FH * 0.5f) - (poly[k][1] / z) / th * (FH * 0.5f);
			sv[k].w = 1.0f / z;
			for (int q = 0; q < 6; q++) sv[k].a[q] = poly[k][3 + q] / z;
		}
		bool blend = m->pass == PASS_BLEND;
		SV tri[3] = { sv[0], sv[1], sv[2] };
		raster_tri(tri, m, !blend, m->pass == PASS_CUTOUT);
		if (np == 4) { SV tri2[3] = { sv[0], sv[2], sv[3] }; raster_tri(tri2, m, !blend, m->pass == PASS_CUTOUT); }
	}
}

// ---- 2D (bottom screen): triangles + images, no depth
static void raster2d_tri(const Tri* t)
{
	SV p[3];
	for (int k = 0; k < 3; k++) {
		p[k].x = t->x[k] * SS; p[k].y = t->y[k] * SS; p[k].w = 1;
		p[k].a[0] = 0.5f; p[k].a[1] = 0.5f;
		for (int q = 0; q < 4; q++) p[k].a[2 + q] = ((t->c[k] >> (q * 8)) & 255) / 255.0f;
	}
	Material m = { TEX_WHITE, MODE_MODULATE, PASS_BLEND, 0 };
	raster_tri(p, &m, false, false);
}

static void raster2d_img(const ImgCmd* im)
{
	const Texture* t = &g_tex[im->tex];
	for (int y = (int)(im->y * SS); y < (int)((im->y + im->h) * SS); y++)
		for (int x = (int)(im->x * SS); x < (int)((im->x + im->w) * SS); x++) {
			if (x < 0 || y < 0 || x >= FW || y >= FH) continue;
			float c[4];
			sample(t, (x + 0.5f - im->x * SS) / (im->w * SS), (y + 0.5f - im->y * SS) / (im->h * SS), c);
			RGB* d = &fb[y * FW + x];
			d->r += (c[0] - d->r) * c[3]; d->g += (c[1] - d->g) * c[3]; d->b += (c[2] - d->b) * c[3];
		}
}

static void render2d(const DrawList* dl)
{
	for (int i = 0; i <= dl->ntri; i++) {
		for (int k = 0; k < dl->nimg; k++)
			if (dl->imgs[k].atTri == i) raster2d_img(&dl->imgs[k]);
		if (i < dl->ntri) raster2d_tri(&dl->tris[i]);
	}
}

static void save_ppm(const char* path)
{
	FILE* f = fopen(path, "wb");
	fprintf(f, "P6\n%d %d\n255\n", FW, FH);
	for (int i = 0; i < FW * FH; i++) {
		fputc((int)(clampf(fb[i].r, 0, 1) * 255 + 0.5f), f);
		fputc((int)(clampf(fb[i].g, 0, 1) * 255 + 0.5f), f);
		fputc((int)(clampf(fb[i].b, 0, 1) * 255 + 0.5f), f);
	}
	fclose(f);
}

static void dump_text(const DrawList* dl, const char* path)
{
	FILE* f = fopen(path, "w");
	for (int i = 0; i < dl->ntext; i++) {
		const TextCmd* t = &dl->texts[i];
		fprintf(f, "%g\t%g\t%g\t%u\t%d\t%s\n", t->x, t->y, t->scale, t->col, t->flags, t->str);
	}
	fclose(f);
}

static Game game;
static Frame3D top;
static DrawList bot;

static void tap(Input* in, int x, int y) { in->touch = in->touchDown = true; in->tx = x; in->ty = y; }

static void shot(const char* out, const char* name)
{
	char p[256];
	fb_new(400, 240, top.clear);
	render3d(&top, 0);
	snprintf(p, sizeof p, "%s/%s_top.ppm", out, name); save_ppm(p);
	snprintf(p, sizeof p, "%s/%s_top.txt", out, name); FILE* f = fopen(p, "w"); fclose(f);
	fb_new(320, 240, 0);
	render2d(&bot);
	snprintf(p, sizeof p, "%s/%s_bot.ppm", out, name); save_ppm(p);
	snprintf(p, sizeof p, "%s/%s_bot.txt", out, name); dump_text(&bot, p);
	printf("%s: %d tris, %d mats, %d batches | bottom %d tris\n", name, top.ntri, top.nmat, top.nbatch, bot.ntri);
}

int main(int argc, char** argv)
{
	const char* out = argc > 1 ? argv[1] : "frames";
	const char* dir = "/tmp/tt_save";
	char cmd[300];
	snprintf(cmd, sizeof cmd, "mkdir -p %s && rm -f %s/*", dir, dir);
	if (system(cmd) != 0) return 1;
	game_init(&game, dir, 7);
	struct { float at; const char* name; } shots[] = {
		{ 2.5f, "01_face" }, { 5.0f, "02_painted_face" }, { 7.0f, "03_tail" }, { 9.0f, "04_fin" },
		{ 11.0f, "05_hair_tab" }, { 13.0f, "06_style" }, { 15.5f, "07_orbit_back" }, { 19.0f, "08_swim" },
		{ 21.0f, "09_pearl" },
	};
	int si = 0, ns = sizeof(shots) / sizeof(shots[0]);
	const float dt = 1.0f / 60.0f;
	for (int fr = 0; fr < 60 * 22 && si < ns; fr++) {
		float t = fr * dt;
		Input in;
		memset(&in, 0, sizeof in);
		#define AT(x) (fabsf(t - (x)) < dt * 0.5f)
		// paint a heart-ish mark and a stroke on the cheek with mirror on (canvas at 12,48 scale 1.45)
		if (t > 3.0f && t < 3.6f) {
			float k = (t - 3.0f) / 0.6f;
			in.touch = true; in.touchDown = AT(3.0f) || t < 3.0f + dt;
			in.tx = (int)(12 + (30 + 8 * k) * 1.45f); in.ty = (int)(48 + (88 + 6 * sinf(k * 6)) * 1.45f);
		}
		if (AT(3.8f)) tap(&in, 210 + 26 * 2 + 10, 134 + 15 * 3 + 5); // pick violet
		if (t > 4.0f && t < 4.5f) {
			float k = (t - 4.0f) / 0.5f;
			in.touch = true; in.touchDown = t < 4.0f + dt;
			in.tx = (int)(12 + (34 + 10 * k) * 1.45f); in.ty = (int)(48 + (40 - 6 * k) * 1.45f);
		}
		if (AT(5.5f)) tap(&in, 4 + 63 + 20, 30);   // Tail tab
		if (AT(7.5f)) tap(&in, 4 + 2 * 63 + 20, 30); // Fin tab
		if (AT(9.5f)) tap(&in, 4 + 3 * 63 + 20, 30); // Hair tab
		if (AT(9.7f)) tap(&in, 62 + 3 * 64 + 20, 86); // Braids texture
		if (AT(11.5f)) tap(&in, 4 + 4 * 63 + 20, 30); // Style tab
		if (AT(13.5f)) tap(&in, 4 + 3 * 63 + 20, 30); // back to Hair tab
		if (t > 13.6f && t < 15.4f) in.stickX = 1.0f;  // orbit around
		if (AT(16.0f)) in.down |= BTN_A;              // swim
		if (t > 16.0f && t < 19.0f) { in.held |= BTN_A; in.stickX = t < 17.5f ? 0.6f : -0.2f; in.stickY = t < 17.0f ? -0.4f : 0.1f; }
		if (AT(19.2f)) in.down |= BTN_B;
		if (AT(19.4f)) in.down |= BTN_R;              // Pearl
		if (AT(19.6f)) tap(&in, 4 + 0 * 63 + 20, 30);  // Face tab
		game_update(&game, &in, dt);
		if (t >= shots[si].at) {
			game_render(&game, &top, &bot);
			shot(out, shots[si].name);
			si++;
		}
	}
	game_save(&game, true);
	printf("save dir:\n");
	snprintf(cmd, sizeof cmd, "ls -la %s", dir);
	return system(cmd);
}
