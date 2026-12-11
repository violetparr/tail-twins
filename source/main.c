// main.c - Nintendo 3DS frontend: citro3d for the 3D top screen (stereoscopic),
// citro2d for the touch-screen studio, texture uploads, input, software keyboard.
#include <3ds.h>
#include <citro3d.h>
#include <citro2d.h>
#include <string.h>
#include <math.h>
#include <sys/stat.h>
#include "vshader_shbin.h"
#include "lshader_shbin.h"
#include "custom_model_bin.h"
#include "princess_model_bin.h"
#include "princess2_model_bin.h"
#include "mermaid2_model_bin.h"
#include "merlady_model_bin.h"
#include "merman_model_bin.h"
#include "castle_level_bin.h"
#include "castle_far_bin.h"
#include "ocean.h"
#include "game.h"
#include "tex.h"
#include "custom.h"

#define SAVE_DIR "sdmc:/3ds/TailTwins"
#define MAX_IOD 0.07f

#define DISPLAY_TRANSFER_FLAGS \
	(GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | \
	 GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | \
	 GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

typedef struct { float pos[3]; float tc[2]; float tc1[2]; u8 clr[4]; } GpuVtx; // 32 bytes

static Game game;
static Frame3D frame;
static DrawList botList;
static DrawList topList; // letterbox, subtitles and fades over the 3D
static C2D_TextBuf textBuf;

static DVLB_s* vshader;
static shaderProgram_s program;
static int uLoc_projView;
static GpuVtx* vbo;

// levels: their own small shader, vertex buffer and RGB565 texture
static DVLB_s* lshader;
static shaderProgram_s lprogram;
static int uL_projView, uL_place, uL_tint, uL_fogCol, uL_fogEye;
typedef struct { float pos[3]; float tc[2]; u8 clr[4]; } LvlVtx; // 24 bytes
typedef struct { const Level* L; LvlVtx* vbo; C3D_Tex tex; bool ready; } LevelGpu;
static LevelGpu levelGpu[2];

static C3D_Tex gpuTex[TEX_COUNT];
static bool gpuReady[TEX_COUNT];
static uint32_t gpuVer[TEX_COUNT];
static Tex3DS_SubTexture subTex[TEX_COUNT];
static u32* swizzleBuf;

// ------------------------------------------------------------------ textures

static inline u32 morton(u32 x, u32 y)
{
	x = (x | (x << 2)) & 0x33; x = (x | (x << 1)) & 0x55;
	y = (y | (y << 2)) & 0x33; y = (y | (y << 1)) & 0x55;
	return x | (y << 1);
}

// Linear RGBA (top row first) -> PICA 8x8-tiled RGBA8. Memory starts at the
// top row, which the GPU samples at t = 1, so vertex v is sent as 1 - v.
static void upload_texture(int id)
{
	const Texture* t = &g_tex[id];
	if (!gpuReady[id]) {
		if (!C3D_TexInit(&gpuTex[id], t->w, t->h, GPU_RGBA8)) return;
		C3D_TexSetFilter(&gpuTex[id], GPU_LINEAR, GPU_LINEAR);
		GPU_TEXTURE_WRAP_PARAM wrap = t->clamp ? GPU_CLAMP_TO_EDGE : GPU_REPEAT;
		C3D_TexSetWrap(&gpuTex[id], wrap, wrap);
		Tex3DS_SubTexture st = { (u16)t->w, (u16)t->h, 0.0f, 1.0f, 1.0f, 0.0f };
		subTex[id] = st;
		gpuReady[id] = true;
	}
	int tilesX = t->w / 8;
	for (int y = 0; y < t->h; y++)
		for (int x = 0; x < t->w; x++) {
			u32 off = ((u32)(y >> 3) * tilesX + (x >> 3)) * 64 + morton(x & 7, y & 7);
			swizzleBuf[off] = __builtin_bswap32(t->px[y * t->w + x]);
		}
	C3D_TexUpload(&gpuTex[id], swizzleBuf);
	gpuVer[id] = t->version;
}

static void sync_textures(void)
{
	for (int i = 0; i < TEX_COUNT; i++) {
		if (!g_tex[i].px || g_tex[i].w < 8) continue; // the level atlas has its own upload
		if (!gpuReady[i] || gpuVer[i] != g_tex[i].version) upload_texture(i);
	}
}

// A level's vertices and atlas go to the GPU once, the first time it is drawn.
static LevelGpu* level_gpu(const Level* L)
{
	for (int i = 0; i < 2; i++)
		if (levelGpu[i].L == L && levelGpu[i].ready) return &levelGpu[i];
	LevelGpu* g = &levelGpu[0];
	for (int i = 0; i < 2; i++)
		if (!levelGpu[i].ready) { g = &levelGpu[i]; break; }
	if (g->ready) {
		linearFree(g->vbo);
		C3D_TexDelete(&g->tex);
		g->ready = false;
	}
	g->vbo = linearAlloc(sizeof(LvlVtx) * L->nvert);
	if (!g->vbo) return NULL;
	for (int i = 0; i < L->nvert; i++) {
		const LevelVtx* v = &L->v[L->order[i / 3] * 3 + i % 3]; // grouped by chunk
		LvlVtx* o = &g->vbo[i];
		o->pos[0] = v->x; o->pos[1] = v->y; o->pos[2] = v->z;
		o->tc[0] = v->u; o->tc[1] = 1.0f - v->v;
		memcpy(o->clr, v->c, 4);
	}
	GSPGPU_FlushDataCache(g->vbo, sizeof(LvlVtx) * L->nvert);
	int n = L->texSize;
	if (!C3D_TexInit(&g->tex, n, n, GPU_RGB565)) { linearFree(g->vbo); return NULL; }
	C3D_TexSetFilter(&g->tex, GPU_LINEAR, GPU_LINEAR);
	C3D_TexSetWrap(&g->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	u16* sw = linearAlloc((size_t)n * n * 2);
	if (!sw) { linearFree(g->vbo); C3D_TexDelete(&g->tex); return NULL; }
	int tilesX = n / 8;
	for (int y = 0; y < n; y++)
		for (int x = 0; x < n; x++) {
			u32 off = ((u32)(y >> 3) * tilesX + (x >> 3)) * 64 + morton(x & 7, y & 7);
			sw[off] = L->tex565[y * n + x];
		}
	C3D_TexUpload(&g->tex, sw);
	linearFree(sw);
	g->L = L;
	g->ready = true;
	return g;
}

// ------------------------------------------------------------------ 3D

static void fill_vbo(void)
{
	GpuVtx* o = vbo;
	for (int i = 0; i < frame.ntri; i++) {
		const Tri3* t = &frame.tris[frame.order[i]];
		for (int k = 0; k < 3; k++, o++) {
			const Vtx* v = &t->v[k];
			o->pos[0] = v->x; o->pos[1] = v->y; o->pos[2] = v->z;
			o->tc[0] = v->u; o->tc[1] = 1.0f - v->v;
			o->tc1[0] = v->s; o->tc1[1] = 1.0f - v->t;
			memcpy(o->clr, &v->c, 4);
		}
	}
	GSPGPU_FlushDataCache(vbo, sizeof(GpuVtx) * 3 * frame.ntri);
}

static void setup_3d(void)
{
	C3D_BindProgram(&program);
	C3D_AttrInfo* ai = C3D_GetAttrInfo();
	AttrInfo_Init(ai);
	AttrInfo_AddLoader(ai, 0, GPU_FLOAT, 3);         // v0 = position
	AttrInfo_AddLoader(ai, 1, GPU_FLOAT, 2);         // v1 = texcoord (surface)
	AttrInfo_AddLoader(ai, 2, GPU_FLOAT, 2);         // v2 = texcoord (shine ramp)
	AttrInfo_AddLoader(ai, 3, GPU_UNSIGNED_BYTE, 4); // v3 = colour
	C3D_BufInfo* bi = C3D_GetBufInfo();
	BufInfo_Init(bi);
	BufInfo_Add(bi, vbo, sizeof(GpuVtx), 4, 0x3210);
	C3D_TexBind(1, &gpuTex[TEX_SPEC]);
	C3D_CullFace(GPU_CULL_NONE);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
	for (int i = 3; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
}

static void set_material(const Material* m)
{
	C3D_TexBind(0, &gpuTex[m->tex]);
	C3D_TexEnv* e0 = C3D_GetTexEnv(0);
	C3D_TexEnv* e1 = C3D_GetTexEnv(1);
	C3D_TexEnv* e2 = C3D_GetTexEnv(2);
	C3D_TexEnvInit(e0);
	C3D_TexEnvInit(e1);
	C3D_TexEnvInit(e2);
	// stage 2: add the white/pearly highlight from the shine ramp (texture 1);
	// for painted outfits it is masked by the paint's alpha
	if (m->specMask) {
		C3D_TexEnvSrc(e2, C3D_RGB, GPU_TEXTURE1, GPU_TEXTURE0, GPU_PREVIOUS);
		C3D_TexEnvOpRgb(e2, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA, GPU_TEVOP_RGB_SRC_COLOR);
		C3D_TexEnvFunc(e2, C3D_RGB, GPU_MULTIPLY_ADD);
	} else {
		C3D_TexEnvSrc(e2, C3D_RGB, GPU_PREVIOUS, GPU_TEXTURE1, GPU_PRIMARY_COLOR);
		C3D_TexEnvFunc(e2, C3D_RGB, GPU_ADD);
	}
	C3D_TexEnvSrc(e2, C3D_Alpha, GPU_PREVIOUS, GPU_PREVIOUS, GPU_PREVIOUS);
	C3D_TexEnvFunc(e2, C3D_Alpha, GPU_REPLACE);
	if (m->mode == MODE_OVERLAY) {
		// painted overlay: mix(base colour, texture, texture alpha), then lit
		C3D_TexEnvSrc(e0, C3D_RGB, GPU_TEXTURE0, GPU_CONSTANT, GPU_TEXTURE0);
		C3D_TexEnvOpRgb(e0, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA);
		C3D_TexEnvFunc(e0, C3D_RGB, GPU_INTERPOLATE);
		C3D_TexEnvSrc(e0, C3D_Alpha, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
		C3D_TexEnvFunc(e0, C3D_Alpha, GPU_REPLACE);
		C3D_TexEnvColor(e0, m->base);
		C3D_TexEnvSrc(e1, C3D_RGB, GPU_PREVIOUS, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
		C3D_TexEnvFunc(e1, C3D_RGB, GPU_MODULATE);
		C3D_TexEnvSrc(e1, C3D_Alpha, GPU_PREVIOUS, GPU_PREVIOUS, GPU_PREVIOUS);
		C3D_TexEnvFunc(e1, C3D_Alpha, GPU_REPLACE);
	} else {
		C3D_TexEnvSrc(e0, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
		C3D_TexEnvFunc(e0, C3D_Both, GPU_MODULATE);
	}
	switch (m->pass) {
	case PASS_CUTOUT:
		C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
		C3D_AlphaTest(true, GPU_GREATER, 0x60);
		break;
	case PASS_BLEND:
		C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_COLOR);
		C3D_AlphaTest(false, GPU_ALWAYS, 0);
		break;
	default:
		C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
		C3D_AlphaTest(false, GPU_ALWAYS, 0);
		break;
	}
}

static void draw_3d(C3D_RenderTarget* target, float iod)
{
	C3D_RenderTargetClear(target, C3D_CLEAR_ALL, __builtin_bswap32(frame.clear), 0);
	C3D_FrameDrawOn(target);
	setup_3d();
	C3D_Mtx proj, view, pv;
	Mtx_PerspStereoTilt(&proj, frame.cam.fovy, C3D_AspectRatioTop, 0.05f, frame.farZ, iod, frame.cam.focus, false);
	Mtx_LookAt(&view, FVec3_New(frame.cam.eye.x, frame.cam.eye.y, frame.cam.eye.z),
	           FVec3_New(frame.cam.target.x, frame.cam.target.y, frame.cam.target.z), FVec3_New(0, 1, 0), false);
	Mtx_Multiply(&pv, &proj, &view);
	for (int li = 0; li < frame.nlevel; li++) {
		const LevelDraw* d = &frame.levels[li];
		LevelGpu* g = level_gpu(d->L);
		if (!g) continue;
		C3D_BindProgram(&lprogram);
		C3D_AttrInfo* ai = C3D_GetAttrInfo();
		AttrInfo_Init(ai);
		AttrInfo_AddLoader(ai, 0, GPU_FLOAT, 3);
		AttrInfo_AddLoader(ai, 1, GPU_FLOAT, 2);
		AttrInfo_AddLoader(ai, 2, GPU_UNSIGNED_BYTE, 4);
		C3D_BufInfo* bi = C3D_GetBufInfo();
		BufInfo_Init(bi);
		BufInfo_Add(bi, g->vbo, sizeof(LvlVtx), 3, 0x210);
		C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uL_projView, &pv);
		const Level* L = d->L;
		const Lighting* lt = &frame.light;
		C3D_FVUnifSet(GPU_VERTEX_SHADER, uL_place, L->offset.x, L->offset.y, L->offset.z, L->scale);
		C3D_FVUnifSet(GPU_VERTEX_SHADER, uL_tint, d->tint[0], d->tint[1], d->tint[2], 1);
		C3D_FVUnifSet(GPU_VERTEX_SHADER, uL_fogCol, lt->fogR, lt->fogG, lt->fogB, 1);
		C3D_FVUnifSet(GPU_VERTEX_SHADER, uL_fogEye, frame.cam.eye.x, frame.cam.eye.y, frame.cam.eye.z, -lt->fogDensity * 1.4427f);
		Material m = { TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0, 0 };
		set_material(&m);
		C3D_TexBind(0, &g->tex);
		// only the chunks on screen; neighbours in the buffer go in one call
		int runFirst = -1, runCount = 0;
		for (int c = 0; c < L->nchunks; c++) {
			const LevelChunk* ch = &L->chunks[c];
			bool vis = ch->count && r3_visible(&frame, level_world(L, ch->c), ch->r * L->scale);
			if (vis && runFirst >= 0 && runFirst + runCount == ch->first * 3) { runCount += ch->count * 3; continue; }
			if (runCount) C3D_DrawArrays(GPU_TRIANGLES, runFirst, runCount);
			runFirst = vis ? ch->first * 3 : -1;
			runCount = vis ? ch->count * 3 : 0;
		}
		if (runCount) C3D_DrawArrays(GPU_TRIANGLES, runFirst, runCount);
		setup_3d();
	}
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uLoc_projView, &pv);
	for (int i = 0; i < frame.nbatch; i++) {
		const Batch* b = &frame.batches[i];
		set_material(&frame.mats[b->mat]);
		C3D_DrawArrays(GPU_TRIANGLES, b->first, b->count);
	}
}

// ------------------------------------------------------------------ 2D

static void draw_image(const ImgCmd* im)
{
	if (!gpuReady[im->tex]) return;
	C2D_Image img = { &gpuTex[im->tex], &subTex[im->tex] };
	C2D_DrawImageAt(img, im->x, im->y, 0.5f, NULL, im->w / g_tex[im->tex].w, im->h / g_tex[im->tex].h);
}

static void draw_2d(const DrawList* dl)
{
	for (int i = 0; i <= dl->ntri; i++) {
		for (int k = 0; k < dl->nimg; k++)
			if (dl->imgs[k].atTri == i) draw_image(&dl->imgs[k]);
		if (i == dl->ntri) break;
		const Tri* t = &dl->tris[i];
		C2D_DrawTriangle(t->x[0], t->y[0], t->c[0], t->x[1], t->y[1], t->c[1], t->x[2], t->y[2], t->c[2], 0.5f);
	}
	for (int i = 0; i < dl->ntext; i++) {
		const TextCmd* tc = &dl->texts[i];
		C2D_Text text;
		C2D_TextParse(&text, textBuf, tc->str);
		C2D_TextOptimize(&text);
		u32 flags = C2D_WithColor;
		if ((tc->flags & 3) == TXT_CENTER) flags |= C2D_AlignCenter;
		else if ((tc->flags & 3) == TXT_RIGHT) flags |= C2D_AlignRight;
		float y = tc->y;
		if (tc->flags & TXT_VCENTER) {
			float w, h;
			C2D_TextGetDimensions(&text, tc->scale, tc->scale, &w, &h);
			y -= h * 0.5f;
		}
		C2D_DrawText(&text, flags, tc->x, y, 0.5f, tc->scale, tc->scale, tc->col);
	}
}

// ------------------------------------------------------------------ input

// letterbox bars, subtitles and fades, drawn over each eye's picture
static void draw_overlay(C3D_RenderTarget* t)
{
	if (!topList.ntri && !topList.ntext && !topList.nimg) return;
	C2D_Prepare();
	C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR); // always over the 3D picture
	C2D_SceneBegin(t);
	draw_2d(&topList);
	C2D_Flush();
}

static void rename_twin(int twin)
{
	SwkbdState kb;
	char buf[20];
	swkbdInit(&kb, SWKBD_TYPE_NORMAL, 2, sizeof(buf) - 1);
	swkbdSetHintText(&kb, "Princess name");
	swkbdSetInitialText(&kb, game.looks[twin].name);
	swkbdSetValidation(&kb, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
	if (swkbdInputText(&kb, buf, sizeof(buf)) == SWKBD_BUTTON_CONFIRM) game_set_name(&game, twin, buf);
}

static Input read_input(void)
{
	Input in;
	memset(&in, 0, sizeof(in));
	u32 down = hidKeysDown(), held = hidKeysHeld();
	static const struct { u32 key, btn; } MAP[] = {
		{ KEY_A, BTN_A }, { KEY_B, BTN_B }, { KEY_X, BTN_X }, { KEY_Y, BTN_Y },
		{ KEY_L, BTN_L }, { KEY_R, BTN_R }, { KEY_START, BTN_START }, { KEY_SELECT, BTN_SELECT },
		{ KEY_DUP, BTN_UP }, { KEY_DDOWN, BTN_DOWN }, { KEY_DLEFT, BTN_LEFT }, { KEY_DRIGHT, BTN_RIGHT },
	};
	for (size_t i = 0; i < sizeof(MAP) / sizeof(MAP[0]); i++) {
		if (down & MAP[i].key) in.down |= MAP[i].btn;
		if (held & MAP[i].key) in.held |= MAP[i].btn;
	}
	circlePosition cp;
	hidCircleRead(&cp);
	float sx = cp.dx / 150.0f, sy = -cp.dy / 150.0f;
	if (sx * sx + sy * sy > 0.012f) { in.stickX = clampf(sx, -1, 1); in.stickY = clampf(sy, -1, 1); }
	circlePosition cs;
	hidCstickRead(&cs);
	float cx = cs.dx / 140.0f, cy = -cs.dy / 140.0f;
	if (cx * cx + cy * cy > 0.02f) { in.cX = clampf(cx, -1, 1); in.cY = clampf(cy, -1, 1); }
	if (held & KEY_TOUCH) {
		touchPosition tp;
		hidTouchRead(&tp);
		in.touch = true;
		in.touchDown = (down & KEY_TOUCH) != 0;
		in.tx = tp.px;
		in.ty = tp.py;
	}
	return in;
}

// ------------------------------------------------------------------ main

int main(int argc, char** argv)
{
	osSetSpeedupEnable(true); // New 3DS: 804 MHz + L2 cache
	gfxInitDefault();
	gfxSet3D(true);
	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();

	C3D_RenderTarget* topL = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	C3D_RenderTarget* topR = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	C3D_RenderTargetSetOutput(topL, GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
	C3D_RenderTargetSetOutput(topR, GFX_TOP, GFX_RIGHT, DISPLAY_TRANSFER_FLAGS);
	C3D_RenderTarget* bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	textBuf = C2D_TextBufNew(8192);

	vshader = DVLB_ParseFile((u32*)vshader_shbin, vshader_shbin_size);
	shaderProgramInit(&program);
	shaderProgramSetVsh(&program, &vshader->DVLE[0]);
	uLoc_projView = shaderInstanceGetUniformLocation(program.vertexShader, "projView");
	lshader = DVLB_ParseFile((u32*)lshader_shbin, lshader_shbin_size);
	shaderProgramInit(&lprogram);
	shaderProgramSetVsh(&lprogram, &lshader->DVLE[0]);
	uL_projView = shaderInstanceGetUniformLocation(lprogram.vertexShader, "projView");
	uL_place = shaderInstanceGetUniformLocation(lprogram.vertexShader, "place");
	uL_tint = shaderInstanceGetUniformLocation(lprogram.vertexShader, "tint");
	uL_fogCol = shaderInstanceGetUniformLocation(lprogram.vertexShader, "fogCol");
	uL_fogEye = shaderInstanceGetUniformLocation(lprogram.vertexShader, "fogEye");
	vbo = linearAlloc(sizeof(GpuVtx) * 3 * R3_MAX_TRIS);
	swizzleBuf = linearAlloc(512 * 512 * 4);

	mkdir("sdmc:/3ds", 0777);
	mkdir(SAVE_DIR, 0777);
	custom_set_blob(custom_model_bin, custom_model_bin_size);
	custom_set_blob(princess_model_bin, princess_model_bin_size);
	custom_set_blob(princess2_model_bin, princess2_model_bin_size);
	custom_set_blob(mermaid2_model_bin, mermaid2_model_bin_size);
	custom_set_blob(merlady_model_bin, merlady_model_bin_size);
	custom_set_blob(merman_model_bin, merman_model_bin_size);
	ocean_set_castle(castle_level_bin, castle_level_bin_size);
	ocean_set_castle_far(castle_far_bin, castle_far_bin_size);
	game_init(&game, SAVE_DIR, (uint32_t)osGetTime());

	while (aptMainLoop()) {
		hidScanInput();
		Input in = read_input();
		if ((in.down & BTN_START) && !game_wants_start(&game)) break; // START skips cutscenes

		u64 tick0 = svcGetSystemTick();
		// Keep the game running at real speed even when a frame takes longer
		// than 1/60 s: catch up with extra fixed steps (button presses count once).
		static u64 lastTick;
		static float behind;
		float elapsed = lastTick ? (float)(tick0 - lastTick) / (float)SYSCLOCK_ARM11 : 1.0f / 60.0f;
		lastTick = tick0;
		behind = fminf(behind + elapsed, 4.0f / 60.0f);
		int steps = (int)(behind * 60.0f + 0.25f);
		if (steps < 1) steps = 1;
		if (steps > 4) steps = 4;
		behind = fmaxf(0.0f, behind - steps / 60.0f);
		for (int s = 0; s < steps; s++) {
			Input step = in;
			if (s) { step.down = 0; step.touchDown = false; }
			game_update(&game, &step, 1.0f / 60.0f);
		}
		{ // frame rate for the SELECT overlay
			static u64 last;
			u64 now = osGetTime();
			if (last) game.fps += ((1000.0f / (float)(now - last + 1)) - game.fps) * 0.1f;
			last = now;
		}
		if (game.renameRequest >= 0) {
			int twin = game.renameRequest;
			game.renameRequest = -1;
			rename_twin(twin);
		}
		game_render(&game, &frame, &botList, &topList); // CPU work while the GPU finishes last frame
		game.cpuMs += ((float)(svcGetSystemTick() - tick0) / (SYSCLOCK_ARM11 / 1000.0f) - game.cpuMs) * 0.1f;
		game.gpuMs += (C3D_GetDrawingTime() - game.gpuMs) * 0.1f;
		game.tris = frame.ntri;
		game.culled = frame.culled;

		float iod = osGet3DSliderState() * MAX_IOD;
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		sync_textures();
		fill_vbo();
		C2D_TextBufClear(textBuf);
		draw_3d(topL, -iod);
		draw_overlay(topL);
		if (iod > 0.0f) {
			draw_3d(topR, iod);
			draw_overlay(topR);
		}

		C2D_Prepare();
		C2D_TargetClear(bottom, C2D_Color32(6, 21, 40, 255));
		C2D_SceneBegin(bottom);
		draw_2d(&botList);
		C3D_FrameEnd(0);
	}

	game_save(&game, false);
	C2D_TextBufDelete(textBuf);
	linearFree(vbo);
	linearFree(swizzleBuf);
	shaderProgramFree(&program);
	DVLB_Free(vshader);
	shaderProgramFree(&lprogram);
	DVLB_Free(lshader);
	for (int i = 0; i < 2; i++)
		if (levelGpu[i].ready) { linearFree(levelGpu[i].vbo); C3D_TexDelete(&levelGpu[i].tex); }
	for (int i = 0; i < TEX_COUNT; i++)
		if (gpuReady[i]) C3D_TexDelete(&gpuTex[i]);
	C2D_Fini();
	C3D_Fini();
	gfxExit();
	return 0;
}
