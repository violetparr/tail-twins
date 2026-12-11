// level.h - big scenery made by tools/envbake.c: the castle island, the grotto.
// A level is drawn as one static mesh with its lighting baked into the vertex
// colours; the frame only says where it goes, how it is tinted (storms,
// lightning) and how much fog lies over it, so the 3DS GPU does the work.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include "math3d.h"

typedef struct { float x, y, z, u, v; uint8_t c[4]; } LevelVtx;

#define LEVEL_CHUNKS 8 // per side: the level is drawn in pieces, and pieces off screen are skipped
typedef struct { int first, count; V3 c; float r; } LevelChunk; // triangles in order[], bounding sphere (model space)

typedef struct {
	bool ok;
	int nvert, ntri, texSize, grid;
	float lo[3], hi[3];       // model-space bounds
	const LevelVtx* v;        // nvert, three per triangle
	const uint16_t* tex565;   // texSize^2, RGB565, top row first
	const float* height;      // grid^2, model-space walkable top (or < -1e8)
	V3 offset; float scale;   // where it stands in the world
	uint16_t* order;          // triangle indices grouped by chunk
	LevelChunk chunks[LEVEL_CHUNKS * LEVEL_CHUNKS];
	int nchunks;
} Level;

bool level_load(Level* L, const void* blob, size_t size);
// Walkable height in world units at (x, z), or -1e9 where there is none.
float level_height(const Level* L, float x, float z);
// Is (x, z) within the level's footprint?
bool level_covers(const Level* L, float x, float z, float pad);
V3 level_world(const Level* L, V3 local);
