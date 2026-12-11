// Desktop test harness: runs the real game code with scripted input and renders
// both screens in software (mimicking the 3DS GPU setup) for preview images.
#include "../source/game.h"
#include "../source/tex.h"
#include "../source/custom.h"
#include "../source/ocean.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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

typedef struct { float x, y, w; float a[9]; } SV; // screen pos, 1/z, attrs/z: u v r g b a s t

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
			float at[9];
			for (int k = 0; k < 9; k++) at[k] = (w0 * p[0].a[k] + w1 * p[1].a[k] + w2 * p[2].a[k]) / iw;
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
			{ // shine ramp (texture unit 1), masked by paint alpha for outfits
				float sp[4];
				sample(&g_tex[TEX_SPEC], at[6], at[7], sp);
				float k = m->specMask ? tc[3] : 1.0f;
				r += sp[0] * k; g += sp[1] * k; b += sp[2] * k;
			}
			if (alphaTest && a < 0x60 / 255.0f) continue;
			if (m->pass == PASS_OPAQUE) a = 1;
			RGB* d = &fb[idx];
			d->r += (r - d->r) * a; d->g += (g - d->g) * a; d->b += (b - d->b) * a;
			if (writeZ) zb[idx] = iw;
		}
}

static void draw_tri3(const Frame3D* f, const Tri3* t, const Material* m, V3 eye)
{
	const Camera* c = &f->cam;
	float th = tanf(c->fovy * 0.5f), aspect = 400.0f / 240.0f, nearZ = 0.03f;
	{
		// view space
		float vx[3], vy[3], vz[3];
		for (int k = 0; k < 3; k++) {
			V3 d = v3sub(v3(t->v[k].x, t->v[k].y, t->v[k].z), eye);
			vx[k] = v3dot(d, c->right); vy[k] = v3dot(d, c->up); vz[k] = v3dot(d, c->fwd);
		}
		// clip against the near plane (polygon of up to 4 verts)
		float poly[4][12];
		int np = 0;
		for (int k = 0; k < 3; k++) {
			int j = (k + 1) % 3;
			const Vtx* a = &t->v[k];
			const Vtx* b = &t->v[j];
			float A[12] = { vx[k], vy[k], vz[k], a->u, a->v, (a->c & 255) / 255.0f, ((a->c >> 8) & 255) / 255.0f, ((a->c >> 16) & 255) / 255.0f, ((a->c >> 24) & 255) / 255.0f, a->s, a->t, 0 };
			float B[12] = { vx[j], vy[j], vz[j], b->u, b->v, (b->c & 255) / 255.0f, ((b->c >> 8) & 255) / 255.0f, ((b->c >> 16) & 255) / 255.0f, ((b->c >> 24) & 255) / 255.0f, b->s, b->t, 0 };
			bool ina = A[2] >= nearZ, inb = B[2] >= nearZ;
			if (ina) memcpy(poly[np++], A, sizeof(A));
			if (ina != inb && np < 4) {
				float s = (nearZ - A[2]) / (B[2] - A[2]);
				for (int q = 0; q < 12; q++) poly[np][q] = A[q] + (B[q] - A[q]) * s;
				np++;
			}
		}
		if (np < 3) return;
		SV sv[4];
		for (int k = 0; k < np; k++) {
			float z = poly[k][2];
			sv[k].x = (FW * 0.5f) + (poly[k][0] / z) / (th * aspect) * (FW * 0.5f);
			sv[k].y = (FH * 0.5f) - (poly[k][1] / z) / th * (FH * 0.5f);
			sv[k].w = 1.0f / z;
			for (int q = 0; q < 8; q++) sv[k].a[q] = poly[k][3 + q] / z;
		}
		bool blend = m->pass == PASS_BLEND;
		SV tri[3] = { sv[0], sv[1], sv[2] };
		raster_tri(tri, m, !blend, m->pass == PASS_CUTOUT);
		if (np == 4) { SV tri2[3] = { sv[0], sv[2], sv[3] }; raster_tri(tri2, m, !blend, m->pass == PASS_CUTOUT); }
	}
}

// Levels as the 3DS level shader draws them: baked colour x tint, fogged.
static void draw_level(const Frame3D* f, const LevelDraw* d, V3 eye)
{
	static const Level* conv[2];
	static Col* pxs[2];
	static int next;
	const Level* L = d->L;
	int slot = conv[0] == L ? 0 : conv[1] == L ? 1 : -1;
	if (slot < 0) {
		slot = next;
		next ^= 1;
		conv[slot] = L;
		int n = L->texSize * L->texSize;
		Col* px = pxs[slot] = realloc(pxs[slot], sizeof(Col) * n);
		for (int i = 0; i < n; i++) {
			uint16_t c = L->tex565[i];
			px[i] = RGBA(((c >> 11) & 31) * 255 / 31, ((c >> 5) & 63) * 255 / 63, (c & 31) * 255 / 31, 255);
		}
	}
	g_tex[TEX_LEVEL].px = pxs[slot];
	g_tex[TEX_LEVEL].w = g_tex[TEX_LEVEL].h = L->texSize;
	g_tex[TEX_LEVEL].clamp = true;
	Material m = { TEX_LEVEL, MODE_MODULATE, PASS_OPAQUE, 0, 0 };
	const Lighting* lt = &f->light;
	for (int ci = 0; ci < L->nchunks; ci++) {
	const LevelChunk* ch = &L->chunks[ci];
	if (!ch->count || !r3_visible(f, level_world(L, ch->c), ch->r * L->scale)) continue;
	for (int oi = ch->first; oi < ch->first + ch->count; oi++) {
		int i = L->order[oi];
		Tri3 t;
		bool near = false;
		for (int k = 0; k < 3; k++) {
			const LevelVtx* v = &L->v[i * 3 + k];
			V3 p = level_world(L, v3(v->x, v->y, v->z));
			float dist = v3dist(p, eye);
			if (dist < f->farZ) near = true;
			float fog = 1.0f - exp2f(-dist * lt->fogDensity * 1.4427f);
			float rgb[3];
			const float fc[3] = { lt->fogR, lt->fogG, lt->fogB };
			for (int q = 0; q < 3; q++) {
				float base = v->c[q] / 255.0f * d->tint[q];
				rgb[q] = base + (fc[q] - base) * fog;
			}
			t.v[k] = vtx(p, v->u, v->v, RGBA((int)(fminf(rgb[0], 1) * 255), (int)(fminf(rgb[1], 1) * 255), (int)(fminf(rgb[2], 1) * 255), 255));
		}
		if (near) draw_tri3(f, &t, &m, eye);
	}
	}
}

static void render3d(const Frame3D* f, float eyeShift)
{
	const Camera* c = &f->cam;
	V3 eye = v3madd(c->eye, c->right, eyeShift);
	for (int i = 0; i < f->nlevel; i++) draw_level(f, &f->levels[i], eye);
	for (int oi = 0; oi < f->ntri; oi++) {
		const Tri3* t = &f->tris[f->order[oi]];
		draw_tri3(f, t, &f->mats[t->mat], eye);
	}
}

// ---- 2D (bottom screen): triangles + images, no depth
static void raster2d_tri(const Tri* t)
{
	SV p[3];
	for (int k = 0; k < 3; k++) {
		p[k].x = t->x[k] * SS; p[k].y = t->y[k] * SS; p[k].w = 1;
		p[k].a[0] = 0.5f; p[k].a[1] = 0.5f; p[k].a[6] = 0; p[k].a[7] = 0;
		for (int q = 0; q < 4; q++) p[k].a[2 + q] = ((t->c[k] >> (q * 8)) & 255) / 255.0f;
	}
	Material m = { TEX_WHITE, MODE_MODULATE, PASS_BLEND, 0, 0 };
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
static DrawList topov; // letterbox, subtitles and fades over the top screen

static void tap(Input* in, int x, int y) { in->touch = in->touchDown = true; in->tx = x; in->ty = y; }

static void shot(const char* out, const char* name)
{
	char p[256];
	fb_new(400, 240, top.clear);
	render3d(&top, 0);
	render2d(&topov);
	snprintf(p, sizeof p, "%s/%s_top.ppm", out, name); save_ppm(p);
	snprintf(p, sizeof p, "%s/%s_top.txt", out, name); dump_text(&topov, p);
	fb_new(320, 240, 0);
	render2d(&bot);
	snprintf(p, sizeof p, "%s/%s_bot.ppm", out, name); save_ppm(p);
	snprintf(p, sizeof p, "%s/%s_bot.txt", out, name); dump_text(&bot, p);
	printf("%s: %d tris, %d mats, %d batches | bottom %d tris\n", name, top.ntri, top.nmat, top.nbatch, bot.ntri);
}

int main(int argc, char** argv)
{
	const char* out = argc > 1 ? argv[1] : "frames";
	{
		// the bundled model, as the 3DS build links it in
		static const char* const FILES[] = { "data/custom_model.bin", "data/princess_model.bin", "data/princess2_model.bin",
		                                     "data/mermaid2_model.bin", "data/merlady_model.bin", "data/merman_model.bin",
		                                     "data/castle_level.bin", "data/castle_far.bin" };
		for (int k = 0; k < (int)(sizeof FILES / sizeof FILES[0]); k++) {
			FILE* f = fopen(FILES[k], "rb");
			if (!f) continue;
			fseek(f, 0, SEEK_END);
			long n = ftell(f);
			fseek(f, 0, SEEK_SET);
			uint8_t* blob = malloc((size_t)n);
			if (blob && fread(blob, 1, (size_t)n, f) == (size_t)n) {
				if (strstr(FILES[k], "_level")) ocean_set_castle(blob, (size_t)n);
				else if (strstr(FILES[k], "_far")) ocean_set_castle_far(blob, (size_t)n);
				else custom_set_blob(blob, (size_t)n);
			}
			fclose(f);
		}
	}
	if (argc > 2 && strcmp(argv[2], "bench") == 0) {
		// How much work each frame hands the 3DS: the opening cutscene, then
		// walking about Coralbloom among the folk.
		if (system("mkdir -p /tmp/tt_bench && rm -f /tmp/tt_bench/*") != 0) return 1;
		game_init(&game, "/tmp/tt_bench", 5);
		Input in;
		const float dt = 1.0f / 60.0f;
		memset(&in, 0, sizeof in);
		in.down = BTN_A;
		game_update(&game, &in, dt);
		for (int phase = 0; phase < 2; phase++) {
			double cpu = 0, upd = 0, tris = 0, lvl = 0, culled = 0; int frames = 0, peakT = 0, peakL = 0;
			for (int fr = 0; fr < 60 * 200; fr++) {
				memset(&in, 0, sizeof in);
				if (phase == 0) {
					if (!game.story.active) break;
					if (game.story.lineDone && game.story.lineT > 0.8f && (fr % 2)) in.down = BTN_A;
				} else {
					if (fr > 60 * 30) break;
					in.stickY = -0.8f; in.stickX = 0.35f * sinf(fr * 0.01f);
					if (fr % 600 > 400) in.held = BTN_R;
				}
				struct timespec t0, t1;
				clock_gettime(CLOCK_MONOTONIC, &t0);
				game_update(&game, &in, dt);
				struct timespec tm;
				clock_gettime(CLOCK_MONOTONIC, &tm);
				upd += (tm.tv_sec - t0.tv_sec) * 1000.0 + (tm.tv_nsec - t0.tv_nsec) / 1e6;
				game_render(&game, &top, &bot, &topov);
				clock_gettime(CLOCK_MONOTONIC, &t1);
				cpu += (t1.tv_sec - t0.tv_sec) * 1000.0 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
				int lt = 0;
				for (int li = 0; li < top.nlevel; li++) {
					const Level* L = top.levels[li].L;
					for (int c = 0; c < L->nchunks; c++)
						if (L->chunks[c].count && r3_visible(&top, level_world(L, L->chunks[c].c), L->chunks[c].r * L->scale)) lt += L->chunks[c].count;
				}
				tris += top.ntri; lvl += lt; culled += top.culled; frames++;
				if (top.ntri > peakT) peakT = top.ntri;
				if (lt > peakL) peakL = lt;
			}
			printf("update %.2f ms of ", upd / frames);
			printf("%s: %d frames, cpu %.2f ms, dynamic tris avg %.0f peak %d, level tris avg %.0f peak %d, culled avg %.0f\n",
			       phase ? "walking" : "cutscene", frames, cpu / frames, tris / frames, peakT, lvl / frames, peakL, culled / frames);
		}
		return 0;
	}
	if (argc > 2 && strcmp(argv[2], "story") == 0) {
		// The opening cutscene from a new game, then a chat with the folk.
		// STEP=n renders every n-th frame; FAST=1 presses A as soon as a line is typed.
		if (system("mkdir -p /tmp/tt_story && rm -f /tmp/tt_story/*") != 0) return 1;
		game_init(&game, "/tmp/tt_story", 5);
		int step = getenv("STEP") ? atoi(getenv("STEP")) : 15;
		bool fast = getenv("FAST") != NULL;
		Input in;
		const float dt = 1.0f / 60.0f;
		memset(&in, 0, sizeof in);
		in.down = BTN_A;
		game_update(&game, &in, dt);
		int shotN = 0, lastBeat = -1;
		double cpuMs = 0; int frames = 0;
		for (int fr = 0; fr < 60 * 400 && game.story.active; fr++) {
			memset(&in, 0, sizeof in);
			if (fast && game.story.lineDone && game.story.lineT > 0.8f && (fr % 2)) in.down = BTN_A;
			if (getenv("SKIP") && fr == 300) in.down = BTN_START;
			struct timespec t0, t1;
			clock_gettime(CLOCK_MONOTONIC, &t0);
			game_update(&game, &in, dt);
			game_render(&game, &top, &bot, &topov);
			clock_gettime(CLOCK_MONOTONIC, &t1);
			cpuMs += (t1.tv_sec - t0.tv_sec) * 1000.0 + (t1.tv_nsec - t0.tv_nsec) / 1e6; frames++;
			if (game.story.beat != lastBeat) { printf("beat %d at %.1fs (tris %d)\n", game.story.beat, fr * dt, top.ntri); lastBeat = game.story.beat; }
			if (fr % step == 0) { char nm[16]; snprintf(nm, sizeof nm, "s%04d", shotN++); shot(out, nm); }
		}
		printf("story over: chapter %d, cpu %.2f ms/frame\n", game.story.chapter, cpuMs / frames);
		// walk to Auntie Coralie and talk to her
		Mermaid* h = &game.twins[game.sel];
		for (int fr = 0; fr < 60 * 40; fr++) {
			memset(&in, 0, sizeof in);
			Mermaid* c = &game.story.folk[getenv("WHO") ? atoi(getenv("WHO")) : 0];
			if (game.story.talkWho < 0) {
				V3 d = v3sub(c->pos, h->pos);
				float fx = sinf(game.ocYaw), fz = cosf(game.ocYaw), hl = sqrtf(d.x * d.x + d.z * d.z) + 1e-4f;
				if (hl > 1.6f) { in.stickY = -(d.x * fx + d.z * fz) / hl; in.stickX = (d.x * -fz + d.z * fx) / hl; }
				else if (fr % 20 == 0) in.down = BTN_A;
			} else if (game.story.lineDone && game.story.lineT > 1.0f && fr % 2) in.down = BTN_A;
			game_update(&game, &in, dt);
			if (fr % 40 == 0) { game_render(&game, &top, &bot, &topov); char nm[16]; snprintf(nm, sizeof nm, "t%04d", fr / 40); shot(out, nm); }
			if ((game.story.chapter == CH_QUEST || getenv("WHO")) && game.story.talkWho < 0 && game.story.talked) break;
		}
		printf("after talk: chapter %d talked %d\n", game.story.chapter, game.story.talked);
		return 0;
	}
	if (argc > 2 && strcmp(argv[2], "controls") == 0) {
		// The new controls: swim away, rise on A, dive on B, turn to face the
		// camera, then orbit round her with L / R and the C-Stick.
		if (system("mkdir -p /tmp/tt_ocean && rm -f /tmp/tt_ocean/*") != 0) return 1;
		game_init(&game, "/tmp/tt_ocean", 5);
		Input in;
		const float dt = 1.0f / 60.0f;
		memset(&in, 0, sizeof in);
		in.down = BTN_A;
		game_update(&game, &in, dt);
		Mermaid* m = &game.twins[game.sel];
		mermaid_teleport(m, v3(-10, 2.5f, -30), 1.57f);
		game.ocYaw = 1.57f;
		game.camInit = false;
		int shotN = 0;
		for (int fr = 0; fr < 60 * 15; fr++) {
			float t = fr * dt;
			memset(&in, 0, sizeof in);
			if (t < 2.5f) in.stickY = -1;                       // swim away
			else if (t < 4.0f) { in.stickY = -0.6f; in.held = BTN_A; } // rise
			else if (t < 5.5f) in.held = BTN_B;                 // dive on the spot
			else if (t < 8.0f) in.stickY = 0.5f;                // turn round to face the camera
			else if (t < 10.5f) in.held = BTN_L;                // orbit with L
			else if (t < 12.0f) in.cX = 1;                      // and back with the C-Stick
			else if (t < 13.0f) in.cY = -1;                     // look up at her from below
			game_update(&game, &in, dt);
			if (fr % 6 == 0 && !getenv("CDBG")) { char nm[16]; snprintf(nm, sizeof nm, "k%03d", shotN++); game_render(&game, &top, &bot, &topov); shot(out, nm); }
			if (fr == 60 * 7) { game_render(&game, &top, &bot, &topov); shot(out, "facing"); }
			if (getenv("CDBG") && fr % 30 == 0) printf("t%.1f pos %.2f %.2f %.2f yaw %.2f oc %.2f eye %.2f %.2f %.2f tgt %.2f %.2f %.2f\n", t, m->pos.x, m->pos.y, m->pos.z, m->yaw, game.ocYaw, game.camEye.x, game.camEye.y, game.camEye.z, game.camTarget.x, game.camTarget.y, game.camTarget.z);
		}
		printf("controls: pos %.1f %.1f %.1f yaw %.2f pitch %.2f\n", m->pos.x, m->pos.y, m->pos.z, m->yaw, m->pitch);
		return 0;
	}
	if (argc > 2 && strcmp(argv[2], "swimside") == 0) {
		// Swimming hard with the C-Stick, filmed from beside her, then a turn.
		if (system("mkdir -p /tmp/tt_ocean && rm -f /tmp/tt_ocean/*") != 0) return 1;
		game_init(&game, "/tmp/tt_ocean", 5);
		Input in;
		const float dt = 1.0f / 60.0f;
		memset(&in, 0, sizeof in);
		in.down = BTN_A;
		game_update(&game, &in, dt);
		Mermaid* m = &game.twins[game.sel];
		mermaid_teleport(m, v3(-10, 2.5f, -30), 1.57f);
		for (int fr = 0; fr < 60 * 7; fr++) {
			float t = fr * dt;
			memset(&in, 0, sizeof in);
			in.stickY = -1; in.held = BTN_Y;             // full speed, dashing
			if (t > 5.0f) in.stickX = 1.0f;              // then a sharp turn
			game_update(&game, &in, dt);
			V3 side = v3(cosf(m->yaw), 0, -sinf(m->yaw));
			game.camEye = v3add(v3madd(m->pos, side, -3.6f), v3(0, 0.3f, 0));
			game.camTarget = v3madd(m->pos, v3(sinf(m->yaw), 0, cosf(m->yaw)), -0.3f);
			if (t >= 3.0f && fr % 3 == 0 && t < 5.0f) { char nm[16]; snprintf(nm, sizeof nm, "w%02d", (fr - 180) / 3); game_render(&game, &top, &bot, &topov); shot(out, nm); }
			if (fr == 60 * 5 + 40) { game_render(&game, &top, &bot, &topov); shot(out, "turn"); }
		}
		printf("speed %.2f\n", v3len(m->vel));
		return 0;
	}
	if (argc > 2 && strcmp(argv[2], "island") == 0) {
		// Swim up to Rosewater Isle, step ashore as a princess, walk, then back to the sea.
		if (system("mkdir -p /tmp/tt_ocean && rm -f /tmp/tt_ocean/*") != 0) return 1;
		game_init(&game, "/tmp/tt_ocean", 5);
		Input in;
		const float dt = 1.0f / 60.0f;
		memset(&in, 0, sizeof in);
		in.down = BTN_A;
		game_update(&game, &in, dt);
		Mermaid* m = &game.twins[game.sel];
		mermaid_teleport(m, v3(14, OCEAN_SURFACE - 0.9f, -6), 0);
		game.camInit = false;
		double cpuMs = 0; int frames = 0;
		for (int fr = 0; fr < 60 * 26; fr++) {
			float t = fr * dt;
			memset(&in, 0, sizeof in);
			if (t < 14) in.stickY = -1;                        // swim in, then walk on
			if (t > 9 && t < 10.2f) in.stickX = 0.5f;          // stroll round the castle
			if (t >= 14) in.stickY = 1.0f;                     // walk back toward the camera, to the sea
			struct timespec t0, t1;
			clock_gettime(CLOCK_MONOTONIC, &t0);
			game_update(&game, &in, dt);
			game_render(&game, &top, &bot, &topov);
			clock_gettime(CLOCK_MONOTONIC, &t1);
			cpuMs += (t1.tv_sec - t0.tv_sec) * 1000.0 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
			frames++;
			if (fr % 60 == 0) {
				char nm[16];
				snprintf(nm, sizeof nm, "i%02d", fr / 60);
				shot(out, nm);
				printf("t=%2.0f pos %.1f %.1f %.1f land %d legT %.2f tris %d\n", t, m->pos.x, m->pos.y, m->pos.z, m->onLand, m->legT, top.ntri);
			}
		}
		printf("island: %.2f ms/frame\n", cpuMs / frames);
		return 0;
	}
	if (argc > 2 && strcmp(argv[2], "ocean") == 0) {
		// A tour of the open ocean: each region, plus picking up a pearl.
		if (system("mkdir -p /tmp/tt_ocean && rm -f /tmp/tt_ocean/*") != 0) return 1;
		game_init(&game, "/tmp/tt_ocean", 5);
		if (getenv("OMODEL")) game.looks[0].model = 1;
		Input in;
		const float dt = 1.0f / 60.0f;
		struct { float x, z, yaw; const char* name; } spots[] = {
			{ 0, -2.5f, 0, "o0_home" }, { -3, 34, 0.3f, "o1_kelp" }, { 34, 4, 1.4f, "o2_reef" },
			{ -36, -2, -1.6f, "o3_canyon" }, { 4, -36, 3.0f, "o4_drop" },
		};
		memset(&in, 0, sizeof in);
		in.down = BTN_A;
		game_update(&game, &in, dt);
		double cpuMs = 0; int frames = 0;
		for (int k = 0; k < 5; k++) {
			Mermaid* m = &game.twins[game.sel];
			float y = ocean_ground(spots[k].x, spots[k].z) + 1.8f;
			mermaid_teleport(m, v3(spots[k].x, y, spots[k].z), spots[k].yaw);
			game.camInit = false;
			for (int f = 0; f < 150; f++) {
				memset(&in, 0, sizeof in);
				in.stickY = f > 30 ? -0.8f : 0;
				in.stickX = 0.15f;
				struct timespec t0, t1;
				clock_gettime(CLOCK_MONOTONIC, &t0);
				game_update(&game, &in, dt);
				game_render(&game, &top, &bot, &topov);
				clock_gettime(CLOCK_MONOTONIC, &t1);
				cpuMs += (t1.tv_sec - t0.tv_sec) * 1000.0 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
				frames++;
			}
			shot(out, spots[k].name);
		}
		// swim into the nearest pearl
		Ocean* o = &game.ocean;
		Mermaid* m = &game.twins[game.sel];
		for (int c = 0; c < OCEAN_CELLS * OCEAN_CELLS; c++) {
			V3 p;
			if (!ocean_pearl(o, c, &p) || v3dist(p, v3(0, p.y, 0)) > 30) continue;
			mermaid_teleport(m, v3(p.x, p.y + 0.9f, p.z - 3.0f), 0);
			game.camInit = false;
			for (int f = 0; f < 50; f++) { memset(&in, 0, sizeof in); game_update(&game, &in, dt); }
			game_render(&game, &top, &bot, &topov);
			shot(out, "o5_pearl_near");
			for (int f = 0; f < 200 && o->pearls == 0; f++) {
				memset(&in, 0, sizeof in);
				V3 to = v3sub(p, m->pos);
				in.held = to.y > 0.2f ? BTN_A : to.y < -0.2f ? BTN_B : 0;
				float fx = sinf(game.ocYaw), fz = cosf(game.ocYaw), hl = sqrtf(to.x * to.x + to.z * to.z) + 1e-4f;
				in.stickY = -(to.x * fx + to.z * fz) / hl;
				in.stickX = (to.x * -fz + to.z * fx) / hl;
				game_update(&game, &in, dt);
			}
			game_render(&game, &top, &bot, &topov);
			shot(out, "o6_pearl_got");
			break;
		}
		printf("ocean: %.2f ms/frame, pearls %d of %d\n", cpuMs / frames, o->pearls, o->total);
		return 0;
	}
	if (argc > 2 && strcmp(argv[2], "custom") == 0) {
		// The imported model: studio, hair close-up, back view, swimming.
		game_init(&game, "", 3);
		game.looks[0].model = 1;
		game.group = GROUP_STYLE;
		Input in;
		const float dt = 1.0f / 60.0f;
		double cpuMs = 0; int frames = 0;
		for (int fr = 0; fr < 60 * 12; fr++) {
			float t = fr * dt;
			memset(&in, 0, sizeof in);
			game.tab = getenv("CTAB") ? atoi(getenv("CTAB")) : t < 4.5f ? TAB_BODY : TAB_HAIR;
			if (getenv("CYAW")) game.camYaw = (float)atof(getenv("CYAW"));
			if (t > 3.0f && t < 4.0f) in.stickX = 1.0f;          // orbit round to her back
			if (fr == 60 * 7) in.down |= BTN_A;                     // swim
			if (t > 7.0f) { in.stickX = t < 9.5f ? 0.5f : -0.6f; in.stickY = -0.8f; if (t < 8.5f) in.held |= BTN_A; }
			struct timespec t0, t1;
			clock_gettime(CLOCK_MONOTONIC, &t0);
			game_update(&game, &in, dt);
			game_render(&game, &top, &bot, &topov);
			clock_gettime(CLOCK_MONOTONIC, &t1);
			cpuMs += (t1.tv_sec - t0.tv_sec) * 1000.0 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
			frames++;
			if (getenv("CSEQ") && fr % 30 == 0) { char nm[16]; snprintf(nm, sizeof nm, "s%02d", fr / 30); shot(out, nm); }
			static const int SHOTS[] = { 60 * 2, 60 * 4 + 30, 60 * 6, 60 * 8, 60 * 10, 60 * 12 - 1 };
			for (int k = 0; k < 6; k++)
				if (fr == SHOTS[k]) { char nm[16]; snprintf(nm, sizeof nm, "c%d", k); shot(out, nm); }
		}
		printf("custom model: %.2f ms/frame, %d triangles\n", cpuMs / frames, top.ntri);
		return 0;
	}
	if (argc > 2 && strcmp(argv[2], "gallery") == 0) {
		// Render every hair style, fringe and head shape for review.
		game_init(&game, "", 3);
		game.group = GROUP_STYLE;
		game.tab = TAB_HAIR;
		Look* l = &game.looks[0];
		char p[256];
		Input in;
		memset(&in, 0, sizeof in);
		for (int k = 0; k < BACK_STYLES + FRONT_STYLES + HEAD_SHAPES; k++) {
			look_default(l, 0);
			if (k < BACK_STYLES) { l->back = (uint8_t)k; l->front = FRONT_BACK; }
			else if (k < BACK_STYLES + FRONT_STYLES) l->front = (uint8_t)(k - BACK_STYLES);
			else { l->head = (uint8_t)(k - BACK_STYLES - FRONT_STYLES); l->ears = (uint8_t)((k % 3)); l->back = BACK_PONY; l->front = FRONT_CURTAIN; }
			game.tab = getenv("GTAB") ? atoi(getenv("GTAB")) : (k < BACK_STYLES ? TAB_LOCKS : k < BACK_STYLES + FRONT_STYLES ? TAB_HAIR : TAB_FACE);
			for (int f = 0; f < 120; f++) game_update(&game, &in, 1.0f / 60.0f);
			game_render(&game, &top, &bot, &topov);
			fb_new(400, 240, top.clear);
			render3d(&top, 0);
			snprintf(p, sizeof p, "%s/g%02d.ppm", out, k);
			save_ppm(p);
		}
		return 0;
	}
	const char* dir = "/tmp/tt_save";
	char cmd[300];
	snprintf(cmd, sizeof cmd, "mkdir -p %s && rm -f %s/*", dir, dir);
	if (system(cmd) != 0) return 1;
	game_init(&game, dir, 7);
	struct { float at; const char* name; } shots[] = {
		{ 2.5f, "01_face" }, { 5.0f, "02_painted_face" }, { 7.4f, "03_top_back" }, { 8.5f, "04_tail" },
		{ 10.0f, "05_fins" }, { 10.45f, "05b_locks" }, { 12.0f, "06_hair" }, { 13.5f, "07_body" }, { 15.0f, "08_shine" },
		{ 16.5f, "09_water" }, { 19.5f, "10_swim" }, { 21.5f, "11_pearl" }, { 22.6f, "12_pearl_hair" },
	};
	int si = 0, ns = sizeof(shots) / sizeof(shots[0]);
	const float dt = 1.0f / 60.0f;
	double cpuMs = 0; int cpuFrames = 0;
	for (int fr = 0; fr < 60 * 24 && si < ns; fr++) {
		float t = fr * dt;
		Input in;
		memset(&in, 0, sizeof in);
		#define AT(x) (fabsf(t - (x)) < dt * 0.5f)
		#define STROKE(t0, t1, X0, Y0, X1, Y1) if (t > (t0) && t < (t1)) { float k_ = (t - (t0)) / ((t1) - (t0)); \
			in.touch = true; in.touchDown = t < (t0) + dt; in.tx = (int)((X0) + ((X1) - (X0)) * k_); in.ty = (int)((Y0) + ((Y1) - (Y0)) * k_); }
		STROKE(3.0f, 3.6f, 55, 175, 70, 182)            // cheek mark (mirrored)
		if (AT(3.8f)) tap(&in, 264, 135);               // colour wheel
		STROKE(4.0f, 4.5f, 60, 105, 75, 96)              // brow-ish stroke
		if (AT(5.5f)) tap(&in, 97, 32);                  // Top tab
		STROKE(6.0f, 6.6f, 125, 120, 158, 128)           // paint on the back of the outfit
		if (AT(7.6f)) tap(&in, 160, 32);                 // Tail tab
		if (AT(9.0f)) tap(&in, 222, 32);                 // Fins tab
		if (AT(9.2f)) tap(&in, 263, 206);                // Design: next fin shape
		if (AT(10.2f)) tap(&in, 285, 32);                // Locks tab
		if (AT(10.5f)) tap(&in, 208, 12);                // Style group -> Hair
		if (AT(10.8f)) tap(&in, 123, 87);                // Front: Blunt
		if (AT(11.0f)) tap(&in, 179, 123);               // Locks: Curls
		if (AT(12.5f)) tap(&in, 120, 32);                // Body tab
		if (AT(12.7f)) tap(&in, 237, 52);                // Head: Elfin
		if (AT(12.9f)) tap(&in, 150, 71);                // Ears: Elf
		if (AT(14.0f)) tap(&in, 199, 32);                // Shine tab
		if (AT(14.2f)) tap(&in, 105, 53);                // Tail target
		if (AT(14.4f)) tap(&in, 105, 128);               // Finish: Metal
		if (AT(15.5f)) tap(&in, 277, 32);                // Water tab
		if (AT(15.7f)) tap(&in, 160, 221);               // Make a wave
		if (AT(17.0f)) in.down |= BTN_A;                 // swim
		if (t > 17.0f && t < 19.5f) { in.stickX = t < 18.2f ? 0.6f : -0.2f; in.stickY = -0.8f; if (t < 18.0f) in.held |= BTN_A; }
		if (AT(20.0f)) in.down |= BTN_X;
		if (AT(20.2f)) in.down |= BTN_R;                 // Pearl
		if (AT(20.4f)) tap(&in, 158, 12);                // Paint group -> Face
		if (AT(22.0f)) tap(&in, 208, 12);                // Style group -> Hair
		struct timespec t0, t1;
		clock_gettime(CLOCK_MONOTONIC, &t0);
		game_update(&game, &in, dt);
		game_render(&game, &top, &bot, &topov);
		clock_gettime(CLOCK_MONOTONIC, &t1);
		cpuMs += (t1.tv_sec - t0.tv_sec) * 1000.0 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
		cpuFrames++;
		if (t >= shots[si].at) {
			game_render(&game, &top, &bot, &topov);
			shot(out, shots[si].name);
			si++;
		}
	}
	printf("game update+render: %.2f ms/frame on this PC\n", cpuMs / cpuFrames);
	game_save(&game, true);
	printf("save dir:\n");
	snprintf(cmd, sizeof cmd, "ls -la %s", dir);
	return system(cmd);
}
