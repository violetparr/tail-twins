// r3d.h - platform-independent 3D frame: world-space triangles with materials.
// Lighting is computed per vertex on the CPU. Specular shine travels in a second
// texture coordinate (s = intensity, t = hue row) that samples a small ramp
// texture and is added on the GPU, so highlights stay white on any colour.
#pragma once
#include "gfx.h"
#include "math3d.h"
#include "level.h"

enum { MODE_MODULATE, MODE_OVERLAY }; // overlay: mix(base, tex.rgb, tex.a) * light
enum { PASS_OPAQUE, PASS_CUTOUT, PASS_BLEND };
enum { FINISH_MATTE, FINISH_SATIN, FINISH_GLOSS, FINISH_PEARL, FINISH_METAL, FINISH_GLITTER, FINISHES };

typedef struct { float x, y, z, u, v, s, t; Col c; } Vtx;
typedef struct { Vtx v[3]; uint8_t mat; float key; } Tri3;
typedef struct {
	uint8_t tex, mode, pass;
	uint8_t specMask; // highlight only where the texture is painted (outfit on skin)
	Col base;
} Material;
typedef struct { int mat, first, count; } Batch; // first/count in vertices

typedef struct {
	V3 eye, target;
	float fovy;          // radians
	V3 fwd, right, up;   // derived
	float focus;         // distance to the subject (stereo convergence)
} Camera;

typedef struct {
	V3 sunDir;           // direction light travels
	float ambR, ambG, ambB, sunR, sunG, sunB;
	float fogR, fogG, fogB, fogDensity;
	float time;
	float knee;          // light above this rolls off softly (0 = plain clipping)
	bool dry;            // above water: no caustics
} Lighting;

// Per-vertex light result
typedef struct { float r, g, b, spec, hue, fog; } Light;

#define R3_MAX_TRIS 18000
#define R3_MAX_MATS 64

// a level drawn this frame: baked colours times tint, then fogged by distance
typedef struct { const Level* L; float tint[3]; } LevelDraw;
#define R3_MAX_LEVELS 2

typedef struct {
	Tri3 tris[R3_MAX_TRIS];
	int ntri;
	Material mats[R3_MAX_MATS];
	int nmat;
	uint16_t order[R3_MAX_TRIS];
	Batch batches[R3_MAX_MATS * 4 + 256];
	int nbatch;
	Camera cam;
	Lighting light;
	Col clear;
	LevelDraw levels[R3_MAX_LEVELS];
	int nlevel;
	float farZ;          // far clip distance (metres)
	V3 plN[5]; float plD[5]; // view frustum: near, left, right, bottom, top (inside: dot(n,p)+d >= 0)
	int culled;          // triangles dropped this frame (off screen)
} Frame3D;

// Is a sphere at least partly inside the view? Skip whole objects with it.
bool r3_visible(const Frame3D* f, V3 c, float r);

void r3_level(Frame3D* f, const Level* L, float r, float g, float b);

void r3_begin(Frame3D* f, const Camera* cam);
int r3_mat(Frame3D* f, int tex, int mode, int pass, Col base);
int r3_mat_masked(Frame3D* f, int tex, int mode, int pass, Col base);
void r3_tri(Frame3D* f, int mat, Vtx a, Vtx b, Vtx c);
void r3_quad(Frame3D* f, int mat, Vtx a, Vtx b, Vtx c, Vtx d);
void r3_billboard(Frame3D* f, int mat, V3 p, float size, Col c);
void r3_finish(Frame3D* f); // sort and batch

static inline Vtx vtx(V3 p, float u, float v, Col c) { Vtx r = { p.x, p.y, p.z, u, v, 0, 0, c }; return r; }

Light r3_light(const Frame3D* f, V3 p, V3 n, bool twoSided, int finish);
// A lit vertex: colour = albedo * light (+ tinted metal highlight), shine in s/t.
Vtx r3_lit(const Frame3D* f, V3 p, V3 n, float u, float v, Col albedo, float alpha, bool twoSided, int finish);
// For painted overlays: colour = light only; shine from a separate finish.
Vtx r3_lit_overlay(const Frame3D* f, V3 p, V3 n, float u, float v, float alpha, int diffuseFinish, int shineFinish);
// Both variants from one lighting pass: painted-overlay vertex and plain albedo vertex.
void r3_lit_both(const Frame3D* f, V3 p, V3 n, float u, float v, Col albedo, int finish, Vtx* overlay, Vtx* plain);
Col r3_shade(const Frame3D* f, V3 p, V3 n, Col albedo, float alpha, bool twoSided);
float r3_caustic(float x, float z, float t);
void r3_tube(Frame3D* f, int mat, const V3* pts, const float* r, int n, V3 ref, int sides, Col albedo, int finish);
