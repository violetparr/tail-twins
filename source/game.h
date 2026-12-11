// game.h - platform-independent game state for Tail Twins.
#pragma once
#include "gfx.h"
#include "look.h"
#include "mermaid.h"
#include "paint.h"
#include "r3d.h"
#include "ocean.h"
#include "story.h"

enum {
	BTN_A = 1 << 0, BTN_B = 1 << 1, BTN_X = 1 << 2, BTN_Y = 1 << 3,
	BTN_L = 1 << 4, BTN_R = 1 << 5, BTN_START = 1 << 6, BTN_SELECT = 1 << 7,
	BTN_UP = 1 << 8, BTN_DOWN = 1 << 9, BTN_LEFT = 1 << 10, BTN_RIGHT = 1 << 11,
};

typedef struct {
	float stickX, stickY;   // -1..1, +y = down
	float cX, cY;           // New 3DS C-Stick, same range (0 on older models)
	bool touch, touchDown;  // held / pressed this frame
	int tx, ty;             // bottom-screen touch position
	uint32_t down, held;    // BTN_ flags
} Input;

enum { GROUP_PAINT, GROUP_STYLE };
enum { TAB_FACE, TAB_TOP, TAB_TAIL, TAB_FINS, TAB_LOCKS, TAB_HAIR, TAB_BODY, TAB_SHINE, TAB_WATER, TAB_COUNT };
enum { CT_SKIN, CT_TAIL, CT_SCALES, CT_TOP, CT_FINS, CT_CROWN, COLOUR_TARGETS };

#define MAX_BUBBLES 64
#define MAX_MOTES 36
#define NUM_KELP 8

typedef struct { V3 p; float r, vy, wob; } Bubble;

typedef struct Game {
	Look looks[2];
	Mermaid twins[2];
	int sel, group, tab;
	float time;
	uint32_t rng;
	bool swimMode;

	Canvas canvas[2][PARTS];
	Brush brush;
	uint8_t brushSize, brushOpacity; // sliders 0-100
	bool painting, paintBack;
	int cursorX, cursorY;
	Col recent[6];

	// colour wheel state
	float pickH, pickS, pickV;
	const Col* pickFor;
	int hairTarget;   // 0 roots, 1 tips
	int shineTarget;  // CT_*
	uint8_t regen;    // parts whose starting design should be redrawn in new colours

	// camera
	float camYaw, camPitch, camZoom, tabYaw;
	V3 camTarget, camEye;
	bool camInit;
	float ocYaw, ocPitch;   // out in the ocean: the way the camera looks, and how high it sits
	float camFov;           // degrees
	uint32_t frame;         // frames since start
	float cpuMs, gpuMs; int tris, culled; // shown with the frame rate (SELECT)
	Story story;

	// world
	Bubble bubbles[MAX_BUBBLES];
	int nbubbles;
	float bubbleT;
	Chain kelp[NUM_KELP];
	V3 motes[MAX_MOTES];
	float wave;
	Ocean ocean;

	int activeSlider;
	int renameRequest;     // twin index the frontend should rename, or -1
	char saveDir[128];
	bool looksDirty;
	float idleT;
	char toast[40];
	float toastT;
	bool showFps;
	float fps;
} Game;

void game_init(Game* g, const char* saveDir, uint32_t seed);
void game_update(Game* g, const Input* in, float dt);
void game_render(Game* g, Frame3D* top, DrawList* bottom, DrawList* topOverlay);
// START skips a cutscene instead of quitting
bool game_wants_start(const Game* g);
void game_save(Game* g, bool force);
void game_set_name(Game* g, int twin, const char* name);

// world.c
void world_init(Game* g);
void world_update(Game* g, float dt);
void world_draw(Game* g, Frame3D* f);
void world_draw_particles(Game* g, Frame3D* f);
void world_bubbles(Game* g, V3 at, int count, float spread);
void world_lighting(Lighting* L, float time);
