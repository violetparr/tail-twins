// physics.h - 3D Verlet chains for hair cards, the tail, fin rays and kelp.
#pragma once
#include "math3d.h"

#define CHAIN_MAX 16

typedef struct {
	V3 p[CHAIN_MAX];      // positions
	V3 o[CHAIN_MAX];      // previous positions (velocity = p - o)
	float len[CHAIN_MAX]; // rest distance from node i-1 to node i
	int n;
} Chain;

typedef struct { V3 c; float r; } Sphere;

typedef struct {
	const V3* rest;       // target pose per node (may be NULL)
	const float* stiff;   // per-node pull toward rest pose, 0..1 per step
	V3 accel;             // gravity/buoyancy, m/s^2
	V3 (*field)(V3 p, float t); // water current, m/s^2
	float fieldScale;
	float time;
	float drag;           // velocity loss per step
	const Sphere* spheres; // colliders
	int nspheres;
	int iters;
} ChainParams;

void chain_init(Chain* c, V3 root, V3 dir, int n, float segLen);
void chain_step(Chain* c, V3 root, const ChainParams* prm, float dt);
V3 water_current(V3 p, float t);
