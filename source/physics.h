// physics.h - 3D Verlet chains for hair locks, the tail and kelp, plus a
// simple "rest-spring cloth" used for the fins.
#pragma once
#include <stdbool.h>
#include "math3d.h"

#define CHAIN_MAX 16

typedef struct {
	V3 p[CHAIN_MAX];      // positions
	V3 o[CHAIN_MAX];      // previous positions (velocity = p - o)
	float len[CHAIN_MAX]; // rest distance from node i-1 to node i
	int n;
} Chain;

typedef struct { V3 c; float r; } Sphere;
typedef struct { V3 c; Basis b; V3 r; } Ellipsoid; // collide with an oriented ellipsoid (the head)

typedef struct {
	const V3* rest;       // target pose per node (may be NULL)
	const float* stiff;   // per-node pull toward rest pose, 0..1 per step
	V3 accel;             // gravity/buoyancy, m/s^2
	V3 (*field)(V3 p, float t); // water current, m/s^2
	float fieldScale;
	float time;
	float drag;           // velocity loss per step
	const Sphere* spheres;
	int nspheres;
	const Ellipsoid* ell;
	int iters;
	// flutter: a wave of sideways force that grows toward the tip
	V3 flutterDir;
	float flutterAmp, flutterFreq, flutterPhase;
	float ftlDamp;        // how much of each length correction is taken out of the speed (0 = 0.85)
} ChainParams;

void chain_init(Chain* c, V3 root, V3 dir, int n, float segLen);
void chain_step(Chain* c, V3 root, const ChainParams* prm, float dt);
V3 water_current(V3 p, float t);
// Push p out of the ellipsoid (scaled by k). Returns true if it moved.
bool ellipsoid_push(const Ellipsoid* e, float k, V3* p);
