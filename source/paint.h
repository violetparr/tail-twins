// paint.h - stylus painting onto the face, outfit, tail, fin and hair-lock textures.
// Face/outfit/tail canvases are overlays (alpha 0 shows the base colour); the fin
// and lock canvases are full textures whose alpha is the shape itself.
#pragma once
#include "gfx.h"
#include "tex.h"

enum { TOOL_PEN, TOOL_AIR, TOOL_FILL, TOOL_ERASE, TOOL_PICK, TOOL_COUNT };

typedef struct {
	int tool;
	Col color;
	float size;     // radius in texels
	float opacity;  // 0..1
	bool mirror;    // paint symmetrically
} Brush;

typedef struct {
	int tex;
	int part;
	Col* undo;
	bool hasUndo;
	bool down;
	float lx, ly;
	bool dirty;     // needs saving
} Canvas;

extern const int TPL_COUNT[PARTS];
extern const char* const* const TPL_NAMES[PARTS];

void canvas_init(Canvas* c, int tex, int part);
// Coordinates are in texels. Returns true if the brush colour was picked.
bool canvas_press(Canvas* c, Brush* b, float x, float y, Col base);
void canvas_drag(Canvas* c, const Brush* b, float x, float y);
void canvas_release(Canvas* c);
void canvas_undo(Canvas* c);
void canvas_snapshot(Canvas* c);
void canvas_clear(Canvas* c);

// Starting designs. Colours: a = main, b = second (e.g. accent / hair tip).
void tpl_apply(int part, Col* px, int style, Col a, Col b);
