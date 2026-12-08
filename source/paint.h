// paint.h - stylus painting onto the face, tail and fin textures.
// Canvases are overlays: alpha 0 shows the base colour (skin / tail / fin colour).
#pragma once
#include "gfx.h"
#include "tex.h"

enum { TOOL_PEN, TOOL_AIR, TOOL_FILL, TOOL_ERASE, TOOL_PICK, TOOL_COUNT };

typedef struct {
	int tool;
	Col color;
	float size;   // radius in texels
	bool mirror;  // paint both halves symmetrically
} Brush;

typedef struct {
	int tex;
	Col* undo;
	bool hasUndo;
	bool down;
	float lx, ly;
	bool dirty;   // needs saving
} Canvas;

#define FACE_TPLS 4
#define TAIL_TPLS 4
#define FIN_TPLS 3
extern const char* const FACE_TPL_NAMES[FACE_TPLS];
extern const char* const TAIL_TPL_NAMES[TAIL_TPLS];
extern const char* const FIN_TPL_NAMES[FIN_TPLS];

void canvas_init(Canvas* c, int tex);
// Coordinates are in texels. Returns true if the brush colour was picked.
bool canvas_press(Canvas* c, Brush* b, float x, float y, Col base);
void canvas_drag(Canvas* c, const Brush* b, float x, float y);
void canvas_release(Canvas* c);
void canvas_undo(Canvas* c);
void canvas_snapshot(Canvas* c);
void canvas_clear(Canvas* c);

void tpl_face(Col* px, int style);
void tpl_tail(Col* px, int style, Col accent);
void tpl_fin(Col* px, int style, Col accent);
