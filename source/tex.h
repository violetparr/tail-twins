// tex.h - all textures live in CPU memory as linear RGBA (top row first).
// The 3DS frontend uploads a texture again whenever its version changes.
#pragma once
#include "gfx.h"

enum {
	TEX_WHITE,
	TEX_HAIR_SILK, TEX_HAIR_WAVES, TEX_HAIR_CURLS, TEX_HAIR_BRAID,
	TEX_SCALP, TEX_BUBBLE, TEX_GLOW, TEX_PEARL, TEX_SAND,
	TEX_FACE0, TEX_TAIL0, TEX_FIN0,
	TEX_FACE1, TEX_TAIL1, TEX_FIN1,
	TEX_COUNT
};
#define TEX_FACE(t) (TEX_FACE0 + (t) * 3)
#define TEX_TAIL(t) (TEX_TAIL0 + (t) * 3)
#define TEX_FIN(t)  (TEX_FIN0 + (t) * 3)

#define FACE_W 128
#define FACE_H 128
#define TAIL_W 128
#define TAIL_H 256
#define FIN_W 128
#define FIN_H 128

typedef struct {
	int w, h;
	Col* px;
	uint32_t version;
	bool clamp; // clamp-to-edge (painted canvases) vs repeat
} Texture;

extern Texture g_tex[TEX_COUNT];

void tex_init_all(void);
static inline void tex_touch(int id) { g_tex[id].version++; }
