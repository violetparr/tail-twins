// story.h - the story: cutscenes, dialogue, and the people of the islands.
//
// Chapter 1, "The Storm": two princesses spend a lovely day on the castle
// island until Morwenna the sea witch rises from the waves, steals their magic,
// whips up a typhoon, blasts our heroine far across the sea and drags her
// friend into the deep. She lands on Coralbloom Atoll, where the merfolk tell
// her about the Clam in the grotto.
#pragma once
#include "mermaid.h"
#include "look.h"
#include "r3d.h"
#include "gfx.h"

enum { CH_NEW, CH_STRANDED, CH_QUEST };  // saved story progress
enum { FOLK_COUNT = 5 };                 // four mer-ladies and Finnegan

typedef struct { V3 p; float vy, t, life; Col c; } Spark;
#define MAX_SPARKS 48

typedef struct {
	int chapter;
	uint8_t talked;           // bit per folk: spoken to at least once
	uint8_t finTip;           // Finnegan's next tip

	// cutscene
	bool active;
	int beat;
	float bt;                 // seconds into the current beat
	float total;
	bool camOn;               // the story is holding the camera
	V3 camEye, camTarget;
	float fov, shake;
	float letterbox, fade, flash;
	Col fadeCol;
	const char* title; const char* subtitle;
	float titleA;

	// dialogue: one line at a time, typed out
	const char* speaker;
	char line[200];
	float lineT;              // seconds since the line appeared
	bool lineDone;            // typed out
	bool lineWait;            // the beat is waiting for it
	Col speakerCol;

	// talking to the island folk
	int talkWho;              // -1 none
	int talkLine;
	int nearFolk;             // folk in reach, or -1

	// the cast
	Look friendLook, witchLook, folkLook;
	Mermaid friendM, witch;
	Mermaid folk[FOLK_COUNT];
	float folkPoseT[FOLK_COUNT];
	bool castInit;

	// effects
	float cage[2];            // 0 none .. 1 slammed down; < 0 dissolving
	float heroGlow, friendGlow, witchGlow;
	float beamT; V3 beamA, beamB; Col beamCol;
	float wispT;              // the friend's magic streaming to the witch
	float orbT; V3 orbFrom, orbTo; // the heroine's magic thrown out to sea
	float twinkleT; V3 twinkleAt;
	float vortex;             // typhoon overhead 0..1
	float boltT; V3 boltA, boltB; uint32_t boltSeed;
	float splashT; V3 splashAt;
	float sparkleT; V3 sparkleAt;
	Spark sparks[MAX_SPARKS];
	V3 witchHome;
	float rain;
} Story;

struct Game;
void story_init(struct Game* g);
void story_start_opening(struct Game* g);
// While a cutscene or a conversation runs, the story drives everything; this
// returns true and the game skips its own controls.
bool story_update(struct Game* g, const void* input, float dt);
// The island folk carry on with their lives whatever the heroine does.
void story_update_cast(struct Game* g, float dt);
void story_draw(struct Game* g, Frame3D* f);
void story_overlay(struct Game* g, DrawList* dl);
void story_bottom(struct Game* g, DrawList* dl);
bool story_swim_locked(const struct Game* g); // no mermaid form yet
V3 story_stranded_spot(float* yaw);           // where she wakes up on Coralbloom
void story_save(struct Game* g);
