// mermaid.h - a 3D mermaid twin: sculpted body, painted head and outfit, hair
// locks that drape over the scalp, a tail, and fins whose shape is painted.
#pragma once
#include "math3d.h"
#include "physics.h"
#include "look.h"
#include "r3d.h"

#define MAX_CARDS 40
#define FIN_N 9
#define FR_N 5
#define TAIL_NODES 14
#define TAIL_TEX_HALFW 0.135f // tail half-width that spans the whole tail canvas
#define TOP_W_M 0.34f         // outfit canvas: body width covered by each half
#define TOP_H_M 0.68f         // outfit canvas: height from hips to chin

typedef struct {
	float lon, lat;       // root on the head (radians); lon 0 = face, +lon = her +x side
	V3 rootLocal;         // explicit head-local root for clustered styles
	bool useRoot;
	V3 start;             // optional lift direction near the root (body-local)
	bool hasStart;
	V3 fall;              // body-local direction the lock falls toward
	float width, len;     // metres
	float curve, phase;   // lateral S-curve, so locks weave across each other
	float twist;          // radians of twist along the lock
	float shade, vOff;
	uint8_t cols;         // 1 = thin wisp, 2 = full curved lock
	uint8_t flipU;
	uint8_t fringe;       // short lock over the forehead: fuller root, tidy placement
} CardDef;

typedef struct {
	Look* look;
	int twin;
	V3 pos, vel;          // pos = hip, where torso meets tail
	float yaw, pitch;
	float tilt;           // 0 upright (studio) .. 1 horizontal (swimming)
	float part, partTarget; // 0..1: hair swept forward over her shoulders, to show her back
	Basis body, head;
	V3 headC;
	Ellipsoid headEll;
	float t, phase, swim, kickPhase;
	float tailLen;

	Chain tail;
	V3 tipP;
	Basis tipB;           // x = side, y = along the tail (down), z = fin-plane normal
	V3 finP[FIN_N * FIN_N], finO[FIN_N * FIN_N];
	V3 frP[2][FR_N * FR_N], frO[2][FR_N * FR_N];
	bool finInit;

	Chain hair[MAX_CARDS];
	CardDef cards[MAX_CARDS];
	int ncards;
	Chain braid;
	bool hasBraid;
	Chain chair[8];       // hair chains of the imported model
	bool chairInit;
	bool openWater;       // swimming in the ocean: the game keeps her in bounds, not the grotto
	bool onLand;          // walking on an island as a princess (the game moves her)
	float legT;           // 0 mermaid .. 1 princess (she changes form at 0.5)
	float walkPhase, walkSpeed;
	float undul, bank;    // body wave (pitch) and lean into turns while swimming
	uint8_t chairModel;   // which imported model her hair chains belong to
	uint32_t key;
	// --- characters other than the heroine, and acting for the story
	int8_t modelSea, modelLand; // imported models for each form (MODEL_*, -1 none)
	int8_t texVariant;    // -1: the model's own colours, else a recoloured copy
	float scale;          // 1 = as imported
	uint8_t pose;         // POSE_*: what her arms are doing
	float poseW;          // 0 natural .. 1 fully in the pose
	float lookYaw, lookPitch; // turn of the head on top of the natural drift
	bool procedural;      // drawn with the built-in sculpted body (the sea witch)
	float faceYaw;        // out of the water and not swimming, she turns to face this way
	bool hidden;
} Mermaid;

void mermaid_init(Mermaid* m, Look* look, int twin, V3 pos);
void mermaid_update(Mermaid* m, float steerYaw, float steerPitch, float thrust, bool swimMode,
                    V3 studioPos, float dt, float time, float waveBoost);
void mermaid_draw(const Mermaid* m, Frame3D* f);

V3 mermaid_local(const Mermaid* m, V3 l);
void mermaid_set_models(Mermaid* m, int sea, int land); // MODEL_* for each form, -1 none
// Move her and everything that trails behind her (hair, tail, fins) at once.
void mermaid_teleport(Mermaid* m, V3 pos, float yaw);
V3 mermaid_tail_point(const Mermaid* m, float u);

// Shared with the paint screens so their guides match the model.
void tail_profile(float u, float* halfWidth, float* halfDepth);
void head_outline_uv(int shape, float a, float* u, float* v); // a: 0..2pi around the face
float torso_halfwidth(int figure, float y);
