// ocean.h - the open ocean outside the twins' grotto: rolling sand around the
// grotto arch, a kelp forest to the north, a coral reef to the east, a rocky
// canyon to the west and the dark Drop to the south. Pearls are hidden all
// over it, fish school about, and the bottom screen shows a map.
#pragma once
#include <stddef.h>
#include "level.h"
#include "r3d.h"
#include "mermaid.h"

#define OCEAN_SURFACE 7.0f
#define CASTLE_X 30.0f            // the castle island's centre and size
#define CASTLE_Z 52.0f
#define CASTLE_SCALE 72.0f
#define OCEAN_RADIUS 104.0f
#define OCEAN_CELL 9.0f
#define OCEAN_CELLS 24            // feature cells per side
#define OCEAN_SCHOOLS 6
#define OCEAN_MAP 25              // map cells per side

#define ISLAND_COUNT 4
typedef struct { float x, z, r, h; const char* name; } Island;
extern const Island ISLANDS[ISLAND_COUNT];
// island she is standing on (dry or shallow), or -1
int ocean_island_at(float x, float z);
// keep a point outside the castle's towers; true if it was inside
bool ocean_push_out(V3* p, float pad);

enum { REGION_HOME, REGION_KELP, REGION_REEF, REGION_DROP, REGION_CANYON, REGIONS };
extern const char* const REGION_NAMES[REGIONS];

typedef struct {
	V3 anchor;
	float radius, speed, phase, depth;
	Col body, fin;
	int n;
} School;

typedef struct {
	uint8_t collected[(OCEAN_CELLS * OCEAN_CELLS + 7) / 8];
	int pearls, total;
	int region;
	bool dirty;
	School schools[OCEAN_SCHOOLS];
	Col map[OCEAN_MAP * OCEAN_MAP];
	V3 pearlAt[OCEAN_CELLS * OCEAN_CELLS];
	uint8_t hasPearl[(OCEAN_CELLS * OCEAN_CELLS + 7) / 8];
	float sparkleT;
	V3 sparkleAt;
} Ocean;

void ocean_init(Ocean* o);
float ocean_ground(float x, float z);   // whatever she stands on: seabed, island or castle
float ocean_seabed(float x, float z);   // the sea floor and sculpted islands only
// The castle island model (data/castle_level.bin), handed over before game_init().
void ocean_set_castle(const void* blob, size_t size);
void ocean_set_castle_far(const void* blob, size_t size); // a lighter copy for seeing it from afar
extern Level g_castle;
extern float g_storm, g_flash;
int ocean_region(float x, float z);
V3 ocean_spawn(float* yaw);       // just outside the grotto arch
// pearl i (cell index) exists? fills its position
bool ocean_pearl(const Ocean* o, int cell, V3* p);

// Keep her between the sand and the surface and inside the map.
void ocean_steer(Ocean* o, Mermaid* m, float dt);
// Pearls she swims through; returns true when one was picked up.
bool ocean_collect(Ocean* o, const Mermaid* m);
void ocean_lighting(Lighting* L, float time, float camY);
void ocean_draw(const Ocean* o, Frame3D* f, float time, V3 player);
bool ocean_load(Ocean* o, const char* path);
void ocean_save(Ocean* o, const char* path);
