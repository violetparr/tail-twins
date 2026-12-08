// mermaid.h - a 3D mermaid twin: elegant body, painted face, flat hair cards,
// and physics for hair, tail and fins.
#pragma once
#include "math3d.h"
#include "physics.h"
#include "look.h"
#include "r3d.h"

#define MAX_CARDS 34
#define MAX_RAYS 7
#define TAIL_NODES 12
#define TAIL_LEN 1.0f
#define TAIL_TEX_HALFW 0.135f // tail half-width that spans the full texture width

typedef struct {
	float lon, lat;   // root on the head (radians); lon 0 = face, +lon = her +x side
	V3 d0, d1;        // rest direction near the root / further down (body-local)
	float width;      // metres
	float lenK;       // multiplier of the hair length slider
	float absLen;     // if > 0: fixed length in metres (bangs, tendrils)
	float shade;      // inner layers are darker
} CardDef;

typedef struct {
	Look* look;
	int twin;
	V3 pos, vel;        // pos = hip, where torso meets tail
	float yaw, pitch;   // heading
	float tilt;         // 0 upright (studio) .. 1 horizontal (swimming)
	Basis body, head;
	V3 headC;
	float t, phase, swim, kickPhase;

	Chain tail;
	Chain rays[MAX_RAYS];
	int nrays;
	float rayAng[MAX_RAYS], rayLen[MAX_RAYS], finBase;
	uint8_t rayLobe[MAX_RAYS];
	Chain hair[MAX_CARDS];
	CardDef cards[MAX_CARDS];
	int ncards;
	uint32_t key;
} Mermaid;

void mermaid_init(Mermaid* m, Look* look, int twin, V3 pos);
// swimMode: free swimming; otherwise she glides back to studioPos and floats upright.
void mermaid_update(Mermaid* m, float steerYaw, float steerPitch, float thrust, bool swimMode,
                    V3 studioPos, float dt, float time);
void mermaid_draw(const Mermaid* m, Frame3D* f);

V3 mermaid_local(const Mermaid* m, V3 l);   // body-local point -> world
V3 mermaid_tail_point(const Mermaid* m, float u);

// Shared with the paint UI so guides match the model.
void tail_profile(float u, float* halfWidth, float* halfDepth);
int fin_layout(int shape, float* ang, float* lenMul, uint8_t* lobe);
