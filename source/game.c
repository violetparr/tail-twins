// game.c - studio & swim modes, camera, and the touch-screen studio:
// five paint canvases, a colour wheel, hair/body/finish/water settings.
#include "game.h"
#include "tex.h"
#include "custom.h"
#include <stdio.h>
#include <string.h>

// 3DS system-font button glyphs (private-use codepoints, UTF-8)
#define G_A    "\xEE\x80\x80"
#define G_B    "\xEE\x80\x81"
#define G_X    "\xEE\x80\x82"
#define G_Y    "\xEE\x80\x83"
#define G_CPAD "\xEE\x81\xB7"

static float wrap_pi(float a)
{
	while (a > 3.14159265f) a -= 6.2831853f;
	while (a < -3.14159265f) a += 6.2831853f;
	return a;
}

static const V3 STUDIO_POS = { 0.0f, 0.38f, 0.0f };
static const char* const PART_FILES[PARTS] = { "face", "top", "tail", "fins", "locks" };
static const char* const TAB_NAMES[TAB_COUNT] = { "Face", "Top", "Tail", "Fins", "Locks", "Hair", "Body", "Shine", "Water" };

static const Col UI_ACCENT = HEXC(0x6FE3E8);
static const Col UI_TEXT = HEXC(0xEAF8FF);
static const Col UI_DIM = HEXC(0x9CC4D8);
static const Col UI_DARK = HEXC(0x10243E);
static const Col UI_PINK = HEXC(0xF6A8D0);

enum { SL_WHEEL = 100, SL_VALUE, SL_SIZE, SL_OPAC, SL_LEN, SL_VOL, SL_WILD, SL_SHINE, SL_TLEN, SL_TWID, SL_FIN,
       SL_RIPPLE, SL_FLUTTER, SL_FLOAT, SL_HSOFT, SL_FSOFT, SL_SWAY };

static void toast(Game* g, const char* msg)
{
	strncpy(g->toast, msg, sizeof(g->toast) - 1);
	g->toast[sizeof(g->toast) - 1] = 0;
	g->toastT = 1.8f;
}

static int tab_part(int tab) { return tab <= TAB_LOCKS ? tab : -1; }

static Col part_base(const Look* l, int part)
{
	switch (part) {
	case PART_FACE: case PART_TOP: return l->skin;
	case PART_TAIL: return l->tail;
	default: return 0;
	}
}

static void apply_template(Game* g, int twin, int part)
{
	Look* l = &g->looks[twin];
	Canvas* c = &g->canvas[twin][part];
	Col a = 0, b = 0;
	switch (part) {
	case PART_TOP: a = l->top; b = l->scales; break;
	case PART_TAIL: a = l->scales; b = l->tail; break;
	case PART_FIN: a = l->fins; b = l->scales; break;
	case PART_LOCK: a = l->hairColor; b = l->hairTip; break;
	default: break;
	}
	tpl_apply(part, g_tex[c->tex].px, l->tpl[part], a, b);
	tex_touch(c->tex);
	c->dirty = true;
	l->painted &= (uint8_t)~(1u << part);
}

static void canvas_path(const Game* g, int twin, int part, char* out, size_t n)
{
	snprintf(out, n, "%s/twin%d_%s.raw", g->saveDir, twin, PART_FILES[part]);
}

void game_init(Game* g, const char* saveDir, uint32_t seed)
{
	memset(g, 0, sizeof(*g));
	g->rng = seed ? seed : 12345;
	g->activeSlider = -1;
	g->renameRequest = -1;
	g->camZoom = 1.0f;
	g->group = GROUP_PAINT;
	g->tab = TAB_FACE;
	g->shineTarget = CT_TAIL;
	strncpy(g->saveDir, saveDir ? saveDir : "", sizeof(g->saveDir) - 1);
	tex_init_all();
	custom_available(); // unpacks the bundled model and its texture, if there is one
	look_default(&g->looks[0], 0);
	look_default(&g->looks[1], 1);
	char path[192];
	if (g->saveDir[0]) {
		snprintf(path, sizeof(path), "%s/twins.sav", g->saveDir);
		looks_load(path, g->looks);
	}
	if (custom_available()) {
		// one mermaid: the imported model, styled from the Water tab
		for (int t = 0; t < 2; t++) g->looks[t].model = 1;
		g->sel = 0;
		g->group = GROUP_STYLE;
		g->tab = TAB_WATER;
	}
	for (int t = 0; t < 2; t++) {
		for (int p = 0; p < PARTS; p++) {
			int id = TEX_PART(t, p);
			canvas_init(&g->canvas[t][p], id, p);
			canvas_path(g, t, p, path, sizeof(path));
			if (!g->saveDir[0] || !pixels_load(path, g_tex[id].px, g_tex[id].w * g_tex[id].h)) {
				uint8_t painted = g->looks[t].painted;
				apply_template(g, t, p);
				g->looks[t].painted = painted & (uint8_t)~(1u << p);
			}
			g->canvas[t][p].dirty = false;
			tex_touch(id);
		}
		mermaid_init(&g->twins[t], &g->looks[t], t, STUDIO_POS);
	}
	g->brush.tool = TOOL_PEN;
	g->brush.color = HEXC(0xF070A8);
	g->brush.mirror = true;
	g->brushSize = 30;
	g->brushOpacity = 100;
	static const Col REC[6] = { HEXC(0x1A1420), HEXC(0xFFFFFF), HEXC(0xF070A8), HEXC(0x40D0E0), HEXC(0xF0C840), HEXC(0x8A4AD8) };
	memcpy(g->recent, REC, sizeof(REC));
	world_init(g);
	ocean_init(&g->ocean);
	g->camFov = 50;
	story_init(g);
	if (g->saveDir[0]) {
		char opath[192];
		snprintf(opath, sizeof(opath), "%s/ocean.sav", g->saveDir);
		ocean_load(&g->ocean, opath);
	}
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
		for (int p = 0; p < PARTS; p++) {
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

// ------------------------------------------------------------------ immediate-mode UI
// The same code handles input (dl == NULL) and drawing (in == NULL).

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
		float sc = h < 17 ? 0.36f : 0.4f;
		dl_text(ui->dl, x + w * 0.5f, y + h * 0.5f, sc, selected ? UI_DARK : UI_TEXT, TXT_CENTER | TXT_VCENTER, label);
	}
	return ui->in && ui->in->touchDown && hit(ui->in, x, y, w, h);
}

static void ui_label(UI* ui, float x, float y, float h, const char* s)
{
	if (ui->dl) dl_text(ui->dl, x, y + h * 0.5f, 0.36f, UI_DIM, TXT_LEFT | TXT_VCENTER, s);
}

// grid of mutually exclusive choices
static void ui_grid(UI* ui, float x, float y, float w, float h, int cols, const char* const* names, int n, uint8_t* v)
{
	const float gap = 2;
	int rows = (n + cols - 1) / cols;
	float bw = (w - gap * (cols - 1)) / cols, bh = (h - gap * (rows - 1)) / rows;
	for (int i = 0; i < n; i++) {
		float bx = x + (i % cols) * (bw + gap), by = y + (i / cols) * (bh + gap);
		if (ui_button(ui, bx, by, bw, bh, names[i], *v == i) && *v != i) { *v = (uint8_t)i; ui->changed = true; }
	}
}

static void ui_slider(UI* ui, int id, float x0, float y, float w, float h, uint8_t* v)
{
	if (ui->in) {
		if (ui->in->touchDown && hit(ui->in, x0 - 6, y - 3, w + 12, h + 6)) ui->g->activeSlider = id;
		if (ui->in->touch && ui->g->activeSlider == id) {
			int nv = (int)((ui->in->tx - x0) / w * 100.0f + 0.5f);
			nv = nv < 0 ? 0 : (nv > 100 ? 100 : nv);
			if (nv != *v) { *v = (uint8_t)nv; ui->changed = true; }
		}
	}
	if (!ui->dl) return;
	float cy = y + h * 0.5f, f = *v / 100.0f;
	dl_roundrect(ui->dl, x0, cy - 2.5f, w, 5, 2.5f, col_alpha(HEXC(0xFFFFFF), 0.15f));
	dl_roundrect(ui->dl, x0, cy - 2.5f, w * f + 2.5f, 5, 2.5f, UI_ACCENT);
	dl_circle(ui->dl, v2(x0 + w * f, cy), 5.5f, HEXC(0xFFFFFF), HEXC(0xD8F4F8), 14);
}

static void ui_swatch_row(UI* ui, float x, float y, float w, float h, const Col* cols, int n, int perRow, Col* target)
{
	int rows = (n + perRow - 1) / perRow;
	float sw = w / perRow, sh = h / rows;
	for (int i = 0; i < n; i++) {
		float sx = x + (i % perRow) * sw, sy = y + (i / perRow) * sh;
		if (ui->in && ui->in->touchDown && hit(ui->in, sx, sy, sw, sh)) { *target = cols[i] | 0xFF000000u; ui->changed = true; }
		if (ui->dl) {
			bool s = (*target | 0xFF000000u) == (cols[i] | 0xFF000000u);
			if (s) dl_roundrect(ui->dl, sx, sy, sw, sh, 3, HEXC(0xFFFFFF));
			dl_roundrect(ui->dl, sx + 1.5f, sy + 1.5f, sw - 3, sh - 3, 2.5f, cols[i] | 0xFF000000u);
		}
	}
}

typedef struct { float cx, cy, r, vx, vy, vw, vh, sx, sy, sw, sh; } Picker;

// Colour wheel (hue around, saturation outward) plus a brightness bar.
static bool ui_picker(UI* ui, const Picker* P, Col* target)
{
	Game* g = ui->g;
	bool changed = false;
	bool editing = g->pickFor == target && (g->activeSlider == SL_WHEEL || g->activeSlider == SL_VALUE);
	if (!editing) {
		float h, s, v;
		col_to_hsv(*target, &h, &s, &v);
		if (g->pickFor != target || s > 0.02f) g->pickH = h;
		if (g->pickFor != target || v > 0.02f) g->pickS = s;
		g->pickV = v;
		g->pickFor = target;
	}
	if (ui->in) {
		const Input* in = ui->in;
		float dx = in->tx - P->cx, dy = in->ty - P->cy;
		float d = sqrtf(dx * dx + dy * dy);
		if (in->touchDown && d <= P->r + 4) { g->activeSlider = SL_WHEEL; g->pickFor = target; }
		if (in->touchDown && hit(in, P->vx - 4, P->vy - 3, P->vw + 8, P->vh + 6)) { g->activeSlider = SL_VALUE; g->pickFor = target; }
		if (in->touch && g->pickFor == target && g->activeSlider == SL_WHEEL) {
			float h = atan2f(dy, dx) / TAU_F;
			g->pickH = h < 0 ? h + 1 : h;
			g->pickS = clampf(d / P->r, 0, 1);
			if (g->pickV < 0.08f) g->pickV = 1.0f; // picking a hue on a black colour: light it up
			changed = true;
		}
		if (in->touch && g->pickFor == target && g->activeSlider == SL_VALUE) {
			g->pickV = clampf(1.0f - (in->ty - P->vy) / P->vh, 0, 1);
			changed = true;
		}
		if (changed) { *target = col_hsv(g->pickH, g->pickS, g->pickV, 1.0f); ui->changed = true; }
	}
	if (ui->dl) {
		DrawList* dl = ui->dl;
		const int SEG = 36;
		Col mid = col_hsv(0, 0, g->pickV, 1);
		dl_circle(dl, v2(P->cx, P->cy), P->r + 2, HEXC(0x0A1A30), HEXC(0x0A1A30), 24);
		for (int i = 0; i < SEG; i++) {
			float a0 = TAU_F * i / SEG, a1 = TAU_F * (i + 1) / SEG;
			dl_tri(dl, v2(P->cx, P->cy), mid, v2(P->cx + cosf(a0) * P->r, P->cy + sinf(a0) * P->r), col_hsv((float)i / SEG, 1, g->pickV, 1),
			       v2(P->cx + cosf(a1) * P->r, P->cy + sinf(a1) * P->r), col_hsv((float)(i + 1) / SEG, 1, g->pickV, 1));
		}
		V2 mk = v2(P->cx + cosf(g->pickH * TAU_F) * g->pickS * P->r, P->cy + sinf(g->pickH * TAU_F) * g->pickS * P->r);
		dl_ring(dl, mk, 3.5f, 5.5f, HEXC(0xFFFFFF), HEXC(0xFFFFFF), 12);
		dl_ring(dl, mk, 5.5f, 6.5f, HEXC(0x000000), HEXC(0x000000), 12);
		Col top = col_hsv(g->pickH, g->pickS, 1, 1);
		dl_roundrect(dl, P->vx - 1.5f, P->vy - 1.5f, P->vw + 3, P->vh + 3, 3, HEXC(0x0A1A30));
		dl_rect(dl, P->vx, P->vy, P->vw, P->vh, top, top, HEXC(0x000000), HEXC(0x000000));
		float vy = P->vy + (1 - g->pickV) * P->vh;
		dl_rect_solid(dl, P->vx - 2, vy - 1.5f, P->vw + 4, 3, HEXC(0xFFFFFF));
		if (P->sw > 0) {
			dl_roundrect(dl, P->sx, P->sy, P->sw, P->sh, 4, HEXC(0xFFFFFF));
			dl_roundrect(dl, P->sx + 2, P->sy + 2, P->sw - 4, P->sh - 4, 3, *target | 0xFF000000u);
		}
	}
	return changed;
}

// ------------------------------------------------------------------ paint tabs

typedef struct { float x0, y0, sc; int w, h; } CanvasView;

static CanvasView canvas_view(int part)
{
	CanvasView v;
	v.w = PART_W[part]; v.h = PART_H[part];
	v.sc = (part == PART_FACE || part == PART_FIN) ? 1.45f : 0.74f;
	v.x0 = 4 + (202 - v.w * v.sc) * 0.5f;
	v.y0 = 46;
	return v;
}

static void canvas_backdrop(UI* ui, int part, const CanvasView* v, Col base)
{
	DrawList* dl = ui->dl;
	const Look* l = &ui->g->looks[ui->g->sel];
	float W = v->w * v->sc, H = v->h * v->sc;
	if (part == PART_FACE) { dl_rect_solid(dl, v->x0, v->y0, W, H, base); return; }
	if (part == PART_FIN || part == PART_LOCK) { // checkerboard = transparent
		for (int y = 0; y < 12; y++)
			for (int x = 0; x < 12; x++)
				if ((x + y) & 1) dl_rect_solid(dl, v->x0 + x * W / 12, v->y0 + y * H / 12, W / 12, H / 12, col_alpha(HEXC(0xFFFFFF), 0.06f));
		return;
	}
	if (part == PART_TAIL) {
		for (int i = 0; i < 24; i++) {
			float v0 = i / 24.0f, v1 = (i + 1) / 24.0f, w0, w1, d;
			tail_profile(v0, &w0, &d);
			tail_profile(v1, &w1, &d);
			float h0 = w0 / (2 * TAIL_TEX_HALFW) * W, h1 = w1 / (2 * TAIL_TEX_HALFW) * W, cx = v->x0 + W * 0.5f;
			dl_quad(dl, v2(cx - h0, v->y0 + v0 * H), base, v2(cx + h0, v->y0 + v0 * H), base,
			        v2(cx + h1, v->y0 + v1 * H), base, v2(cx - h1, v->y0 + v1 * H), base);
		}
		return;
	}
	// outfit: front and back silhouettes
	for (int half = 0; half < 2; half++) {
		float hx = v->x0 + half * W * 0.5f, hwid = W * 0.5f;
		for (int i = 0; i < 30; i++) {
			float y0 = TOP_H_M * (1 - i / 30.0f), y1 = TOP_H_M * (1 - (i + 1) / 30.0f);
			float w0 = torso_halfwidth(l->figure, y0) / TOP_W_M * hwid, w1 = torso_halfwidth(l->figure, y1) / TOP_W_M * hwid;
			float py0 = v->y0 + i / 30.0f * H, py1 = v->y0 + (i + 1) / 30.0f * H, cx = hx + hwid * 0.5f;
			dl_quad(dl, v2(cx - w0, py0), base, v2(cx + w0, py0), base, v2(cx + w1, py1), base, v2(cx - w1, py1), base);
		}
	}
}

static void canvas_guides(UI* ui, int part, const CanvasView* v)
{
	DrawList* dl = ui->dl;
	const Game* g = ui->g;
	const Look* l = &g->looks[g->sel];
	float W = v->w * v->sc, H = v->h * v->sc;
	Col line = col_alpha(HEXC(0xFFFFFF), 0.4f), axis = col_alpha(UI_ACCENT, 0.35f);
	if (part == PART_FACE) {
		V2 prev = { 0, 0 };
		for (int i = 0; i <= 48; i++) {
			float u, vv;
			head_outline_uv(l->head, TAU_F * i / 48, &u, &vv);
			V2 p = v2(v->x0 + u * W, v->y0 + vv * H);
			if (i > 0) dl_line(dl, prev, p, 1, line, line);
			prev = p;
		}
	} else if (part == PART_TAIL) {
		for (int i = 0; i < 24; i++) {
			float v0 = i / 24.0f, v1 = (i + 1) / 24.0f, w0, w1, d;
			tail_profile(v0, &w0, &d);
			tail_profile(v1, &w1, &d);
			float h0 = w0 / (2 * TAIL_TEX_HALFW) * W, h1 = w1 / (2 * TAIL_TEX_HALFW) * W, cx = v->x0 + W * 0.5f;
			Col dark = col_alpha(HEXC(0x061528), 0.7f);
			dl_quad(dl, v2(v->x0, v->y0 + v0 * H), dark, v2(cx - h0, v->y0 + v0 * H), dark, v2(cx - h1, v->y0 + v1 * H), dark, v2(v->x0, v->y0 + v1 * H), dark);
			dl_quad(dl, v2(cx + h0, v->y0 + v0 * H), dark, v2(v->x0 + W, v->y0 + v0 * H), dark, v2(v->x0 + W, v->y0 + v1 * H), dark, v2(cx + h1, v->y0 + v1 * H), dark);
		}
	} else if (part == PART_TOP) {
		dl_line(dl, v2(v->x0 + W * 0.5f, v->y0), v2(v->x0 + W * 0.5f, v->y0 + H), 1.5f, line, line);
		dl_text(dl, v->x0 + W * 0.25f, v->y0 + 8, 0.34f, col_alpha(UI_TEXT, 0.7f), TXT_CENTER | TXT_VCENTER, "Front");
		dl_text(dl, v->x0 + W * 0.75f, v->y0 + 8, 0.34f, col_alpha(UI_TEXT, 0.7f), TXT_CENTER | TXT_VCENTER, "Back");
	} else if (part == PART_FIN) {
		dl_circle(dl, v2(v->x0 + W * 0.5f, v->y0 + 2), 4, UI_PINK, col_alpha(UI_PINK, 0.3f), 12);
		dl_text(dl, v->x0 + W * 0.5f + 8, v->y0 + 8, 0.32f, col_alpha(UI_PINK, 0.9f), TXT_LEFT | TXT_VCENTER, "tail tip");
	} else if (part == PART_LOCK) {
		V2 pl = { 0, 0 }, pr = { 0, 0 };
		for (int i = 0; i <= 20; i++) {
			float u = i / 20.0f;
			float hw = 0.5f * (0.5f + 0.5f * smoothstepf(0, 0.14f, u)) * (1.0f - 0.4f * powf(u, 1.6f));
			V2 a = v2(v->x0 + W * (0.5f - hw), v->y0 + u * H), b = v2(v->x0 + W * (0.5f + hw), v->y0 + u * H);
			if (i > 0) { dl_line(dl, pl, a, 1, line, line); dl_line(dl, pr, b, 1, line, line); }
			pl = a; pr = b;
		}
	}
	if (g->brush.mirror) {
		if (part == PART_TOP) {
			dl_line(dl, v2(v->x0 + W * 0.25f, v->y0 + 14), v2(v->x0 + W * 0.25f, v->y0 + H), 1, axis, axis);
			dl_line(dl, v2(v->x0 + W * 0.75f, v->y0 + 14), v2(v->x0 + W * 0.75f, v->y0 + H), 1, axis, axis);
		} else {
			dl_line(dl, v2(v->x0 + W * 0.5f, v->y0 + (part == PART_FIN ? 14 : 0)), v2(v->x0 + W * 0.5f, v->y0 + H), 1, axis, axis);
		}
	}
}

static void mark_painted(Game* g, int part)
{
	g->looks[g->sel].painted |= (uint8_t)(1u << part);
	if (part == PART_LOCK && g->looks[g->sel].design != DESIGN_PAINTED) {
		g->looks[g->sel].design = DESIGN_PAINTED;
		toast(g, "Locks now use your drawing");
	}
	g->looksDirty = true;
}

static void push_recent(Game* g, Col c)
{
	c |= 0xFF000000u;
	int k = 5;
	for (int i = 0; i < 6; i++) if (g->recent[i] == c) { k = i; break; }
	for (int i = k; i > 0; i--) g->recent[i] = g->recent[i - 1];
	g->recent[0] = c;
}

static void ui_paint(UI* ui, int part)
{
	Game* g = ui->g;
	Look* l = &g->looks[g->sel];
	Canvas* c = &g->canvas[g->sel][part];
	CanvasView v = canvas_view(part);
	Col base = part_base(l, part);
	float W = v.w * v.sc, H = v.h * v.sc;
	g->brush.size = 0.8f + g->brushSize / 100.0f * 9.0f * (v.w > 128 ? 1.5f : 1.0f);
	g->brush.opacity = 0.08f + g->brushOpacity / 100.0f * 0.92f;

	if (ui->in) {
		const Input* in = ui->in;
		float tx = (in->tx - v.x0) / v.sc, ty = (in->ty - v.y0) / v.sc;
		if (in->touchDown && hit(in, v.x0, v.y0, W, H)) {
			g->painting = true;
			if (part == PART_TOP) g->paintBack = tx >= v.w * 0.5f;
			if (canvas_press(c, &g->brush, tx, ty, base)) {
				toast(g, "Picked colour");
				push_recent(g, g->brush.color);
			} else {
				mark_painted(g, part);
				if (g->brush.tool != TOOL_ERASE) push_recent(g, g->brush.color);
			}
		} else if (in->touch && g->painting) {
			canvas_drag(c, &g->brush, tx, ty);
		}
		if (!in->touch && g->painting) { canvas_release(c); g->painting = false; }
		if (in->touch) { g->cursorX = in->tx; g->cursorY = in->ty; }
	}

	if (ui->dl) {
		DrawList* dl = ui->dl;
		dl_rect_solid(dl, 4, 44, 202, 194, col_alpha(HEXC(0x000000), 0.25f));
		canvas_backdrop(ui, part, &v, base);
		dl_image(dl, c->tex, v.x0, v.y0, W, H);
		canvas_guides(ui, part, &v);
		if (g->painting && g->brush.tool != TOOL_FILL) {
			float r = g->brush.size * v.sc;
			dl_ring(dl, v2((float)g->cursorX, (float)g->cursorY), r, r + 1.2f, col_alpha(HEXC(0xFFFFFF), 0.8f), col_alpha(HEXC(0xFFFFFF), 0.8f), 16);
		}
	}

	static const char* const TOOLS[TOOL_COUNT] = { "Pen", "Air", "Fill", "Erase", "Pick" };
	for (int i = 0; i < TOOL_COUNT; i++) {
		float x = 210 + (i % 3) * 36, y = 44 + (i / 3) * 18;
		if (ui_button(ui, x, y, 34, 16, TOOLS[i], g->brush.tool == i)) g->brush.tool = i;
	}
	if (ui_button(ui, 282, 62, 34, 16, "Mirror", g->brush.mirror)) g->brush.mirror = !g->brush.mirror;
	ui_label(ui, 210, 81, 12, "Size");
	ui_slider(ui, SL_SIZE, 238, 81, 76, 12, &g->brushSize);
	ui_label(ui, 210, 96, 12, "Opac.");
	ui_slider(ui, SL_OPAC, 238, 96, 76, 12, &g->brushOpacity);
	Picker P = { 244, 145, 31, 281, 113, 11, 63, 297, 113, 19, 30 };
	ui_picker(ui, &P, &g->brush.color);
	ui_swatch_row(ui, 210, 180, 106, 14, g->recent, 6, 6, &g->brush.color);
	if (ui_button(ui, 210, 198, 34, 17, "Undo", false) || (ui->in && (ui->in->down & BTN_X))) { canvas_undo(c); toast(g, "Undo"); }
	if (ui_button(ui, 246, 198, 34, 17, "Design", false)) {
		canvas_snapshot(c);
		l->tpl[part] = (uint8_t)((l->tpl[part] + 1) % TPL_COUNT[part]);
		apply_template(g, g->sel, part);
		if (part == PART_LOCK && l->tpl[part] < 4) l->design = DESIGN_PAINTED;
		g->looksDirty = true;
	}
	if (ui_button(ui, 282, 198, 34, 17, "Clear", false)) { canvas_clear(c); mark_painted(g, part); toast(g, "Cleared - " G_X " undoes"); }
	if (ui->dl) {
		char s[40];
		snprintf(s, sizeof s, "%s design: %s", part == PART_FIN ? "Fin" : part == PART_TOP ? "Top" : TAB_NAMES[part],
		         TPL_NAMES[part][l->tpl[part] % TPL_COUNT[part]]);
		dl_text(ui->dl, 263, 226, 0.34f, UI_DIM, TXT_CENTER | TXT_VCENTER, s);
	}
}

// ------------------------------------------------------------------ style tabs

static const Picker STYLE_PICKER = { 250, 86, 37, 292, 49, 10, 74, 305, 49, 11, 74 };

static void request_regen(Game* g, int partsMask) { g->regen |= (uint8_t)partsMask; }

static void ui_hair(UI* ui)
{
	Game* g = ui->g;
	Look* l = &g->looks[g->sel];
	ui_label(ui, 8, 44, 32, "Back");
	ui_grid(ui, 40, 44, 166, 32, 3, BACK_NAMES, BACK_STYLES, &l->back);
	ui_label(ui, 8, 80, 32, "Front");
	ui_grid(ui, 40, 80, 166, 32, 3, FRONT_NAMES, FRONT_STYLES, &l->front);
	ui_label(ui, 8, 116, 32, "Locks");
	ui_grid(ui, 40, 116, 166, 32, 3, DESIGN_NAMES, HAIR_DESIGNS, &l->design);
	const char* labels[4] = { "Length", "Volume", "Wild", "Shine" };
	uint8_t* vals[4] = { &l->hairLen, &l->hairVolume, &l->hairWild, &l->hairShine };
	for (int i = 0; i < 4; i++) {
		ui_label(ui, 8, 153 + i * 16, 12, labels[i]);
		ui_slider(ui, SL_LEN + i, 54, 153 + i * 16, 150, 12, vals[i]);
	}
	static const char* const TGT[2] = { "Roots", "Tips" };
	uint8_t t = (uint8_t)g->hairTarget;
	ui_grid(ui, 8, 219, 198, 17, 2, TGT, 2, &t);
	g->hairTarget = t;
	Col* target = g->hairTarget ? &l->hairTip : &l->hairColor;
	if (ui_picker(ui, &STYLE_PICKER, target)) request_regen(g, 1 << PART_LOCK);
	Col before = *target;
	ui_swatch_row(ui, 210, 130, 106, 30, PRESET_HAIR, NUM_PRESETS, 6, target);
	if (*target != before) request_regen(g, 1 << PART_LOCK);
	if (ui->dl) dl_text(ui->dl, 263, 174, 0.33f, UI_DIM, TXT_CENTER | TXT_VCENTER, "Paint your own locks");
	if (ui->dl) dl_text(ui->dl, 263, 186, 0.33f, UI_DIM, TXT_CENTER | TXT_VCENTER, "on the Locks tab");
}

static void ui_body(UI* ui)
{
	Look* l = &ui->g->looks[ui->g->sel];
	static const char* const ONOFF[2] = { "Off", "On" };
	ui_label(ui, 8, 44, 17, "Head");
	ui_grid(ui, 52, 44, 264, 17, 5, HEAD_NAMES, HEAD_SHAPES, &l->head);
	ui_label(ui, 8, 63, 17, "Ears");
	ui_grid(ui, 52, 63, 264, 17, 4, EAR_NAMES, EAR_TYPES, &l->ears);
	ui_label(ui, 8, 82, 17, "Figure");
	ui_grid(ui, 52, 82, 264, 17, 3, FIGURE_NAMES, FIGURES, &l->figure);
	ui_label(ui, 8, 101, 17, "Shells");
	ui_grid(ui, 52, 101, 100, 17, 2, ONOFF, 2, &l->shells);
	ui_label(ui, 160, 101, 17, "Frills");
	ui_grid(ui, 196, 101, 120, 17, 3, FRILL_NAMES, FRILL_TYPES, &l->frills);
	ui_label(ui, 8, 120, 17, "Crown");
	ui_grid(ui, 52, 120, 264, 17, 4, CROWN_NAMES, CROWN_STYLES, &l->crown);
	const char* labels[3] = { "Tail length", "Tail width", "Fin size" };
	uint8_t* vals[3] = { &l->tailLen, &l->tailWidth, &l->finSize };
	for (int i = 0; i < 3; i++) {
		ui_label(ui, 8, 144 + i * 20, 14, labels[i]);
		ui_slider(ui, SL_TLEN + i, 82, 144 + i * 20, 228, 14, vals[i]);
	}
	if (custom_available()) {
		static const char* const MODELS[2] = { "Built-in", "Your model" };
		ui_label(ui, 8, 208, 17, "Model");
		ui_grid(ui, 52, 208, 264, 17, 2, MODELS, 2, &l->model);
		if (ui->dl && l->model)
			dl_text(ui->dl, 160, 230, 0.32f, UI_PINK, TXT_CENTER | TXT_VCENTER, "Your model uses its own look; hair and water sliders still work");
	} else if (ui->dl) {
		dl_text(ui->dl, 160, 212, 0.34f, UI_DIM, TXT_CENTER | TXT_VCENTER, "Draw any fin shape you like on the Fins tab");
		dl_text(ui->dl, 160, 226, 0.34f, UI_DIM, TXT_CENTER | TXT_VCENTER, "and her outfit on the Top tab");
	}
}

static void ui_shine(UI* ui)
{
	Game* g = ui->g;
	Look* l = &g->looks[g->sel];
	static const char* const TGT[COLOUR_TARGETS] = { "Skin", "Tail", "Scales", "Top", "Fins", "Crown" };
	Col* cols[COLOUR_TARGETS] = { &l->skin, &l->tail, &l->scales, &l->top, &l->fins, &l->crownCol };
	static const int SLOT[COLOUR_TARGETS] = { FT_SKIN, FT_TAIL, FT_TAIL, FT_TOP, FT_FINS, FT_CROWN };
	for (int i = 0; i < COLOUR_TARGETS; i++) {
		float x = 4 + (i % 3) * 68, y = 44 + (i / 3) * 20;
		if (ui_button(ui, x, y, 66, 18, "", g->shineTarget == i)) g->shineTarget = i;
		if (ui->dl) {
			dl_circle(ui->dl, v2(x + 10, y + 9), 5, col_lerp(*cols[i], HEXC(0xFFFFFF), 0.25f), *cols[i] | 0xFF000000u, 12);
			dl_text(ui->dl, x + 38, y + 9, 0.38f, g->shineTarget == i ? UI_DARK : UI_TEXT, TXT_CENTER | TXT_VCENTER, TGT[i]);
		}
	}
	int slot = SLOT[g->shineTarget];
	ui_label(ui, 8, 88, 12, "Finish");
	uint8_t fin = l->finish[slot];
	ui_grid(ui, 4, 102, 202, 34, 3, FINISH_NAMES, FINISHES, &fin);
	if (fin != l->finish[slot]) { l->finish[slot] = fin; ui->changed = true; }
	if (ui->dl) {
		static const char* const DESC[FINISHES] = { "Soft and chalky, no shine", "A gentle silky sheen",
		                                            "Wet-look highlights", "Rainbow shimmer as she turns",
		                                            "Polished, mirror-like", "Twinkling sparkles" };
		dl_text(ui->dl, 105, 148, 0.35f, UI_DIM, TXT_CENTER | TXT_VCENTER, DESC[fin]);
		dl_text(ui->dl, 105, 172, 0.33f, col_alpha(UI_PINK, 0.9f), TXT_CENTER | TXT_VCENTER, "Scales colour tints the starting");
		dl_text(ui->dl, 105, 184, 0.33f, col_alpha(UI_PINK, 0.9f), TXT_CENTER | TXT_VCENTER, "designs of the tail, fins and top");
	}
	Col* target = cols[g->shineTarget];
	Col before = *target;
	const Col* pre = g->shineTarget == CT_SKIN ? PRESET_SKIN : g->shineTarget == CT_CROWN ? PRESET_METAL : PRESET_SEA;
	ui_picker(ui, &STYLE_PICKER, target);
	ui_swatch_row(ui, 210, 130, 106, 30, pre, NUM_PRESETS, 6, target);
	if (*target != before) {
		if (g->shineTarget == CT_TOP) request_regen(g, 1 << PART_TOP);
		if (g->shineTarget == CT_FINS) request_regen(g, 1 << PART_FIN);
		if (g->shineTarget == CT_SCALES) request_regen(g, (1 << PART_TAIL) | (1 << PART_FIN) | (1 << PART_TOP));
		if (g->shineTarget == CT_TAIL) request_regen(g, 1 << PART_TAIL);
	}
}

static void ui_water(UI* ui)
{
	Game* g = ui->g;
	Look* l = &g->looks[g->sel];
	const char* labels[6] = { "Ripple", "Flutter", "Float", "Hair flow", "Fin flow", "Sway" };
	const char* hints[6] = { "how much the water moves her", "fluttery fins and hair ends", "hair drifts upward",
	                         "stiff ... silky soft hair", "stiff ... floaty fins", "idle tail motion" };
	if (custom_available()) {
		static const char* const L2[6] = { "Ripple", "Flutter", "Float", "Hair flow", "Current", "Sway" };
		static const char* const H2[6] = { "how strongly the water stirs her hair", "rippling waves down each lock",
		                                    "sink ... weightless ... drift up", "holds its shape ... flows freely",
		                                    "how hard the ocean current sweeps it", "idle tail motion" };
		for (int i = 0; i < 6; i++) { labels[i] = L2[i]; hints[i] = H2[i]; }
	}
	uint8_t* vals[6] = { &l->ripple, &l->flutter, &l->hairFloat, &l->hairSoft, &l->finSoft, &l->sway };
	for (int i = 0; i < 6; i++) {
		float y = 48 + i * 26;
		ui_label(ui, 8, y, 14, labels[i]);
		ui_slider(ui, SL_RIPPLE + i, 74, y, 236, 14, vals[i]);
		if (ui->dl) dl_text(ui->dl, 74, y + 18, 0.3f, col_alpha(UI_DIM, 0.8f), TXT_LEFT | TXT_VCENTER, hints[i]);
	}
	if (ui_button(ui, 100, 210, 120, 22, "Make a wave", g->wave > 0.05f)) g->wave = 1.0f;
}


// Bottom screen while exploring: a map of the ocean, where she is, and pearls.
static V2 map_pt(float x, float z)
{
	float k = 100.0f / (OCEAN_RADIUS * 1.05f);
	return v2(106 + x * k, 126 - z * k);
}

static void draw_ocean_ui(Game* g, DrawList* dl)
{
	const Ocean* o = &g->ocean;
	const Mermaid* m = &g->twins[g->sel];
	float cs = 200.0f / OCEAN_MAP;
	dl_roundrect(dl, 4, 24, 204, 204, 6, HEXC(0x061830));
	for (int j = 0; j < OCEAN_MAP; j++)
		for (int i = 0; i < OCEAN_MAP; i++)
			dl_rect_solid(dl, 6 + i * cs, 26 + j * cs, cs + 0.5f, cs + 0.5f, o->map[j * OCEAN_MAP + i]);
	// pearls: found ones glow softly; ones close by twinkle to give a hint
	for (int c = 0; c < OCEAN_CELLS * OCEAN_CELLS; c++) {
		V3 p;
		if (!ocean_pearl(o, c, &p)) continue;
		bool got = (o->collected[c >> 3] >> (c & 7)) & 1;
		V2 q = map_pt(p.x, p.z);
		if (got) dl_circle(dl, q, 1.6f, HEXC(0xFFE8F4), col_alpha(HEXC(0xF070A8), 0.6f), 6);
		else if (v3dist(p, m->pos) < 28) {
			float tw = 0.5f + 0.5f * fsin(g->time * 5 + c);
			dl_circle(dl, q, 1.2f + tw * 1.5f, col_alpha(HEXC(0xFFFFFF), 0.5f + 0.5f * tw), col_alpha(HEXC(0xFFFFFF), 0), 6);
		}
	}
	V2 home = map_pt(0, -5);
	dl_circle(dl, home, 4, HEXC(0xF8A8D0), HEXC(0xF070A8), 10);
	dl_text(dl, home.x, home.y + 9, 0.3f, UI_TEXT, TXT_CENTER | TXT_VCENTER, "Home");
	V2 me = map_pt(m->pos.x, m->pos.z);
	V2 d = v2(sinf(m->yaw), -cosf(m->yaw)), sd = v2(-d.y, d.x);
	dl_tri(dl, v2(me.x + d.x * 7, me.y + d.y * 7), HEXC(0xFFFFFF), v2(me.x - d.x * 4 + sd.x * 4, me.y - d.y * 4 + sd.y * 4), UI_ACCENT,
	       v2(me.x - d.x * 4 - sd.x * 4, me.y - d.y * 4 - sd.y * 4), UI_ACCENT);

	for (int i = 0; i < ISLAND_COUNT; i++) {
		V2 q = map_pt(ISLANDS[i].x, ISLANDS[i].z);
		dl_text(dl, q.x, q.y - 10, 0.26f, HEXC(0xFFFFFF), TXT_CENTER | TXT_VCENTER, ISLANDS[i].name);
	}
	char s[48];
	int reg = ocean_region(m->pos.x, m->pos.z);
	int isl = m->onLand ? ocean_island_at(m->pos.x, m->pos.z) : -1;
	dl_text(dl, 264, 36, 0.42f, UI_ACCENT, TXT_CENTER | TXT_VCENTER, isl >= 0 ? ISLANDS[isl].name : REGION_NAMES[reg]);
	dl_circle(dl, v2(232, 62), 7, HEXC(0xFFF8FC), HEXC(0xE8C8E0), 12);
	snprintf(s, sizeof s, "%d / %d", o->pearls, o->total);
	dl_text(dl, 246, 62, 0.45f, UI_TEXT, TXT_VCENTER, s);
	if (m->onLand) snprintf(s, sizeof s, "On land");
	else snprintf(s, sizeof s, "Depth %.0f m", fmaxf(0, OCEAN_SURFACE - m->pos.y));
	dl_text(dl, 264, 84, 0.36f, UI_DIM, TXT_CENTER | TXT_VCENTER, s);
	static const char* const HELP[5] = { G_CPAD " swim, + " G_Y " dash", G_A " up   " G_B " down", "C-Stick / L R  camera", G_X " go home", "" };
	static const char* const WALK[5] = { G_CPAD " walk, + " G_Y " run", "C-Stick / L R  camera", G_X " go home", "Into the sea:", "   tail again!" };
	for (int i = 0; i < 4; i++) dl_text(dl, 216, 112 + i * 16, 0.36f, UI_DIM, TXT_VCENTER, m->onLand ? WALK[i] : HELP[i]);
	if (m->onLand) dl_text(dl, 216, 176, 0.36f, UI_DIM, TXT_VCENTER, WALK[4]);
	else if (custom_land_available()) dl_text(dl, 216, 176, 0.32f, UI_DIM, TXT_VCENTER, "Swim to an island!");
	dl_text(dl, 264, 206, 0.32f, col_alpha(UI_PINK, 0.9f), TXT_CENTER | TXT_VCENTER, "Find all the pearls!");
	if (g->toastT > 0) {
		float a = clampf(g->toastT * 2, 0, 1);
		dl_roundrect(dl, 30, 196, 152, 20, 10, col_alpha(HEXC(0x061528), 0.85f * a));
		dl_text(dl, 106, 206, 0.38f, col_alpha(UI_ACCENT, a), TXT_CENTER | TXT_VCENTER, g->toast);
	}
	if (g->showFps) {
		snprintf(s, sizeof s, "%.0f fps", g->fps);
		dl_text(dl, 316, 236, 0.32f, UI_PINK, TXT_RIGHT | TXT_VCENTER, s);
	}
}

static void set_swim(Game* g, bool on);

static void ui_run(Game* g, DrawList* dl, const Input* in)
{
	UI ui = { g, dl, in, false };
	if (dl) {
		dl->depth = 0;
		dl_rect(dl, 0, 0, 320, 240, HEXC(0x0E3456), HEXC(0x0E3456), HEXC(0x061528), HEXC(0x061528));
	}
	// twin pills (tap the selected one to rename her); just one with the imported model
	bool single = custom_available();
	for (int i = 0; i < (single ? 1 : 2); i++) {
		float x = 4 + i * 64, y = 3, w = single ? 140 : 62, h = 18;
		bool s = g->sel == i;
		if (dl) {
			dl_roundrect(dl, x, y, w, h, 9, s ? HEXC(0xF6F0FF) : col_alpha(HEXC(0xFFFFFF), 0.1f));
			Col tc = g->looks[i].tail;
			dl_circle(dl, v2(x + 9, y + h * 0.5f), 4.5f, col_lerp(tc, HEXC(0xFFFFFF), 0.3f), tc, 12);
			dl_text(dl, x + w * 0.5f + 5, y + h * 0.5f, 0.4f, s ? HEXC(0x2A2350) : UI_DIM, TXT_CENTER | TXT_VCENTER, g->looks[i].name);
		}
		if (in && in->touchDown && hit(in, x, y, w, h)) {
			if (s) g->renameRequest = i;
			else { g->sel = i; g->painting = false; }
		}
	}
	if (!single && ui_button(&ui, 134, 3, 48, 18, "Paint", g->group == GROUP_PAINT) && g->group != GROUP_PAINT) {
		g->group = GROUP_PAINT; g->tab = TAB_FACE; g->camYaw = 0;
	}
	if (!single && ui_button(&ui, 184, 3, 48, 18, "Style", g->group == GROUP_STYLE) && g->group != GROUP_STYLE) {
		g->group = GROUP_STYLE; g->tab = TAB_HAIR; g->camYaw = 0;
	}
	if (ui_button(&ui, 236, 3, 80, 18, g->swimMode ? G_X " Home" : G_A " Swim", g->swimMode)) set_swim(g, !g->swimMode);

	if (g->swimMode) {
		if (dl) draw_ocean_ui(g, dl);
		return;
	}

	if (single) {
		if (dl) dl_text(dl, 160, 32, 0.42f, UI_ACCENT, TXT_CENTER | TXT_VCENTER, "Hair & water");
		ui_water(&ui);
		return;
	}
	int first = g->group == GROUP_PAINT ? TAB_FACE : TAB_HAIR;
	int count = g->group == GROUP_PAINT ? 5 : 4;
	float tw = (312.0f - 2 * (count - 1)) / count;
	for (int i = 0; i < count; i++)
		if (ui_button(&ui, 4 + i * (tw + 2), 24, tw, 17, TAB_NAMES[first + i], g->tab == first + i) && g->tab != first + i) {
			g->tab = first + i;
			g->painting = false;
			g->camYaw = 0;
			g->paintBack = false;
		}

	int part = tab_part(g->tab);
	if (part >= 0) {
		ui_paint(&ui, part);
		if (dl && g->looks[g->sel].model && custom_available()) {
			dl_roundrect(dl, 8, 186, 196, 30, 8, col_alpha(HEXC(0x061528), 0.85f));
			dl_text(dl, 106, 196, 0.34f, UI_PINK, TXT_CENTER | TXT_VCENTER, "Painting shows on the built-in body.");
			dl_text(dl, 106, 208, 0.34f, UI_DIM, TXT_CENTER | TXT_VCENTER, "Switch Model in Style > Body.");
		}
	}
	else if (g->tab == TAB_HAIR) ui_hair(&ui);
	else if (g->tab == TAB_BODY) ui_body(&ui);
	else if (g->tab == TAB_SHINE) ui_shine(&ui);
	else ui_water(&ui);

	if (dl && g->toastT > 0) {
		float a = clampf(g->toastT * 2, 0, 1);
		dl_roundrect(dl, 30, 50, 150, 18, 9, col_alpha(HEXC(0x061528), 0.85f * a));
		dl_text(dl, 105, 59, 0.38f, col_alpha(UI_ACCENT, a), TXT_CENTER | TXT_VCENTER, g->toast);
	}
	if (dl && g->showFps) {
		char s[16];
		snprintf(s, sizeof s, "%.0f fps", g->fps);
		dl_text(dl, 316, 236, 0.32f, UI_PINK, TXT_RIGHT | TXT_VCENTER, s);
	}
	if (in && ui.changed) g->looksDirty = true;
}

// ------------------------------------------------------------------ update

// Out through the grotto arch into the ocean, or back home to the studio.
static void set_swim(Game* g, bool on)
{
	if (g->swimMode == on) return;
	g->swimMode = on;
	Mermaid* m = &g->twins[g->sel];
	if (on) {
		float yaw;
		V3 p = ocean_spawn(&yaw);
		mermaid_teleport(m, p, yaw);
		g->ocYaw = yaw;
		g->ocPitch = 0;
		m->openWater = true;
		m->onLand = false;
		m->legT = 0;
		g->ocean.region = -1;
		if (g->story.castInit && g->story.chapter == CH_NEW) story_start_opening(g);
		else if (story_swim_locked(g)) {
			// no tail yet: she's back on Coralbloom where she washed up
			V3 sp = story_stranded_spot(&yaw);
			m->onLand = true;
			m->legT = 1;
			mermaid_teleport(m, v3add(sp, v3(0, custom_land_height(), 0)), yaw);
			g->ocYaw = yaw;
		}
	} else {
		mermaid_teleport(m, STUDIO_POS, 0);
		m->openWater = false;
		m->onLand = false;
		m->legT = 0;
	}
	g->nbubbles = 0;
	g->painting = false;
	g->camInit = false;
}

static void select_twin(Game* g, int t)
{
	if (t == g->sel || custom_available()) return;
	g->painting = false;
	if (g->swimMode) {
		// the other twin takes over right where her sister was
		Mermaid* a = &g->twins[g->sel];
		Mermaid* b = &g->twins[t];
		mermaid_teleport(b, a->pos, a->yaw);
		b->openWater = true;
		mermaid_teleport(a, STUDIO_POS, 0);
		a->openWater = false;
	}
	g->sel = t;
}

static void update_camera(Game* g, const Input* in, float dt)
{
	Mermaid* m = &g->twins[g->sel];
	V3 focus, eyeT;
	Story* st = &g->story;
	g->camFov += (50 - g->camFov) * (1 - expf(-4 * dt));
	if (st->camOn && g->swimMode) {
		// the story frames the shot; cutscenes cut, conversations glide
		V3 e = st->camEye, t = st->camTarget;
		if (st->shake > 0.001f) {
			float k = st->shake;
			e = v3add(e, v3(k * fsin(g->time * 41), k * fsin(g->time * 37 + 1), k * fsin(g->time * 43 + 2)));
			t = v3add(t, v3(k * fsin(g->time * 29 + 3), k * fsin(g->time * 31 + 4), 0));
		}
		float kk = st->active ? 1 : 1 - expf(-5 * dt);
		g->camEye = g->camInit ? v3lerp(g->camEye, e, kk) : e;
		g->camTarget = g->camInit ? v3lerp(g->camTarget, t, kk) : t;
		g->camFov = st->active ? st->fov : g->camFov + (st->fov - g->camFov) * (1 - expf(-5 * dt));
		g->camInit = true;
		return;
	}
	if (g->swimMode) {
		// orbit with the C-Stick, or L / R
		float turn = in->cX + ((in->held & BTN_R) ? 1.0f : 0.0f) - ((in->held & BTN_L) ? 1.0f : 0.0f);
		turn = clampf(turn, -1, 1);
		g->ocYaw -= turn * 2.0f * dt;
		g->ocPitch = clampf(g->ocPitch + in->cY * 1.3f * dt, -0.55f, 1.0f); // push up to look up
		// while she swims away from the camera it drifts round behind her;
		// it stays put when she turns to face it
		float fwd = -in->stickY;
		if (fabsf(turn) < 0.05f && fwd > 0.3f && !(in->held & (BTN_L | BTN_R)))
			g->ocYaw += wrap_pi(m->yaw - g->ocYaw) * (1 - expf(-0.9f * fwd * dt));
		g->ocYaw = wrap_pi(g->ocYaw);
		V3 F = v3(sinf(g->ocYaw), 0, cosf(g->ocYaw));
		float dist = m->onLand ? 3.6f : 3.5f;
		float py = (m->onLand ? 0.30f : 0.18f) + g->ocPitch;
		focus = v3add(m->pos, v3(0, m->onLand ? 0.35f : 0.25f, 0));
		focus = v3madd(focus, F, 0.5f);
		eyeT = v3add(v3madd(focus, F, -dist * cosf(py)), v3(0, dist * sinf(py), 0));
	} else {
		float dist, yawT = 0;
		float S = 0.26f + g->looks[g->sel].finSize / 100.0f * 0.34f;
		switch (g->tab) {
		case TAB_FACE: focus = m->headC; dist = 0.42f; break;
		case TAB_TOP: focus = mermaid_local(m, v3(0, 0.36f, 0)); dist = 0.8f; yawT = g->paintBack ? PI_F : 0; break;
		case TAB_TAIL: focus = mermaid_tail_point(m, 0.5f); dist = 1.9f; break;
		case TAB_FINS: focus = v3madd(m->tipP, m->tipB.y, S * 0.45f); dist = 0.6f + S * 1.4f; break;
		case TAB_LOCKS: focus = v3madd(m->headC, m->body.y, -0.18f); dist = 1.0f; yawT = 2.5f; break;
		case TAB_HAIR: focus = v3madd(m->headC, m->body.y, -0.12f); dist = 0.95f; yawT = 0.5f; break;
		case TAB_BODY: focus = v3madd(m->pos, m->body.y, -0.2f); dist = 2.8f; yawT = 0.25f; break;
		case TAB_SHINE: focus = v3madd(m->pos, m->body.y, -0.1f); dist = 2.3f; yawT = -0.3f; break;
		default: focus = v3madd(m->pos, m->body.y, -0.25f); dist = 2.9f; yawT = 0.6f; break;
		}
		if (in->held & BTN_UP) g->camZoom -= dt * 0.8f;
		if (in->held & BTN_DOWN) g->camZoom += dt * 0.8f;
		g->camZoom = clampf(g->camZoom, 0.55f, 1.8f);
		dist *= g->camZoom;
		float dyaw = yawT - g->tabYaw;
		while (dyaw > PI_F) dyaw -= TAU_F;
		while (dyaw < -PI_F) dyaw += TAU_F;
		g->tabYaw += dyaw * (1 - expf(-4.0f * dt));
		float lr = custom_available() ? ((in->held & BTN_R) ? 1.0f : 0.0f) - ((in->held & BTN_L) ? 1.0f : 0.0f) : 0.0f;
		g->camYaw += clampf(in->stickX + in->cX + lr, -1, 1) * 1.8f * dt;
		g->camPitch = clampf(g->camPitch - in->stickY * 1.3f * dt, -0.8f, 1.0f);
		float yaw = g->tabYaw + g->camYaw, py = g->camPitch + 0.06f;
		eyeT = v3add(focus, v3mul(v3(sinf(yaw) * cosf(py), sinf(py), cosf(yaw) * cosf(py)), dist));
	}
	if (g->swimMode) {
		float gy = ocean_ground(eyeT.x, eyeT.z) + 0.45f;
		if (eyeT.y < gy) eyeT.y = gy;
		ocean_push_out(&eyeT, 0.4f);
		// never sit right in the waterline: either look from below it or above it
		float sy = eyeT.y - OCEAN_SURFACE;
		if (fabsf(sy) < 0.25f) eyeT.y = OCEAN_SURFACE + (sy > 0 || m->onLand ? 0.25f : -0.25f);
	} else {
		float r = sqrtf(eyeT.x * eyeT.x + eyeT.z * eyeT.z);
		if (r > 5.0f) { eyeT.x *= 5.0f / r; eyeT.z *= 5.0f / r; }
		if (eyeT.y < -1.3f) eyeT.y = -1.3f;
	}
	float k = g->camInit ? 1 - expf(-6.0f * dt) : 1;
	g->camEye = v3lerp(g->camEye, eyeT, k);
	g->camTarget = v3lerp(g->camTarget, focus, k);
	g->camInit = true;
}

bool game_wants_start(const Game* g) { return g->story.active; }

static void update_camera(Game* g, const Input* in, float dt);

void game_update(Game* g, const Input* in, float dt)
{
	g->time += dt;
	g->frame++;
	if (in->down & BTN_SELECT) g->showFps = !g->showFps;
	bool storyHas = g->swimMode && (g->story.active || g->story.talkWho >= 0);
	if (!storyHas && g->swimMode && g->twins[g->sel].onLand) storyHas = story_update(g, in, dt); // A beside one of the folk starts a chat
	else if (!storyHas) g->story.nearFolk = -1;
	else story_update(g, in, dt);
	if (storyHas) {
		// a cutscene or a conversation: the story moves everyone
		update_camera(g, in, dt);
		world_update(g, dt);
		if (g->toastT > 0) g->toastT -= dt;
		return;
	}
	// out in the sea, L and R turn the camera; in the studio they pick a twin
	if (!g->swimMode && (in->down & BTN_L)) select_twin(g, 0);
	if (!g->swimMode && (in->down & BTN_R)) select_twin(g, 1);
	if (!g->swimMode && (in->down & BTN_A)) set_swim(g, true);
	else if (g->swimMode && (in->down & BTN_X)) {
		set_swim(g, false);
		static Input home;   // the same press mustn't also undo a paint stroke
		home = *in;
		home.down &= ~(uint32_t)BTN_X;
		in = &home;
	}
	if (!in->touch) g->activeSlider = -1;

	ui_run(g, NULL, in);

	// redraw starting designs in new colours once the stylus lifts
	if (g->regen && !in->touch) {
		Look* l = &g->looks[g->sel];
		for (int p = 0; p < PARTS; p++)
			if ((g->regen & (1u << p)) && !(l->painted & (1u << p))) apply_template(g, g->sel, p);
		g->regen = 0;
	}

	Mermaid* m = &g->twins[g->sel];
	// Out in the sea the Circle Pad moves her relative to the camera: push up
	// and she swims away from it, push down and she turns round to face it.
	// A rises, B dives, Y dashes. The C-Stick (or L / R) turns the camera.
	float thrust = 0, sy = 0, sp = 0;
	float smag = clampf(sqrtf(in->stickX * in->stickX + in->stickY * in->stickY), 0, 1);
	float wantYaw = m->yaw, face = 1;
	if (smag > 0.15f) {
		float fx = sinf(g->ocYaw), fz = cosf(g->ocYaw);   // camera forward
		float rx = -fz, rz = fx;                          // camera right
		float f = -in->stickY, r = in->stickX;             // stick up is negative
		wantYaw = atan2f(fx * f + rx * r, fz * f + rz * r);
		face = cosf(wrap_pi(wantYaw - m->yaw));            // 1 = already facing that way
	}
	float upDown = ((in->held & BTN_A) ? 1.0f : 0.0f) - ((in->held & BTN_B) ? 1.0f : 0.0f);
	if (g->swimMode && !m->onLand) {
		if (smag > 0.15f) {
			sy = clampf(-wrap_pi(wantYaw - m->yaw) * 2.2f, -1.4f, 1.4f);
			// turn first, then swim: a gentle push turns her round on the spot
			thrust = smag * (0.2f + 0.8f * clampf(face, 0, 1));
		}
		float pitchT = upDown * (smag > 0.15f ? 0.75f : 1.0f);
		// swimming toward the camera she lifts her head, so you see her face
		if (upDown == 0) pitchT += 0.35f * clampf(-cosf(wrap_pi(m->yaw - g->ocYaw)), 0, 1);
		sp = clampf((pitchT - m->pitch) * 2.5f, -1, 1);
		if (upDown != 0) {
			thrust = fmaxf(thrust, 0.55f);
			m->vel.y += upDown * 1.6f * dt;                // a straight rise or dive, even standing still
		}
		if ((in->held & BTN_Y) && thrust > 0) thrust *= 2.1f;
	}
	if (g->wave > 0) g->wave = fmaxf(0, g->wave - dt * 0.7f);
	m->partTarget = g->group == GROUP_PAINT && g->tab == TAB_TOP && g->paintBack ? 1.0f : 0.0f;
	if (g->swimMode && custom_land_available()) {
		Ocean* o = &g->ocean;
		float gh = ocean_ground(m->pos.x, m->pos.z);
		if (!m->onLand && gh > OCEAN_SURFACE - 0.5f && ocean_island_at(m->pos.x, m->pos.z) >= 0) {
			// she reaches the beach and rises out of the sea as a princess
			m->onLand = true;
			m->walkSpeed = 0;
			o->sparkleT = 1.0f;
			o->sparkleAt = m->headC;
			int is = ocean_island_at(m->pos.x, m->pos.z);
			snprintf(g->toast, sizeof(g->toast), "%s", ISLANDS[is].name);
			g->toastT = 2.5f;
		} else if (m->onLand) {
			// the Circle Pad walks her relative to the camera, like swimming
			float run = (in->held & BTN_Y) ? 3.6f : 2.0f;
			float want = smag > 0.15f ? smag * run * clampf(face, 0.1f, 1) : 0;
			if (smag > 0.15f) m->yaw += wrap_pi(wantYaw - m->yaw) * (1 - expf(-8.0f * dt));
			m->walkSpeed += (want - m->walkSpeed) * (1 - expf(-6.0f * dt));
			m->walkPhase += m->walkSpeed * 3.4f * dt;
			V3 H = v3(sinf(m->yaw), 0, cosf(m->yaw));
			V3 np = v3madd(m->pos, H, m->walkSpeed * dt);
			float ng = ocean_ground(np.x, np.z);
			ocean_push_out(&np, 0.45f); // walk round the castle walls
			ng = ocean_ground(np.x, np.z);
			if (story_swim_locked(g) && ng < OCEAN_SURFACE - 0.6f) {
				// no tail yet: she can only paddle at the water's edge
				np = m->pos;
				if (g->toastT <= 0) { snprintf(g->toast, sizeof(g->toast), "Too deep! No magic, no tail..."); g->toastT = 2; }
			} else if (ng > gh + 0.6f) np = m->pos; // too steep to climb
			else gh = ng;
			float bob = fabsf(fsin(m->walkPhase)) * 0.035f * clampf(m->walkSpeed / 2.0f, 0, 1);
			np.y = fmaxf(gh, OCEAN_SURFACE - 1.2f) + custom_land_height() + bob;
			m->pos = np;
			if (gh < OCEAN_SURFACE - 1.0f) {
				// she wades back into deep water and her tail returns
				m->onLand = false;
				m->pos.y = OCEAN_SURFACE - 0.8f;
				m->vel = v3mul(H, 1.2f);
				o->sparkleT = 1.0f;
				o->sparkleAt = m->headC;
				snprintf(g->toast, sizeof(g->toast), "Back into the sea!");
				g->toastT = 2.0f;
			}
		}
	}
	m->legT += ((m->onLand ? 1.0f : 0.0f) - m->legT) * clampf(dt * 5.0f, 0, 1);
	if (m->onLand) { thrust = 0; sy = sp = 0; }
	if (g->swimMode && !m->onLand) ocean_steer(&g->ocean, m, dt);
	mermaid_update(m, sy, sp, thrust, g->swimMode, STUDIO_POS, dt, g->time, g->wave * 1.2f);
	if (g->swimMode) story_update_cast(g, dt);
	if (g->swimMode) {
		Ocean* o = &g->ocean;
		if (o->sparkleT > 0) o->sparkleT -= dt;
		if (ocean_collect(o, m)) {
			snprintf(g->toast, sizeof(g->toast), "Pearl found! %d of %d", o->pearls, o->total);
			g->toastT = 2.5f;
			world_bubbles(g, o->sparkleAt, 8, 0.4f);
			if (g->saveDir[0]) {
				char path[192];
				snprintf(path, sizeof(path), "%s/ocean.sav", g->saveDir);
				ocean_save(o, path);
			}
		}
		int reg = ocean_region(m->pos.x, m->pos.z);
		if (reg != o->region) {
			if (o->region >= 0 || reg != REGION_HOME) {
				snprintf(g->toast, sizeof(g->toast), "%s", REGION_NAMES[reg]);
				g->toastT = 2.0f;
			}
			o->region = reg;
		}
	}
	if (thrust > 1 && (rng_next(&g->rng) & 3) == 0) world_bubbles(g, mermaid_tail_point(m, 0.9f), 1, 0.15f);
	if (thrust > 0 && (rng_next(&g->rng) & 7) == 0) world_bubbles(g, mermaid_tail_point(m, 1.0f), 1, 0.1f);
	update_camera(g, in, dt);
	world_update(g, dt);

	if (g->toastT > 0) g->toastT -= dt;
	g->idleT = in->touch ? 0 : g->idleT + dt;
	if (g->idleT > 2.5f) {
		bool any = g->looksDirty;
		for (int t = 0; t < 2; t++)
			for (int p = 0; p < PARTS; p++) any |= g->canvas[t][p].dirty;
		if (any) game_save(g, false);
	}
}

void game_render(Game* g, Frame3D* top, DrawList* bot, DrawList* over)
{
	Camera cam;
	cam.eye = g->camEye;
	cam.target = g->camTarget;
	cam.fovy = (g->camFov > 5 ? g->camFov : 50.0f) * PI_F / 180.0f;
	cam.focus = fminf(v3dist(cam.eye, cam.target), 8.0f);
	r3_begin(top, &cam);
	if (g->swimMode) ocean_lighting(&top->light, g->time, cam.eye.y);
	else world_lighting(&top->light, g->time);
	if (g->swimMode) top->farZ = cam.eye.y > OCEAN_SURFACE ? 170.0f : 70.0f;
	top->clear = RGBA((int)(fminf(top->light.fogR, 1) * 255), (int)(fminf(top->light.fogG, 1) * 255), (int)(fminf(top->light.fogB, 1) * 255), 255);
	if (g->swimMode) {
		ocean_draw(&g->ocean, top, g->time, g->twins[g->sel].pos);
		if (cam.eye.y < OCEAN_SURFACE) world_draw_particles(g, top);
	} else world_draw(g, top);
	mermaid_draw(&g->twins[g->sel], top);
	if (g->swimMode) story_draw(g, top);
	r3_finish(top);

	dl_clear(bot);
	if (over) {
		if (g->swimMode) story_overlay(g, over);
		else dl_clear(over);
		if (g->showFps) {
			// SELECT: where the time goes (CPU = game code, GPU = drawing)
			char s[48];
			dl_roundrect(over, 4, 4, 236, 18, 6, col_alpha(HEXC(0x000000), 0.55f));
			snprintf(s, sizeof s, "%.0f fps  CPU %.1f  GPU %.1f ms  %d tris", g->fps, g->cpuMs, g->gpuMs, g->tris);
			dl_text(over, 10, 13, 0.36f, HEXC(0xFFF4B0), TXT_VCENTER, s);
		}
	}
	if (g->swimMode && (g->story.active || g->story.talkWho >= 0)) story_bottom(g, bot);
	else ui_run(g, bot, NULL);
}
