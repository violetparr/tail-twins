// look.h - everything customisable about a twin, plus saving.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "gfx.h"

enum { BACK_LONG, BACK_SWEPT, BACK_PONY, BACK_PIGTAILS, BACK_BUN, BACK_BRAID, BACK_STYLES };
enum { FRONT_SIDE, FRONT_BLUNT, FRONT_CURTAIN, FRONT_WISPY, FRONT_FRAMING, FRONT_BACK, FRONT_STYLES };
enum { DESIGN_SILK, DESIGN_WAVES, DESIGN_CURLS, DESIGN_BRAID, DESIGN_PAINTED, HAIR_DESIGNS };
enum { HEAD_OVAL, HEAD_HEART, HEAD_ROUND, HEAD_ELFIN, HEAD_REGAL, HEAD_SHAPES };
enum { EARS_HUMAN, EARS_ELF, EARS_FIN, EARS_NONE, EAR_TYPES };
enum { FIGURE_SLENDER, FIGURE_CLASSIC, FIGURE_CURVY, FIGURES };
enum { FRILLS_OFF, FRILLS_SMALL, FRILLS_BIG, FRILL_TYPES };
enum { CROWN_TIARA, CROWN_PEARLS, CROWN_STAR, CROWN_NONE, CROWN_STYLES };
enum { FT_SKIN, FT_TAIL, FT_TOP, FT_FINS, FT_CROWN, FINISH_SLOTS };

typedef struct {
	char name[20];
	uint8_t back, front, design, hairLen, hairVolume, hairWild, hairShine;   // sliders 0-100
	uint8_t head, ears, figure, shells, frills, crown;
	uint8_t tailLen, tailWidth, finSize;
	uint8_t ripple, flutter, hairFloat, hairSoft, finSoft, sway;
	uint8_t finish[FINISH_SLOTS];
	uint8_t tpl[5];      // last starting design applied per paint part
	uint8_t painted;     // bit per paint part: hand-painted since its design was applied
	uint8_t model;       // 0 built-in body, 1 the imported model (data/custom_model.bin)
	uint8_t reserved[1];
	Col hairColor, hairTip, skin, tail, scales, top, fins, crownCol;
} Look;

extern const char* const BACK_NAMES[BACK_STYLES];
extern const char* const FRONT_NAMES[FRONT_STYLES];
extern const char* const DESIGN_NAMES[HAIR_DESIGNS];
extern const char* const HEAD_NAMES[HEAD_SHAPES];
extern const char* const EAR_NAMES[EAR_TYPES];
extern const char* const FIGURE_NAMES[FIGURES];
extern const char* const FRILL_NAMES[FRILL_TYPES];
extern const char* const CROWN_NAMES[CROWN_STYLES];
extern const char* const FINISH_NAMES[6];

#define NUM_PRESETS 12
extern const Col PRESET_HAIR[NUM_PRESETS];
extern const Col PRESET_SKIN[NUM_PRESETS];
extern const Col PRESET_SEA[NUM_PRESETS];
extern const Col PRESET_METAL[NUM_PRESETS];

void look_default(Look* l, int twin);
void look_sanitize(Look* l);
uint32_t rng_next(uint32_t* s);
float rng_float(uint32_t* s);

bool looks_save(const char* path, const Look looks[2]);
bool looks_load(const char* path, Look looks[2]);
bool pixels_save(const char* path, const Col* px, int count);
bool pixels_load(const char* path, Col* px, int count);
