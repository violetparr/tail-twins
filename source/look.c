#include "look.h"
#include "r3d.h"
#include <stdio.h>
#include <string.h>

const char* const BACK_NAMES[BACK_STYLES] = { "Long", "Swept", "Pony", "Pigtails", "Bun", "Braid" };
const char* const FRONT_NAMES[FRONT_STYLES] = { "Side", "Blunt", "Curtain", "Wispy", "Framing", "Back" };
const char* const DESIGN_NAMES[HAIR_DESIGNS] = { "Silk", "Waves", "Curls", "Braids", "Painted" };
const char* const HEAD_NAMES[HEAD_SHAPES] = { "Oval", "Heart", "Round", "Elfin", "Regal" };
const char* const EAR_NAMES[EAR_TYPES] = { "Human", "Elf", "Fin", "Hidden" };
const char* const FIGURE_NAMES[FIGURES] = { "Slender", "Classic", "Curvy" };
const char* const FRILL_NAMES[FRILL_TYPES] = { "None", "Small", "Big" };
const char* const CROWN_NAMES[CROWN_STYLES] = { "Tiara", "Pearls", "Star", "None" };
const char* const FINISH_NAMES[6] = { "Matte", "Satin", "Gloss", "Pearl", "Metal", "Glitter" };

const Col PRESET_HAIR[NUM_PRESETS] = {
	HEXC(0xF6EBD0), HEXC(0xEBC870), HEXC(0xCC9450), HEXC(0xD0662E), HEXC(0x963C24), HEXC(0x3C261A),
	HEXC(0x1E1C26), HEXC(0x3480D0), HEXC(0x30B0A8), HEXC(0xB8A2E8), HEXC(0xF4A2C8), HEXC(0xD04094),
};
const Col PRESET_SKIN[NUM_PRESETS] = {
	HEXC(0xFCE6D6), HEXC(0xF4D2BA), HEXC(0xE6B494), HEXC(0xCC9270), HEXC(0xAC704E), HEXC(0x8C5438),
	HEXC(0x6C3E28), HEXC(0x4C2C1E), HEXC(0xCFE8F2), HEXC(0xBFE6D2), HEXC(0xE0D2F4), HEXC(0x9FC8E8),
};
const Col PRESET_SEA[NUM_PRESETS] = {
	HEXC(0x18B0A8), HEXC(0x48D8E8), HEXC(0x28B070), HEXC(0x2A5AD8), HEXC(0x1A2A80), HEXC(0x7A48D0),
	HEXC(0xB898F0), HEXC(0xF070B0), HEXC(0xF07860), HEXC(0xE8C848), HEXC(0xEAF0F4), HEXC(0x202838),
};
const Col PRESET_METAL[NUM_PRESETS] = {
	HEXC(0xF0C850), HEXC(0xD8E0E8), HEXC(0xE8A890), HEXC(0xF4EEE8), HEXC(0x70E0E0), HEXC(0xF07070),
	HEXC(0xB08CF0), HEXC(0x60C890), HEXC(0x5A8CF0), HEXC(0xFFB0D8), HEXC(0x403848), HEXC(0xC8A070),
};

void look_default(Look* l, int twin)
{
	memset(l, 0, sizeof(*l));
	if (twin == 0) {
		strcpy(l->name, "Coral");
		l->back = BACK_LONG; l->front = FRONT_SIDE; l->design = DESIGN_WAVES;
		l->hairLen = 72; l->hairVolume = 55; l->hairWild = 45; l->hairShine = 45;
		l->head = HEAD_OVAL; l->ears = EARS_HUMAN; l->figure = FIGURE_CLASSIC; l->shells = 1; l->frills = FRILLS_SMALL;
		l->crown = CROWN_TIARA; l->tailLen = 55; l->tailWidth = 50; l->finSize = 55;
		l->ripple = 50; l->flutter = 45; l->hairFloat = 55; l->hairSoft = 60; l->finSoft = 55; l->sway = 50;
		l->finish[FT_SKIN] = FINISH_SATIN; l->finish[FT_TAIL] = FINISH_PEARL; l->finish[FT_TOP] = FINISH_GLOSS;
		l->finish[FT_FINS] = FINISH_SATIN; l->finish[FT_CROWN] = FINISH_METAL;
		l->tpl[0] = 0; l->tpl[1] = 0; l->tpl[2] = 0; l->tpl[3] = 0; l->tpl[4] = DESIGN_WAVES;
		l->hairColor = HEXC(0xD0662E); l->hairTip = HEXC(0xEBC870); l->skin = HEXC(0xF4D2BA);
		l->tail = HEXC(0x18B0A8); l->scales = HEXC(0x48D8E8); l->top = HEXC(0x48D8E8);
		l->fins = HEXC(0x48D8E8); l->crownCol = HEXC(0xF0C850);
	} else {
		strcpy(l->name, "Pearl");
		l->back = BACK_SWEPT; l->front = FRONT_CURTAIN; l->design = DESIGN_SILK;
		l->hairLen = 85; l->hairVolume = 60; l->hairWild = 35; l->hairShine = 60;
		l->head = HEAD_HEART; l->ears = EARS_FIN; l->figure = FIGURE_SLENDER; l->shells = 0; l->frills = FRILLS_BIG;
		l->crown = CROWN_PEARLS; l->tailLen = 65; l->tailWidth = 45; l->finSize = 70;
		l->ripple = 60; l->flutter = 70; l->hairFloat = 70; l->hairSoft = 70; l->finSoft = 75; l->sway = 55;
		l->finish[FT_SKIN] = FINISH_SATIN; l->finish[FT_TAIL] = FINISH_GLITTER; l->finish[FT_TOP] = FINISH_PEARL;
		l->finish[FT_FINS] = FINISH_PEARL; l->finish[FT_CROWN] = FINISH_PEARL;
		l->tpl[0] = 1; l->tpl[1] = 2; l->tpl[2] = 1; l->tpl[3] = 2; l->tpl[4] = DESIGN_SILK;
		l->hairColor = HEXC(0xF6EBD0); l->hairTip = HEXC(0xF4A2C8); l->skin = HEXC(0xE6B494);
		l->tail = HEXC(0xB898F0); l->scales = HEXC(0xF070B0); l->top = HEXC(0xF4EEF8);
		l->fins = HEXC(0xF070B0); l->crownCol = HEXC(0xF4EEE8);
	}
}

uint32_t rng_next(uint32_t* s)
{
	uint32_t x = *s ? *s : 0x9E3779B9u;
	x ^= x << 13; x ^= x >> 17; x ^= x << 5;
	return *s = x;
}

float rng_float(uint32_t* s) { return (rng_next(s) & 0xFFFFFF) / (float)0x1000000; }

static void clamp8(uint8_t* v, int n) { if (*v >= n) *v = (uint8_t)(n - 1); }

void look_sanitize(Look* l)
{
	l->name[sizeof(l->name) - 1] = 0;
	if (!l->name[0]) strcpy(l->name, "Princess");
	clamp8(&l->back, BACK_STYLES); clamp8(&l->front, FRONT_STYLES); clamp8(&l->design, HAIR_DESIGNS);
	clamp8(&l->head, HEAD_SHAPES); clamp8(&l->ears, EAR_TYPES); clamp8(&l->figure, FIGURES);
	clamp8(&l->shells, 2); clamp8(&l->frills, FRILL_TYPES); clamp8(&l->crown, CROWN_STYLES);
	uint8_t* sliders[] = { &l->hairLen, &l->hairVolume, &l->hairWild, &l->hairShine, &l->tailLen, &l->tailWidth,
	                       &l->finSize, &l->ripple, &l->flutter, &l->hairFloat, &l->hairSoft, &l->finSoft, &l->sway };
	for (size_t i = 0; i < sizeof(sliders) / sizeof(sliders[0]); i++) clamp8(sliders[i], 101);
	for (int i = 0; i < FINISH_SLOTS; i++) clamp8(&l->finish[i], FINISHES);
	for (int i = 0; i < 5; i++) clamp8(&l->tpl[i], 8);
	Col* cols[] = { &l->hairColor, &l->hairTip, &l->skin, &l->tail, &l->scales, &l->top, &l->fins, &l->crownCol };
	for (size_t i = 0; i < sizeof(cols) / sizeof(cols[0]); i++) *cols[i] |= 0xFF000000u;
}

// ---- build 0.2 save format (palette indices), migrated on load
typedef struct {
	char name[20];
	uint8_t hairStyle, hairDesign, hairLen, hairColor, hairTip, hairFloat;
	uint8_t skin, tailBase, tailAccent, finBase;
	uint8_t finShape, finSize, finFlow;
	uint8_t crown, crownMetal;
	uint8_t faceTpl, tailTpl, finTpl;
} LookV2;

static const Col V2_HAIR[16] = {
	HEXC(0xF6EBD0), HEXC(0xEBC870), HEXC(0xCC9450), HEXC(0xD0662E), HEXC(0x963C24), HEXC(0xC02840), HEXC(0x6E4430), HEXC(0x3C261A),
	HEXC(0x1E1C26), HEXC(0x26346E), HEXC(0x3480D0), HEXC(0x30B0A8), HEXC(0x96DEC0), HEXC(0xB8A2E8), HEXC(0xF4A2C8), HEXC(0xD04094),
};
static const Col V2_TAIL[16] = {
	HEXC(0x18B0A8), HEXC(0x48D8E8), HEXC(0x28B070), HEXC(0x0E8A50), HEXC(0x2A5AD8), HEXC(0x1A2A80), HEXC(0x7A48D0), HEXC(0xB898F0),
	HEXC(0xF070B0), HEXC(0xF07860), HEXC(0xF0A040), HEXC(0xE8C848), HEXC(0xC02040), HEXC(0xEAF0F4), HEXC(0xA8B8C8), HEXC(0x202838),
};
static const Col V2_SKIN[8] = {
	HEXC(0xFCE6D6), HEXC(0xF4D2BA), HEXC(0xE6B494), HEXC(0xCC9270), HEXC(0xAC704E), HEXC(0x8C5438), HEXC(0x6C3E28), HEXC(0x4C2C1E),
};
static const Col V2_METAL[6] = { HEXC(0xF0C850), HEXC(0xD8E0E8), HEXC(0xE8A890), HEXC(0xF4EEE8), HEXC(0x70E0E0), HEXC(0xF07070) };

static void migrate_v2(const LookV2* o, Look* l, int twin)
{
	look_default(l, twin);
	memcpy(l->name, o->name, sizeof(l->name));
	static const uint8_t BACK[4] = { BACK_LONG, BACK_PONY, BACK_PIGTAILS, BACK_SWEPT };
	l->back = BACK[o->hairStyle & 3];
	l->design = o->hairDesign < 4 ? o->hairDesign : 0;
	l->hairLen = o->hairLen; l->hairFloat = o->hairFloat;
	l->hairColor = V2_HAIR[o->hairColor & 15]; l->hairTip = V2_HAIR[o->hairTip & 15];
	l->skin = V2_SKIN[o->skin & 7];
	l->tail = V2_TAIL[o->tailBase & 15]; l->scales = V2_TAIL[o->tailAccent & 15];
	l->top = l->scales; l->fins = V2_TAIL[o->finBase & 15];
	l->finSize = o->finSize; l->finSoft = o->finFlow;
	l->crown = o->crown < 3 ? o->crown : CROWN_NONE;
	l->crownCol = V2_METAL[o->crownMetal % 6];
	l->tpl[0] = o->faceTpl; l->tpl[2] = o->tailTpl; l->tpl[3] = o->finShape < 3 ? o->finShape : 0;
	l->painted = (1 << 0) | (1 << 2); // keep their face and tail paintings
}

#define SAVE_MAGIC_V2 0x32575454u /* "TTW2" */
#define SAVE_MAGIC 0x33575454u    /* "TTW3" */

bool looks_save(const char* path, const Look looks[2])
{
	FILE* f = fopen(path, "wb");
	if (!f) return false;
	uint32_t magic = SAVE_MAGIC, size = sizeof(Look);
	bool ok = fwrite(&magic, 4, 1, f) == 1 && fwrite(&size, 4, 1, f) == 1 && fwrite(looks, sizeof(Look), 2, f) == 2;
	fclose(f);
	return ok;
}

bool looks_load(const char* path, Look looks[2])
{
	FILE* f = fopen(path, "rb");
	if (!f) return false;
	uint32_t magic = 0, size = 0;
	bool ok = fread(&magic, 4, 1, f) == 1 && fread(&size, 4, 1, f) == 1;
	Look tmp[2];
	if (ok && magic == SAVE_MAGIC && size == sizeof(Look)) {
		ok = fread(tmp, sizeof(Look), 2, f) == 2;
	} else if (ok && magic == SAVE_MAGIC_V2 && size == sizeof(LookV2)) {
		LookV2 old[2];
		ok = fread(old, sizeof(LookV2), 2, f) == 2;
		if (ok) for (int i = 0; i < 2; i++) migrate_v2(&old[i], &tmp[i], i);
	} else {
		ok = false;
	}
	fclose(f);
	if (!ok) return false;
	for (int i = 0; i < 2; i++) { look_sanitize(&tmp[i]); looks[i] = tmp[i]; }
	return true;
}

bool pixels_save(const char* path, const Col* px, int count)
{
	FILE* f = fopen(path, "wb");
	if (!f) return false;
	bool ok = fwrite(px, sizeof(Col), count, f) == (size_t)count;
	fclose(f);
	return ok;
}

bool pixels_load(const char* path, Col* px, int count)
{
	FILE* f = fopen(path, "rb");
	if (!f) return false;
	bool ok = fread(px, sizeof(Col), count, f) == (size_t)count;
	fclose(f);
	return ok;
}
