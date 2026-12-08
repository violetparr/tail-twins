// r3d.h - platform-independent 3D frame: world-space triangles with materials.
// Lighting is done per vertex on the CPU, so the GPU just transforms and textures.
#pragma once
#include "gfx.h"
#include "math3d.h"

enum { MODE_MODULATE, MODE_OVERLAY }; // overlay: mix(base, tex.rgb, tex.a) * light
enum { PASS_OPAQUE, PASS_CUTOUT, PASS_BLEND };

typedef struct { float x, y, z, u, v; Col c; } Vtx;
typedef struct { Vtx v[3]; uint8_t mat; float key; } Tri3;
typedef struct { uint8_t tex, mode, pass; Col base; } Material;
typedef struct { int mat, first, count; } Batch; // first/count in vertices

typedef struct {
	V3 eye, target;
	float fovy; // radians
	V3 fwd, right, up; // derived
	float focus; // distance to the subject (stereo convergence)
} Camera;

typedef struct {
	V3 sunDir; // direction light travels
	float ambR, ambG, ambB, sunR, sunG, sunB;
	float fogR, fogG, fogB, fogDensity;
	float time;
} Lighting;

#define R3_MAX_TRIS 6500
#define R3_MAX_MATS 48

typedef struct {
	Tri3 tris[R3_MAX_TRIS];
	int ntri;
	Material mats[R3_MAX_MATS];
	int nmat;
	uint16_t order[R3_MAX_TRIS];
	Batch batches[R3_MAX_MATS * 2 + 64];
	int nbatch;
	Camera cam;
	Lighting light;
	Col clear;
} Frame3D;

void r3_begin(Frame3D* f, const Camera* cam);
int r3_mat(Frame3D* f, int tex, int mode, int pass, Col base);
void r3_tri(Frame3D* f, int mat, Vtx a, Vtx b, Vtx c);
void r3_quad(Frame3D* f, int mat, Vtx a, Vtx b, Vtx c, Vtx d);
void r3_billboard(Frame3D* f, int mat, V3 p, float size, Col c);
void r3_finish(Frame3D* f); // sort and batch

static inline Vtx vtx(V3 p, float u, float v, Col c) { Vtx r = { p.x, p.y, p.z, u, v, c }; return r; }

// Shade a vertex: albedo * (ambient + sun) + caustics, then underwater fog.
Col r3_shade(const Frame3D* f, V3 p, V3 n, Col albedo, float alpha, bool twoSided);
float r3_caustic(float x, float z, float t);
void r3_tube(Frame3D* f, int mat, const V3* pts, const float* r, int n, V3 ref, int sides, Col albedo);
