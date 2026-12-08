// look.h - customisation data for each twin, plus saving.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "gfx.h"

enum { HAIR_LOOSE, HAIR_PONYTAIL, HAIR_PIGTAILS, HAIR_SWEPT, HAIR_STYLES };
enum { DESIGN_SILK, DESIGN_WAVES, DESIGN_CURLS, DESIGN_BRAID, HAIR_DESIGNS };
enum { FIN_FAN, FIN_FORK, FIN_VEIL, FIN_SHAPES };
enum { CROWN_TIARA, CROWN_PEARLS, CROWN_STAR, CROWN_NONE, CROWN_STYLES };

#define NUM_HAIR_COLS 16
#define NUM_TAIL_COLS 16
#define NUM_SKIN_COLS 8
#define NUM_METAL_COLS 6
#define NUM_PAINT_COLS 16

typedef struct {
	char name[20];
	uint8_t hairStyle, hairDesign, hairLen, hairColor, hairTip, hairFloat; // len/float 0-100
	uint8_t skin, tailBase, tailAccent, finBase;
	uint8_t finShape, finSize, finFlow;                                     // size/flow 0-100
	uint8_t crown, crownMetal;
	uint8_t faceTpl, tailTpl, finTpl;                                       // template last applied
} Look;

extern const Col PAL_HAIR[NUM_HAIR_COLS];
extern const Col PAL_TAIL[NUM_TAIL_COLS];
extern const Col PAL_SKIN[NUM_SKIN_COLS];
extern const Col PAL_METAL[NUM_METAL_COLS];
extern const Col PAL_PAINT[NUM_PAINT_COLS];

extern const char* const HAIR_STYLE_NAMES[HAIR_STYLES];
extern const char* const HAIR_DESIGN_NAMES[HAIR_DESIGNS];
extern const char* const FIN_SHAPE_NAMES[FIN_SHAPES];
extern const char* const CROWN_NAMES[CROWN_STYLES];

void look_default(Look* l, int twin);
void look_sanitize(Look* l);
uint32_t rng_next(uint32_t* s);
float rng_float(uint32_t* s);

bool looks_save(const char* path, const Look looks[2]);
bool looks_load(const char* path, Look looks[2]);
bool pixels_save(const char* path, const Col* px, int count);
bool pixels_load(const char* path, Col* px, int count);
