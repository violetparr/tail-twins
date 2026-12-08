#include "look.h"
#include <stdio.h>
#include <string.h>

const Col PAL_HAIR[NUM_HAIR_COLS] = {
	HEXC(0xF6EBD0), HEXC(0xEBC870), HEXC(0xCC9450), HEXC(0xD0662E),
	HEXC(0x963C24), HEXC(0xC02840), HEXC(0x6E4430), HEXC(0x3C261A),
	HEXC(0x1E1C26), HEXC(0x26346E), HEXC(0x3480D0), HEXC(0x30B0A8),
	HEXC(0x96DEC0), HEXC(0xB8A2E8), HEXC(0xF4A2C8), HEXC(0xD04094),
};
const Col PAL_TAIL[NUM_TAIL_COLS] = {
	HEXC(0x18B0A8), HEXC(0x48D8E8), HEXC(0x28B070), HEXC(0x0E8A50),
	HEXC(0x2A5AD8), HEXC(0x1A2A80), HEXC(0x7A48D0), HEXC(0xB898F0),
	HEXC(0xF070B0), HEXC(0xF07860), HEXC(0xF0A040), HEXC(0xE8C848),
	HEXC(0xC02040), HEXC(0xEAF0F4), HEXC(0xA8B8C8), HEXC(0x202838),
};
const Col PAL_SKIN[NUM_SKIN_COLS] = {
	HEXC(0xFCE6D6), HEXC(0xF4D2BA), HEXC(0xE6B494), HEXC(0xCC9270),
	HEXC(0xAC704E), HEXC(0x8C5438), HEXC(0x6C3E28), HEXC(0x4C2C1E),
};
const Col PAL_METAL[NUM_METAL_COLS] = {
	HEXC(0xF0C850), HEXC(0xD8E0E8), HEXC(0xE8A890), HEXC(0xF4EEE8), HEXC(0x70E0E0), HEXC(0xF07070),
};
const Col PAL_PAINT[NUM_PAINT_COLS] = {
	HEXC(0x1A1420), HEXC(0xFFFFFF), HEXC(0xF2C4A8), HEXC(0x7A4A2E),
	HEXC(0xD8203A), HEXC(0xF070A8), HEXC(0xF8A080), HEXC(0xF08A30),
	HEXC(0xF0C840), HEXC(0x70E0B0), HEXC(0x20A060), HEXC(0x40D0E0),
	HEXC(0x2A6AE0), HEXC(0x1E2A70), HEXC(0x8A4AD8), HEXC(0xC8A8F0),
};

const char* const HAIR_STYLE_NAMES[HAIR_STYLES] = { "Loose", "Ponytail", "Pigtails", "Swept" };
const char* const HAIR_DESIGN_NAMES[HAIR_DESIGNS] = { "Silk", "Waves", "Curls", "Braids" };
const char* const FIN_SHAPE_NAMES[FIN_SHAPES] = { "Fan", "Fork", "Veil" };
const char* const CROWN_NAMES[CROWN_STYLES] = { "Tiara", "Pearls", "Star", "None" };

void look_default(Look* l, int twin)
{
	memset(l, 0, sizeof(*l));
	if (twin == 0) {
		strcpy(l->name, "Coral");
		l->hairStyle = HAIR_LOOSE; l->hairDesign = DESIGN_WAVES; l->hairLen = 70;
		l->hairColor = 3; l->hairTip = 1; l->hairFloat = 55;
		l->skin = 1; l->tailBase = 0; l->tailAccent = 1; l->finBase = 1;
		l->finShape = FIN_FAN; l->finSize = 55; l->finFlow = 55;
		l->crown = CROWN_TIARA; l->crownMetal = 0;
		l->faceTpl = 0; l->tailTpl = 0; l->finTpl = 0;
	} else {
		strcpy(l->name, "Pearl");
		l->hairStyle = HAIR_SWEPT; l->hairDesign = DESIGN_SILK; l->hairLen = 85;
		l->hairColor = 0; l->hairTip = 13; l->hairFloat = 70;
		l->skin = 2; l->tailBase = 7; l->tailAccent = 8; l->finBase = 8;
		l->finShape = FIN_VEIL; l->finSize = 65; l->finFlow = 75;
		l->crown = CROWN_PEARLS; l->crownMetal = 3;
		l->faceTpl = 1; l->tailTpl = 1; l->finTpl = 1;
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
	clamp8(&l->hairStyle, HAIR_STYLES); clamp8(&l->hairDesign, HAIR_DESIGNS); clamp8(&l->hairLen, 101);
	clamp8(&l->hairColor, NUM_HAIR_COLS); clamp8(&l->hairTip, NUM_HAIR_COLS); clamp8(&l->hairFloat, 101);
	clamp8(&l->skin, NUM_SKIN_COLS); clamp8(&l->tailBase, NUM_TAIL_COLS); clamp8(&l->tailAccent, NUM_TAIL_COLS);
	clamp8(&l->finBase, NUM_TAIL_COLS); clamp8(&l->finShape, FIN_SHAPES); clamp8(&l->finSize, 101);
	clamp8(&l->finFlow, 101); clamp8(&l->crown, CROWN_STYLES); clamp8(&l->crownMetal, NUM_METAL_COLS);
}

#define SAVE_MAGIC 0x32575454u /* "TTW2" */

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
	Look tmp[2];
	bool ok = fread(&magic, 4, 1, f) == 1 && fread(&size, 4, 1, f) == 1 && magic == SAVE_MAGIC &&
	          size == sizeof(Look) && fread(tmp, sizeof(Look), 2, f) == 2;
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
