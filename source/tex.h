// tex.h - all textures live in CPU memory as linear RGBA (top row first).
// The 3DS frontend uploads a texture again whenever its version changes.
#pragma once
#include "gfx.h"

enum { PART_FACE, PART_TOP, PART_TAIL, PART_FIN, PART_LOCK, PARTS };

enum {
	TEX_WHITE,
	TEX_HAIR_SILK, TEX_HAIR_WAVES, TEX_HAIR_CURLS, TEX_HAIR_BRAID,
	TEX_SCALP, TEX_BUBBLE, TEX_GLOW, TEX_PEARL, TEX_SAND, TEX_SPEC, TEX_SPARK, TEX_MODEL, TEX_MODEL_LAST = TEX_MODEL + 7, // one per imported model (see custom.h)
	TEX_VARIANT0, TEX_VARIANT_LAST = TEX_VARIANT0 + 7, // recoloured copies for the island folk
	TEX_LEVEL, // the level's baked atlas (host only; the 3DS uploads it straight from the level file)
	
	TEX_CANVAS0,
	TEX_COUNT = TEX_CANVAS0 + 2 * PARTS
};
#define TEX_PART(twin, part) (TEX_CANVAS0 + (twin) * PARTS + (part))

#define HAIR_TW 64
#define HAIR_TH 256

typedef struct {
	int w, h;
	Col* px;
	uint32_t version;
	bool clamp; // clamp-to-edge (painted canvases) vs repeat
} Texture;

extern Texture g_tex[TEX_COUNT];
extern const int PART_W[PARTS], PART_H[PARTS];

void tex_init_all(void);
static inline void tex_touch(int id) { g_tex[id].version++; }
// Procedural hair lock (design 0-3) into a w x h buffer. If tinted, strands are
// coloured root->tip; otherwise they are grey (tinted later by vertex colour).
void gen_hair(Col* out, int w, int h, int design, bool tinted, Col root, Col tip);
