// game.c - studio & swim modes, camera, and the touch-screen painting studio.
#include "game.h"
#include "tex.h"
#include <stdio.h>
#include <string.h>

// 3DS system-font button glyphs (private-use codepoints, UTF-8)
#define G_A    "\xEE\x80\x80"
#define G_B    "\xEE\x80\x81"
#define G_X    "\xEE\x80\x82"
#define G_L    "\xEE\x80\x84"
#define G_R    "\xEE\x80\x85"
#define G_CPAD "\xEE\x81\xB7"
#define G_DPAD "\xEE\x80\x86"

static const V3 STUDIO_POS = { 0.0f, 0.15f, 0.0f };
static const char* const PART_NAMES[3] = { "face", "tail", "fin" };

static const Col UI_ACCENT = HEXC(0x6FE3E8);
static const Col UI_TEXT = HEXC(0xEAF8FF);
static const Col UI_DIM = HEXC(0x9CC4D8);
static const Col UI_DARK = HEXC(0x10243E);
static const Col UI_PINK = HEXC(0xF6A8D0);

static void toast(Game* g, const char* msg)
{
	strncpy(g->toast, msg, sizeof(g->toast) - 1);
	g->toast[sizeof(g->toast) - 1] = 0;
	g->toastT = 1.8f;
}

static Col part_base(const Game* g, int twin, int part)
{
	const Look* l = &g->looks[twin];
	return part == PART_FACE ? PAL_SKIN[l->skin] : part == PART_TAIL ? PAL_TAIL[l->tailBase] : PAL_TAIL[l->finBase];
}

static void apply_template(Game* g, int twin, int part)
{
	Look* l = &g->looks[twin];
	Canvas* c = &g->canvas[twin][part];
	Texture* t = &g_tex[c->tex];
	Col acc = PAL_TAIL[l->tailAccent];
	if (part == PART_FACE) tpl_face(t->px, l->faceTpl);
	else if (part == PART_TAIL) tpl_tail(t->px, l->tailTpl, acc);
	else tpl_fin(t->px, l->finTpl, col_lerp(PAL_TAIL[l->finBase], acc, 0.6f));
	tex_touch(c->tex);
	c->dirty = true;
}

static void canvas_path(const Game* g, int twin, int part, char* out, size_t n)
{
	snprintf(out, n, "%s/twin%d_%s.raw", g->saveDir, twin, PART_NAMES[part]);
}

void game_init(Game* g, const char* saveDir, uint32_t seed)
{
	memset(g, 0, sizeof(*g));
	g->rng = seed ? seed : 12345;
	g->activeSlider = -1;
	g->renameRequest = -1;
	g->camZoom = 1.0f;
	strncpy(g->saveDir, saveDir ? saveDir : "", sizeof(g->saveDir) - 1);
	tex_init_all();
	look_default(&g->looks[0], 0);
	look_default(&g->looks[1], 1);
	char path[192];
	if (g->saveDir[0]) {
		snprintf(path, sizeof(path), "%s/twins.sav", g->saveDir);
		looks_load(path, g->looks);
	}
	for (int t = 0; t < 2; t++) {
		int ids[3] = { TEX_FACE(t), TEX_TAIL(t), TEX_FIN(t) };
		for (int p = 0; p < 3; p++) {
			canvas_init(&g->canvas[t][p], ids[p]);
			Texture* tx = &g_tex[ids[p]];
			canvas_path(g, t, p, path, sizeof(path));
			if (!g->saveDir[0] || !pixels_load(path, tx->px, tx->w * tx->h)) apply_template(g, t, p);
			g->canvas[t][p].dirty = false;
			tex_touch(ids[p]);
		}
		mermaid_init(&g->twins[t], &g->looks[t], t, STUDIO_POS);
	}
	g->brush.tool = TOOL_PEN;
	g->brush.color = PAL_PAINT[5];
	g->brush.mirror = true;
	g->brushSize = 30;
	world_init(g);
}

void game_save(Game* g, bool force)
{
	if (!g->saveDir[0]) return;
	char path[192];
	if (g->looksDirty || force) {
		snprintf(path, sizeof(path), "%s/twins.sav", g->saveDir);
		looks_save(path, g->looks);
		g->looksDirty = false;
	}
	for (int t = 0; t < 2; t++)
		for (int p = 0; p < 3; p++) {
			Canvas* c = &g->canvas[t][p];
			if (!c->dirty && !force) continue;
			Texture* tx = &g_tex[c->tex];
			canvas_path(g, t, p, path, sizeof(path));
			pixels_save(path, tx->px, tx->w * tx->h);
			c->dirty = false;
		}
}

void game_set_name(Game* g, int twin, const char* name)
{
	if (twin < 0 || twin > 1 || !name || !name[0]) return;
	strncpy(g->looks[twin].name, name, sizeof(g->looks[twin].name) - 1);
	g->looks[twin].name[sizeof(g->looks[twin].name) - 1] = 0;
	g->looksDirty = true;
}

// ------------------------------------------------------------------ touch UI
// Immediate-mode: the same code handles input (dl == NULL) and drawing (in == NULL).

typedef struct { Game* g; DrawList* dl; const Input* in; bool changed; } UI;

static bool hit(const Input* in, float x, float y, float w, float h)
{
	return in && in->tx >= x && in->tx < x + w && in->ty >= y && in->ty < y + h;
}

static bool ui_button(UI* ui, float x, float y, float w, float h, const char* label, bool selected)
{
	if (ui->dl) {
		if (selected) {
			dl_roundrect(ui->dl, x, y, w, h, 5, UI_ACCENT);
			dl_rect(ui->dl, x + 3, y + 2, w - 6, h * 0.45f, col_alpha(HEXC(0xFFFFFF), 0.35f), col_alpha(HEXC(0xFFFFFF), 0.35f),
			        col_alpha(HEXC(0xFFFFFF), 0), col_alpha(HEXC(0xFFFFFF), 0));
		} else {
			dl_roundrect(ui->dl, x, y, w, h, 5, col_alpha(HEXC(0xFFFFFF), 0.11f));
		}
		dl_text(ui->dl, x + w * 0.5f, y + h * 0.5f, 0.4f, selected ? UI_DARK : UI_TEXT, TXT_CENTER | TXT_VCENTER, label);
	}
	return ui->in && ui->in->touchDown && hit(ui->in, x, y, w, h);
}

static void ui_label(UI* ui, float y, float h, const char* s)
{
	if (ui->dl) dl_text(ui->dl, 8, y + h * 0.5f, 0.4f, UI_DIM, TXT_LEFT | TXT_VCENTER, s);
}

static void ui_choice(UI* ui, float y, float h, const char* label, const char* const* names, int n, uint8_t* v)
{
	const float x0 = 62, w = 254, gap = 3;
	float bw = (w - gap * (n - 1)) / n;
	ui_label(ui, y, h, label);
	for (int i = 0; i < n; i++)
		if (ui_button(ui, x0 + i * (bw + gap), y, bw, h, names[i], *v == i) && *v != i) { *v = (uint8_t)i; ui->changed = true; }
}

static void ui_swatches(UI* ui, float x0, float y, float w, float h, const Col* pal, int n, int cols, uint8_t* v, Col* outCol)
{
	int rows = (n + cols - 1) / cols;
	float sw = w / cols, sh = h / rows;
	if (ui->in && ui->in->touch && hit(ui->in, x0, y, w, h)) {
		int i = (int)((ui->in->tx - x0) / sw) + cols * (int)((ui->in->ty - y) / sh);
		if (i >= 0 && i < n) {
			if (v && *v != i) { *v = (uint8_t)i; ui->changed = true; }
			if (outCol) *outCol = pal[i];
		}
	}
	if (!ui->dl) return;
	for (int i = 0; i < n; i++) {
		float x = x0 + (i % cols) * sw, yy = y + (i / cols) * sh;
		bool s = v ? *v == i : (outCol && *outCol == pal[i]);
		if (s) dl_roundrect(ui->dl, x, yy, sw, sh, 4, HEXC(0xFFFFFF));
		dl_roundrect(ui->dl, x + 1.5f, yy + 1.5f, sw - 3, sh - 3, 3, pal[i]);
		dl_rect(ui->dl, x + 2.5f, yy + 2.5f, sw - 5, (sh - 5) * 0.4f, col_alpha(HEXC(0xFFFFFF), 0.3f),
		        col_alpha(HEXC(0xFFFFFF), 0.3f), col_alpha(HEXC(0xFFFFFF), 0), col_alpha(HEXC(0xFFFFFF), 0));
	}
}

static void ui_slider(UI* ui, int id, float x0, float y, float w, float h, uint8_t* v)
{
	if (ui->in) {
		if (ui->in->touchDown && hit(ui->in, x0 - 8, y - 2, w + 16, h + 4)) ui->g->activeSlider = id;
		if (ui->in->touch && ui->g->activeSlider == id) {
			int nv = (int)((ui->in->tx - x0) / w * 100.0f + 0.5f);
			nv = nv < 0 ? 0 : (nv > 100 ? 100 : nv);
			if (nv != *v) { *v = (uint8_t)nv; ui->changed = true; }
		}
	}
	if (!ui->dl) return;
	float cy = y + h * 0.5f, f = *v / 100.0f;
	dl_roundrect(ui->dl, x0, cy - 3, w, 6, 3, col_alpha(HEXC(0xFFFFFF), 0.15f));
	dl_roundrect(ui->dl, x0, cy - 3, w * f + 3, 6, 3, UI_ACCENT);
	dl_circle(ui->dl, v2(x0 + w * f, cy), 6, HEXC(0xFFFFFF), HEXC(0xD8F4F8), 14);
}

// --- canvas placement on the touch screen
typedef struct { float x0, y0, sc; int w, h; } CanvasView;

static CanvasView canvas_view(int part)
{
	CanvasView v;
	Texture* t = &g_tex[part == PART_FACE ? TEX_FACE0 : part == PART_TAIL ? TEX_TAIL0 : TEX_FIN0];
	v.w = t->w; v.h = t->h;
	v.sc = part == PART_TAIL ? 0.73f : 1.45f;
	v.x0 = 4 + (202 - v.w * v.sc) * 0.5f;
	v.y0 = 48;
	return v;
}

static void draw_canvas_guides(UI* ui, int part, const CanvasView* v, Col base, bool after)
{
	DrawList* dl = ui->dl;
	const Look* l = &ui->g->looks[ui->g->sel];
	float W = v->w * v->sc, H = v->h * v->sc;
	Col dark = col_alpha(HEXC(0x061528), 0.72f), line = col_alpha(HEXC(0xFFFFFF), 0.45f);
	if (part == PART_FACE) {
		if (!after) { dl_rect_solid(dl, v->x0, v->y0, W, H, base); return; }
		// head outline as seen from the front (jaw narrows toward the chin)
		V2 prev = { 0, 0 };
		for (int i = 0; i <= 40; i++) {
			float a = TAU_F * i / 40;
			float s = sinf(a);
			float jaw = s > 0.26f ? 1.0f - 0.45f * powf((asinf(s) - 0.26f) / 1.31f, 1.2f) : 1.0f;
			V2 p = v2(v->x0 + W * (0.5f + 0.5f * cosf(a) * jaw), v->y0 + H * (0.5f + 0.5f * s));
			if (i > 0) dl_line(dl, prev, p, 1, line, line);
			prev = p;
		}
		float hl = v->y0 + H * (0.5f - 0.5f * sinf(48 * PI_F / 180));
		dl_line(dl, v2(v->x0 + W * 0.2f, hl), v2(v->x0 + W * 0.8f, hl), 1, col_alpha(UI_PINK, 0.5f), col_alpha(UI_PINK, 0.5f));
	} else if (part == PART_TAIL) {
		const int N = 24;
		for (int i = 0; i < N; i++) {
			float v0 = (float)i / N, v1 = (float)(i + 1) / N, w0, w1, d;
			tail_profile(v0, &w0, &d);
			tail_profile(v1, &w1, &d);
			float h0 = w0 / (2 * TAIL_TEX_HALFW) * W, h1 = w1 / (2 * TAIL_TEX_HALFW) * W;
			float cx = v->x0 + W * 0.5f, y0 = v->y0 + v0 * H, y1 = v->y0 + v1 * H;
			if (!after) {
				dl_quad(dl, v2(cx - h0, y0), base, v2(cx + h0, y0), base, v2(cx + h1, y1), base, v2(cx - h1, y1), base);
			} else {
				dl_quad(dl, v2(v->x0, y0), dark, v2(cx - h0, y0), dark, v2(cx - h1, y1), dark, v2(v->x0, y1), dark);
				dl_quad(dl, v2(cx + h0, y0), dark, v2(v->x0 + W, y0), dark, v2(v->x0 + W, y1), dark, v2(cx + h1, y1), dark);
				dl_line(dl, v2(cx - h0, y0), v2(cx - h1, y1), 1, line, line);
				dl_line(dl, v2(cx + h0, y0), v2(cx + h1, y1), 1, line, line);
			}
		}
	} else {
		float ang[MAX_RAYS], len[MAX_RAYS];
		uint8_t lobe[MAX_RAYS];
		int n = fin_layout(l->finShape, ang, len, lobe);
		V2 root = v2(v->x0 + W * 0.5f, v->y0);
		for (int r = 0; r + 1 < n; r++) {
			if (lobe[r] != lobe[r + 1]) continue;
			V2 a = v2(v->x0 + W * (0.5f + 0.5f * sinf(ang[r]) * len[r] / 1.6f), v->y0 + H * cosf(ang[r]) * len[r] / 1.6f);
			V2 b = v2(v->x0 + W * (0.5f + 0.5f * sinf(ang[r + 1]) * len[r + 1] / 1.6f), v->y0 + H * cosf(ang[r + 1]) * len[r + 1] / 1.6f);
			if (!after) dl_tri(dl, root, base, a, base, b, base);
			else { dl_line(dl, a, b, 1, line, line); dl_line(dl, root, a, 1, col_alpha(line, 0.2f), col_alpha(line, 0.2f)); }
		}
	}
	if (after && ui->g->brush.mirror)
		dl_line(dl, v2(v->x0 + W * 0.5f, v->y0), v2(v->x0 + W * 0.5f, v->y0 + H), 1, col_alpha(UI_ACCENT, 0.35f), col_alpha(UI_ACCENT, 0.35f));
}

static void ui_paint(UI* ui, int part)
{
	Game* g = ui->g;
	Look* l = &g->looks[g->sel];
	Canvas* c = &g->canvas[g->sel][part];
	CanvasView v = canvas_view(part);
	Col base = part_base(g, g->sel, part);
	float W = v.w * v.sc, H = v.h * v.sc;
	g->brush.size = 0.8f + g->brushSize / 100.0f * 9.0f;

	// --- canvas input
	if (ui->in) {
		const Input* in = ui->in;
		float tx = (in->tx - v.x0) / v.sc, ty = (in->ty - v.y0) / v.sc;
		if (in->touchDown && hit(in, v.x0, v.y0, W, H)) {
			g->painting = true;
			if (canvas_press(c, &g->brush, tx, ty, base)) toast(g, "Picked colour");
		} else if (in->touch && g->painting) {
			canvas_drag(c, &g->brush, tx, ty);
		}
		if (!in->touch && g->painting) { canvas_release(c); g->painting = false; }
		if (in->touch) { g->cursorX = in->tx; g->cursorY = in->ty; }
	}

	// --- canvas drawing
	if (ui->dl) {
		DrawList* dl = ui->dl;
		dl_rect_solid(dl, 4, 46, 202, 192, col_alpha(HEXC(0x000000), 0.25f));
		draw_canvas_guides(ui, part, &v, base, false);
		dl_image(dl, c->tex, v.x0, v.y0, W, H);
		draw_canvas_guides(ui, part, &v, base, true);
		if (g->painting && g->brush.tool != TOOL_FILL) {
			float r = g->brush.size * v.sc;
			dl_ring(dl, v2((float)g->cursorX, (float)g->cursorY), r, r + 1.2f, col_alpha(HEXC(0xFFFFFF), 0.8f), col_alpha(HEXC(0xFFFFFF), 0.8f), 16);
		}
	}

	// --- tools
	static const char* const TOOL_NAMES[TOOL_COUNT] = { "Pen", "Air", "Fill", "Erase", "Pick" };
	for (int i = 0; i < TOOL_COUNT; i++) {
		float x = 210 + (i % 2) * 54, y = 48 + (i / 2) * 21;
		if (ui_button(ui, x, y, 52, 18, TOOL_NAMES[i], g->brush.tool == i)) g->brush.tool = i;
	}
	if (ui_button(ui, 264, 90, 52, 18, "Mirror", g->brush.mirror)) g->brush.mirror = !g->brush.mirror;
	if (ui->dl) dl_text(ui->dl, 210, 121, 0.36f, UI_DIM, TXT_LEFT | TXT_VCENTER, "Size");
	ui_slider(ui, 10, 240, 113, 74, 16, &g->brushSize);
	ui_swatches(ui, 210, 134, 106, 60, PAL_PAINT, NUM_PAINT_COLS, 4, NULL, &g->brush.color);
	if (ui->dl) {
		dl_roundrect(ui->dl, 210, 197, 26, 18, 4, HEXC(0xFFFFFF));
		dl_roundrect(ui->dl, 212, 199, 22, 14, 3, g->brush.color);
	}
	if (ui_button(ui, 240, 197, 76, 18, G_X " Undo", false)) { canvas_undo(c); toast(g, "Undo"); }
	if (ui_button(ui, 210, 219, 52, 18, "Design", false)) {
		canvas_snapshot(c);
		char msg[40];
		if (part == PART_FACE) { l->faceTpl = (uint8_t)((l->faceTpl + 1) % FACE_TPLS); snprintf(msg, sizeof msg, "Face: %s", FACE_TPL_NAMES[l->faceTpl]); }
		else if (part == PART_TAIL) { l->tailTpl = (uint8_t)((l->tailTpl + 1) % TAIL_TPLS); snprintf(msg, sizeof msg, "Tail: %s", TAIL_TPL_NAMES[l->tailTpl]); }
		else { l->finTpl = (uint8_t)((l->finTpl + 1) % FIN_TPLS); snprintf(msg, sizeof msg, "Fin: %s", FIN_TPL_NAMES[l->finTpl]); }
		apply_template(g, g->sel, part);
		g->looksDirty = true;
		toast(g, msg);
	}
	if (ui_button(ui, 264, 219, 52, 18, "Clear", false)) { canvas_clear(c); toast(g, "Cleared (" G_X " to undo)"); }
	if (ui->in && (ui->in->down & BTN_X)) { canvas_undo(c); toast(g, "Undo"); }
}

static void ui_hair(UI* ui)
{
	Look* l = &ui->g->looks[ui->g->sel];
	ui_choice(ui, 50, 20, "Style", HAIR_STYLE_NAMES, HAIR_STYLES, &l->hairStyle);
	ui_choice(ui, 76, 20, "Texture", HAIR_DESIGN_NAMES, HAIR_DESIGNS, &l->hairDesign);
	ui_label(ui, 102, 22, "Colour");
	ui_swatches(ui, 62, 102, 254, 22, PAL_HAIR, NUM_HAIR_COLS, 16, &l->hairColor, NULL);
	ui_label(ui, 128, 22, "Tips");
	ui_swatches(ui, 62, 128, 254, 22, PAL_HAIR, NUM_HAIR_COLS, 16, &l->hairTip, NULL);
	ui_label(ui, 156, 20, "Length");
	ui_slider(ui, 1, 70, 156, 240, 20, &l->hairLen);
	ui_label(ui, 182, 20, "Float");
	ui_slider(ui, 2, 70, 182, 240, 20, &l->hairFloat);
	if (ui->dl) dl_text(ui->dl, 160, 222, 0.36f, UI_DIM, TXT_CENTER | TXT_VCENTER, "Each lock is a flat textured hair card");
}

static void ui_style(UI* ui)
{
	Look* l = &ui->g->looks[ui->g->sel];
	ui_label(ui, 48, 20, "Skin");
	ui_swatches(ui, 62, 48, 254, 20, PAL_SKIN, NUM_SKIN_COLS, 8, &l->skin, NULL);
	ui_label(ui, 72, 20, "Tail");
	ui_swatches(ui, 62, 72, 254, 20, PAL_TAIL, NUM_TAIL_COLS, 16, &l->tailBase, NULL);
	ui_label(ui, 96, 20, "Accent");
	ui_swatches(ui, 62, 96, 254, 20, PAL_TAIL, NUM_TAIL_COLS, 16, &l->tailAccent, NULL);
	ui_label(ui, 120, 20, "Fin");
	ui_swatches(ui, 62, 120, 254, 20, PAL_TAIL, NUM_TAIL_COLS, 16, &l->finBase, NULL);
	ui_choice(ui, 144, 20, "Fin shape", FIN_SHAPE_NAMES, FIN_SHAPES, &l->finShape);
	ui_label(ui, 168, 20, "Fin size");
	ui_slider(ui, 3, 70, 168, 240, 20, &l->finSize);
	ui_choice(ui, 192, 20, "Crown", CROWN_NAMES, CROWN_STYLES, &l->crown);
	ui_label(ui, 216, 20, "Metal");
	ui_swatches(ui, 62, 216, 254, 20, PAL_METAL, NUM_METAL_COLS, 6, &l->crownMetal, NULL);
}

static void ui_run(Game* g, DrawList* dl, const Input* in)
{
	UI ui = { g, dl, in, false };
	if (dl) {
		dl->depth = 0;
		dl_rect(dl, 0, 0, 320, 240, HEXC(0x0E3456), HEXC(0x0E3456), HEXC(0x061528), HEXC(0x061528));
	}
	// twin pills (tap the selected one to rename her)
	for (int i = 0; i < 2; i++) {
		float x = 4 + i * 82, y = 3, w = 78, h = 19;
		bool s = g->sel == i;
		if (dl) {
			dl_roundrect(dl, x, y, w, h, 9, s ? HEXC(0xF6F0FF) : col_alpha(HEXC(0xFFFFFF), 0.1f));
			Col tc = PAL_TAIL[g->looks[i].tailBase];
			dl_circle(dl, v2(x + 10, y + h * 0.5f), 5, col_lerp(tc, HEXC(0xFFFFFF), 0.3f), tc, 12);
			dl_text(dl, x + w * 0.5f + 5, y + h * 0.5f, 0.42f, s ? HEXC(0x2A2350) : UI_DIM, TXT_CENTER | TXT_VCENTER, g->looks[i].name);
		}
		if (in && in->touchDown && hit(in, x, y, w, h)) {
			if (s) g->renameRequest = i;
			else { g->sel = i; g->painting = false; }
		}
	}
	if (ui_button(&ui, 236, 3, 80, 19, g->swimMode ? G_B " Studio" : G_A " Swim", g->swimMode)) g->swimMode = !g->swimMode;

	if (g->swimMode) {
		if (dl) {
			dl_roundrect(dl, 20, 40, 280, 180, 12, col_alpha(HEXC(0xFFFFFF), 0.07f));
			dl_text(dl, 160, 66, 0.7f, UI_TEXT, TXT_CENTER | TXT_VCENTER, "Swim test");
			dl_text(dl, 160, 98, 0.45f, UI_DIM, TXT_CENTER | TXT_VCENTER, G_CPAD " steer and dive");
			dl_text(dl, 160, 120, 0.45f, UI_DIM, TXT_CENTER | TXT_VCENTER, "Hold " G_A " to swim");
			dl_text(dl, 160, 142, 0.45f, UI_DIM, TXT_CENTER | TXT_VCENTER, G_B " back to the studio");
			dl_text(dl, 160, 184, 0.38f, col_alpha(UI_PINK, 0.9f), TXT_CENTER | TXT_VCENTER, "The open ocean is coming in the next build");
		}
		return;
	}

	static const char* const TABS[TAB_COUNT] = { "Face", "Tail", "Fin", "Hair", "Style" };
	for (int i = 0; i < TAB_COUNT; i++)
		if (ui_button(&ui, 4 + i * 63, 25, 60, 18, TABS[i], g->tab == i) && g->tab != i) {
			g->tab = i;
			g->painting = false;
			g->camYaw = 0;
		}

	switch (g->tab) {
	case TAB_FACE: ui_paint(&ui, PART_FACE); break;
	case TAB_TAIL: ui_paint(&ui, PART_TAIL); break;
	case TAB_FIN: ui_paint(&ui, PART_FIN); break;
	case TAB_HAIR: ui_hair(&ui); break;
	default: ui_style(&ui); break;
	}

	if (dl && g->toastT > 0) {
		float a = clampf(g->toastT * 2, 0, 1);
		dl_roundrect(dl, 40, 52, 130, 18, 9, col_alpha(HEXC(0x061528), 0.8f * a));
		dl_text(dl, 105, 61, 0.4f, col_alpha(UI_ACCENT, a), TXT_CENTER | TXT_VCENTER, g->toast);
	}
	if (in && ui.changed) g->looksDirty = true;
}

// ------------------------------------------------------------------ update

static void update_camera(Game* g, const Input* in, float dt)
{
	Mermaid* m = &g->twins[g->sel];
	V3 focus, eyeT;
	if (g->swimMode) {
		V3 H = v3(sinf(m->yaw), 0, cosf(m->yaw));
		focus = v3madd(m->pos, H, 0.5f);
		eyeT = v3add(v3madd(m->pos, H, -2.1f), v3(0, 0.6f, 0));
	} else {
		float dist;
		switch (g->tab) {
		case TAB_FACE: focus = m->headC; dist = 0.42f; break;
		case TAB_TAIL: focus = mermaid_tail_point(m, 0.5f); dist = 1.85f; break;
		case TAB_FIN: focus = v3madd(mermaid_tail_point(m, 1.0f), m->body.y, -m->finBase * 0.45f); dist = 1.0f; break;
		case TAB_HAIR: focus = v3madd(m->headC, m->body.y, -0.15f); dist = 1.0f; break;
		default: focus = v3madd(m->pos, m->body.y, -0.1f); dist = 2.6f; break;
		}
		if (in->held & BTN_UP) g->camZoom -= dt * 0.8f;
		if (in->held & BTN_DOWN) g->camZoom += dt * 0.8f;
		g->camZoom = clampf(g->camZoom, 0.55f, 1.8f);
		dist *= g->camZoom;
		g->camYaw += in->stickX * 1.8f * dt;
		g->camPitch = clampf(g->camPitch - in->stickY * 1.3f * dt, -0.8f, 1.0f);
		float py = g->camPitch + 0.06f;
		eyeT = v3add(focus, v3mul(v3(sinf(g->camYaw) * cosf(py), sinf(py), cosf(g->camYaw) * cosf(py)), dist));
	}
	// stay inside the grotto
	float r = sqrtf(eyeT.x * eyeT.x + eyeT.z * eyeT.z);
	if (r > 5.0f) { eyeT.x *= 5.0f / r; eyeT.z *= 5.0f / r; }
	if (eyeT.y < -1.3f) eyeT.y = -1.3f;
	float k = g->camInit ? 1 - expf(-6.0f * dt) : 1;
	g->camEye = v3lerp(g->camEye, eyeT, k);
	g->camTarget = v3lerp(g->camTarget, focus, k);
	g->camInit = true;
}

void game_update(Game* g, const Input* in, float dt)
{
	g->time += dt;
	if (in->down & BTN_L) { g->sel = 0; g->painting = false; }
	if (in->down & BTN_R) { g->sel = 1; g->painting = false; }
	if (!g->swimMode && (in->down & BTN_A)) g->swimMode = true;
	else if (g->swimMode && (in->down & BTN_B)) g->swimMode = false;
	if (!in->touch) g->activeSlider = -1;

	ui_run(g, NULL, in);

	Mermaid* m = &g->twins[g->sel];
	float thrust = g->swimMode && (in->held & BTN_A) ? 1.0f : 0.0f;
	float sy = g->swimMode ? in->stickX : 0, sp = g->swimMode ? -in->stickY : 0;
	mermaid_update(m, sy, sp, thrust, g->swimMode, STUDIO_POS, dt, g->time);
	if (thrust > 0 && (rng_next(&g->rng) & 7) == 0) world_bubbles(g, mermaid_tail_point(m, 1.0f), 1, 0.1f);
	update_camera(g, in, dt);
	world_update(g, dt);

	if (g->toastT > 0) g->toastT -= dt;
	// save a little while after the last edit, never mid-stroke
	g->idleT = in->touch ? 0 : g->idleT + dt;
	if (g->idleT > 2.5f) {
		bool any = g->looksDirty;
		for (int t = 0; t < 2; t++)
			for (int p = 0; p < 3; p++) any |= g->canvas[t][p].dirty;
		if (any) game_save(g, false);
	}
}

void game_render(Game* g, Frame3D* top, DrawList* bot)
{
	Camera cam;
	cam.eye = g->camEye;
	cam.target = g->camTarget;
	cam.fovy = 50.0f * PI_F / 180.0f;
	cam.focus = v3dist(cam.eye, cam.target);
	r3_begin(top, &cam);
	world_lighting(&top->light, g->time);
	top->clear = RGBA((int)(top->light.fogR * 255), (int)(top->light.fogG * 255), (int)(top->light.fogB * 255), 255);
	world_draw(g, top);
	mermaid_draw(&g->twins[g->sel], top);
	r3_finish(top);

	dl_clear(bot);
	ui_run(g, bot, NULL);
}
