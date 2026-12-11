// story.c - see story.h. The opening cutscene is a list of beats: each beat
// frames a shot, moves the cast, fires effects and, if it has a line of
// dialogue, waits for it to be read before moving on.
#include "story.h"
#include "game.h"
#include "custom.h"
#include "ocean.h"
#include "tex.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define G_A "\xEE\x80\x80"

static const Col C_HERO = HEXC(0xFF9AC8), C_FRIEND = HEXC(0xFFB84A), C_WITCH = HEXC(0xC69AFF);
static const Col C_FOLK = HEXC(0x86E8D6), C_FIN = HEXC(0x8CC4FF);
static const char* const FRIEND_NAME = "Marigold";
static const char* const WITCH_NAME = "Morwenna";
static const char* const FOLK_NAMES[FOLK_COUNT] = { "Auntie Coralie", "Pearlina", "Nerissa", "Wavelyn", "Finnegan" };

// ------------------------------------------------------------------ helpers

static float hash1(int a, int b) { uint32_t h = (uint32_t)a * 374761393u + (uint32_t)b * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return (h ^ (h >> 16)) / 4294967296.0f; }
static float ease(float t) { t = clampf(t, 0, 1); return t * t * (3 - 2 * t); }
static V3 v3lerp3(V3 a, V3 b, float t) { return v3add(a, v3mul(v3sub(b, a), t)); }
static float yaw_to(V3 from, V3 to) { return atan2f(to.x - from.x, to.z - from.z); }
static float wrapf(float a) { while (a > PI_F) a -= TAU_F; while (a < -PI_F) a += TAU_F; return a; }

// a point on the castle island model (x, z in model units), standing on it
static V3 isle(float mx, float mz)
{
	V3 p = g_castle.ok ? level_world(&g_castle, v3(mx, 0, mz)) : v3(CASTLE_X + mx * 72, 0, CASTLE_Z + mz * 72);
	p.y = ocean_ground(p.x, p.z);
	return p;
}
static V3 ground(float x, float z) { return v3(x, ocean_ground(x, z), z); }

static float hip_height(const Mermaid* m)
{
	int k = m->modelLand >= 0 ? m->modelLand : MODEL_HERO_LAND;
	return custom_model_height(k) * (m->scale > 0 ? m->scale : 1);
}

// stand a land character on a spot
static void stand(Mermaid* m, V3 g, float yaw)
{
	m->pos = v3add(g, v3(0, hip_height(m), 0));
	m->yaw = yaw;
	m->walkSpeed = 0;
}

// walk toward a spot; true once there
static bool walk(Mermaid* m, V3 to, float speed, float dt)
{
	V3 d = v3sub(to, m->pos);
	d.y = 0;
	float dist = v3len(d);
	float want = dist > 0.05f ? speed : 0;
	m->walkSpeed += (want - m->walkSpeed) * (1 - expf(-6 * dt));
	if (dist > 0.05f) {
		float ty = atan2f(d.x, d.z);
		m->yaw += wrapf(ty - m->yaw) * (1 - expf(-7 * dt));
		float step = fminf(dist, m->walkSpeed * dt);
		m->pos = v3madd(m->pos, v3mul(d, 1 / dist), step);
	}
	m->walkPhase += m->walkSpeed * 3.4f * dt;
	float bob = fabsf(fsin(m->walkPhase)) * 0.03f * clampf(m->walkSpeed / 2, 0, 1);
	m->pos.y = ocean_ground(m->pos.x, m->pos.z) + hip_height(m) + bob;
	return dist < 0.12f;
}

static void turn_to(Mermaid* m, V3 at, float dt)
{
	m->yaw += wrapf(yaw_to(m->pos, at) - m->yaw) * (1 - expf(-6 * dt));
}

static void pose(Mermaid* m, int p, float dt)
{
	if (p != m->pose && m->poseW > 0.05f) { m->poseW -= dt * 5; return; } // ease out of the old pose first
	m->pose = (uint8_t)p;
	m->poseW += ((p ? 1.0f : 0.0f) - m->poseW) * (1 - expf(-7 * dt));
}

static V3 chest(const Mermaid* m) { return v3madd(v3madd(m->pos, m->body.y, 0.32f * (m->scale > 0 ? m->scale : 1)), m->body.z, 0.12f); }
static V3 face(const Mermaid* m) { return custom_uses(m) ? custom_face(m) : m->headC; }
static V3 hands(const Mermaid* m) { return v3madd(v3madd(m->pos, m->body.y, 0.38f), m->body.z, 0.55f); }

static void spark(Story* S, V3 p, Col c, int n, float spread, uint32_t* rng)
{
	for (int k = 0; k < n; k++)
		for (int i = 0; i < MAX_SPARKS; i++)
			if (S->sparks[i].life <= 0) {
				Spark* s = &S->sparks[i];
				s->p = v3add(p, v3((rng_float(rng) - 0.5f) * spread, (rng_float(rng) - 0.5f) * spread, (rng_float(rng) - 0.5f) * spread));
				s->vy = 0.3f + rng_float(rng) * 0.8f;
				s->t = 0; s->life = 0.8f + rng_float(rng) * 0.9f; s->c = c;
				break;
			}
}

// ------------------------------------------------------------------ dialogue

static void say(Story* S, const char* who, Col c, const char* fmt, ...) __attribute__((format(printf, 4, 5)));
#include <stdarg.h>
static void say(Story* S, const char* who, Col c, const char* fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(S->line, sizeof S->line, fmt, ap);
	va_end(ap);
	S->speaker = who;
	S->speakerCol = c;
	S->lineT = 0;
	S->lineDone = false;
	S->lineWait = true;
}

static void hush(Story* S) { S->speaker = NULL; S->line[0] = 0; S->lineWait = false; }

// typed at 38 letters a second; A finishes the line, then moves on. In a
// cutscene a read line also moves on by itself after a moment.
static void dialogue_update(Story* S, const Input* in, float dt, bool autoAdvance)
{
	if (!S->line[0]) return;
	S->lineT += dt;
	int len = (int)strlen(S->line);
	float typed = S->lineT * 38;
	if (typed >= len) S->lineDone = true;
	bool a = in && (in->down & BTN_A);
	if (a) {
		if (!S->lineDone) { S->lineT = len / 38.0f + 0.01f; S->lineDone = true; }
		else S->lineWait = false;
	}
	if (autoAdvance && S->lineDone && S->lineT > len / 38.0f + 1.6f + len * 0.025f) S->lineWait = false;
}

// ------------------------------------------------------------------ cast

static void make_cast(Game* g)
{
	Story* S = &g->story;
	// Marigold: the hero's look for her sliders, her own models
	S->friendLook = g->looks[0];
	S->friendLook.model = 1;
	strcpy(S->friendLook.name, FRIEND_NAME);
	mermaid_init(&S->friendM, &S->friendLook, 0, v3(0, 0, 0));
	mermaid_set_models(&S->friendM, MODEL_FRIEND_SEA, MODEL_FRIEND_LAND);
	S->friendM.phase = 2.3f;
	S->friendM.openWater = true;

	// Morwenna, the sea witch: sculpted from the built-in body until she has a
	// model of her own: lavender skin, a violet tail, wild white hair
	Look* w = &S->witchLook;
	look_default(w, 1);
	strcpy(w->name, WITCH_NAME);
	w->model = 0;
	w->back = BACK_LONG; w->front = FRONT_BACK; w->design = DESIGN_CURLS;
	w->hairLen = 90; w->hairVolume = 80; w->hairWild = 70; w->hairShine = 40;
	w->head = HEAD_REGAL; w->ears = EARS_FIN; w->figure = FIGURE_CURVY; w->frills = FRILLS_BIG;
	w->crown = CROWN_STAR; w->tailLen = 80; w->tailWidth = 70; w->finSize = 95;
	w->ripple = 80; w->flutter = 80; w->hairFloat = 90; w->hairSoft = 70; w->finSoft = 80;
	w->skin = HEXC(0xB8A2E6); w->tail = HEXC(0x3A1452); w->scales = HEXC(0x5CE6C4);
	w->top = HEXC(0x24102E); w->fins = HEXC(0x8A2AB0); w->hairColor = HEXC(0xF4F0FF);
	w->hairTip = HEXC(0xA864FF); w->crownCol = HEXC(0x44FFD8);
	w->finish[FT_TAIL] = FINISH_GLITTER; w->finish[FT_CROWN] = FINISH_METAL; w->finish[FT_SKIN] = FINISH_PEARL;
	mermaid_init(&S->witch, w, 1, v3(0, -50, 0));
	S->witch.procedural = true;
	S->witch.openWater = true;
	S->witch.hidden = true;

	// the island folk: mer-ladies in tail-dresses of different colours, and Finnegan
	S->folkLook = g->looks[0];
	S->folkLook.model = 1;
	S->folkLook.hairSoft = 40;
	S->folkLook.finish[FT_SKIN] = FINISH_MATTE; // cheaper to light, and they read fine without shine
	static const float HUE[4] = { 0.0f, 0.62f, 0.33f, 0.82f }, SAT[4] = { 1.0f, 1.1f, 0.9f, 1.15f };
	static const float SC[FOLK_COUNT] = { 0.98f, 0.9f, 1.04f, 0.86f, 1.0f };
	for (int k = 0; k < FOLK_COUNT; k++) {
		Mermaid* m = &S->folk[k];
		mermaid_init(m, &S->folkLook, 0, v3(0, -50, 0));
		bool man = k == 4;
		mermaid_set_models(m, -1, man ? MODEL_MERMAN : MODEL_MERLADY);
		m->texVariant = (int8_t)(man || HUE[k] == 0 ? -1 : custom_make_variant(MODEL_MERLADY, k, HUE[k], SAT[k]));
		m->scale = SC[k];
		m->onLand = true;
		m->legT = 1;
		m->openWater = true;
		m->phase = k * 1.3f;
	}
	S->castInit = true;
}

// where everyone lives on Coralbloom Atoll
static const struct { float x, z; } FOLK_AT[FOLK_COUNT] = { { 64.5f, -25.0f }, { 59.8f, -25.6f }, { 67.0f, -20.6f }, { 61.2f, -29.4f }, { 68.2f, -27.2f } };

V3 story_stranded_spot(float* yaw)
{
	if (yaw) *yaw = PI_F * 0.85f;
	return ground(62.0f, -20.5f);
}

static void place_folk(Story* S)
{
	V3 hero = story_stranded_spot(NULL);
	for (int k = 0; k < FOLK_COUNT; k++) {
		Mermaid* m = &S->folk[k];
		V3 gp = ground(FOLK_AT[k].x, FOLK_AT[k].z);
		stand(m, gp, yaw_to(gp, hero));
		mermaid_teleport(m, m->pos, m->yaw);
	}
}

// ------------------------------------------------------------------ save

void story_save(Game* g)
{
	if (!g->saveDir[0]) return;
	char p[192];
	snprintf(p, sizeof p, "%s/story.sav", g->saveDir);
	FILE* f = fopen(p, "wb");
	if (!f) return;
	uint8_t b[8] = { 'T', 'T', 'S', '1', (uint8_t)g->story.chapter, g->story.talked, g->story.finTip, 0 };
	fwrite(b, 1, 8, f);
	fclose(f);
}

static void story_load(Game* g)
{
	if (!g->saveDir[0]) return;
	char p[192];
	snprintf(p, sizeof p, "%s/story.sav", g->saveDir);
	FILE* f = fopen(p, "rb");
	if (!f) return;
	uint8_t b[8];
	if (fread(b, 1, 8, f) == 8 && !memcmp(b, "TTS1", 4) && b[4] <= CH_QUEST) {
		g->story.chapter = b[4];
		g->story.talked = b[5];
		g->story.finTip = b[6];
	}
	fclose(f);
}

void story_init(Game* g)
{
	Story* S = &g->story;
	memset(S, 0, sizeof(*S));
	S->talkWho = -1;
	S->nearFolk = -1;
	S->fov = 50;
	story_load(g);
	if (!custom_land_available() || !g_castle.ok) S->chapter = CH_QUEST; // nothing to tell without the models
#ifndef __3DS__
	if (getenv("TT_NOSTORY")) S->chapter = CH_QUEST; // test harness: straight to free play
#endif
	if (custom_land_available()) {
		make_cast(g);
		place_folk(S);
	}
}

bool story_swim_locked(const Game* g) { return g->story.chapter == CH_STRANDED; }

// ------------------------------------------------------------------ the opening

// the places the story happens
static V3 P_PATH_A, P_PATH_B, P_BEACH_A, P_BEACH_FA, P_OVER_H, P_OVER_F, P_WITCH, P_CASTLE, P_ISLE_C;
static V3 SEA_D, SEA_S; // toward the sea from the beach, and along the beach

// offsets in the beach's own frame: s along the beach, u up, d out to sea
static V3 rel(float s, float u, float d) { return v3add(v3add(v3mul(SEA_S, s), v3(0, u, 0)), v3mul(SEA_D, d)); }

static void find_places(void)
{
	P_PATH_A = isle(-0.15f, 0.118f);
	P_PATH_B = isle(0.035f, 0.118f);
	P_BEACH_A = isle(0.284f, 0.300f);
	P_BEACH_FA = isle(0.278f, 0.318f);
	P_OVER_H = isle(0.262f, 0.345f);
	P_OVER_F = isle(0.255f, 0.362f);
	P_CASTLE = isle(0.03f, -0.24f);
	P_CASTLE.y = g_castle.ok ? g_castle.offset.y + 0.2f * g_castle.scale : OCEAN_SURFACE + 10;
	P_ISLE_C = isle(0.0f, 0.0f);
	// the witch rises from the open sea a little way past the beach
	V3 d = v3(1, 0, 0);
	float r = 1;
	while (r < 60 && ocean_ground(P_OVER_H.x + d.x * r, P_OVER_H.z + d.z * r) > OCEAN_SURFACE - 1.2f) r += 0.5f;
	P_WITCH = v3(P_OVER_H.x + d.x * (r + 6.5f), OCEAN_SURFACE + 2.4f, P_OVER_H.z + d.z * (r + 6.5f) + 1.0f);
	SEA_D = v3norm(v3(P_WITCH.x - P_OVER_H.x, 0, P_WITCH.z - P_OVER_H.z));
	SEA_S = v3cross(v3(0, 1, 0), SEA_D);
}

void story_start_opening(Game* g)
{
	Story* S = &g->story;
	if (!S->castInit) return;
	find_places();
	S->active = true;
	S->beat = 0;
	S->bt = 0;
	S->total = 0;
	S->camOn = true;
	S->letterbox = 1;
	S->fade = 1;
	S->fadeCol = HEXC(0x000000);
	S->vortex = 0;
	S->cage[0] = S->cage[1] = 0;
	S->orbT = S->twinkleT = S->wispT = S->heroGlow = S->friendGlow = S->witchGlow = 0;
	S->rain = 0;
	g_storm = g_flash = 0;
	hush(S);
	Mermaid* h = &g->twins[g->sel];
	h->onLand = true;
	h->legT = 1;
	h->openWater = true;
	stand(h, P_PATH_A, PI_F * 0.5f);
	mermaid_teleport(h, h->pos, h->yaw);
	Mermaid* f = &S->friendM;
	f->onLand = true;
	f->legT = 1;
	f->hidden = false;
	stand(f, v3add(P_PATH_A, v3(0, 0, 1.0f)), PI_F * 0.5f);
	f->pos.y = ocean_ground(f->pos.x, f->pos.z) + hip_height(f);
	mermaid_teleport(f, f->pos, f->yaw);
	S->witch.hidden = true;
	S->witchHome = v3sub(P_WITCH, v3(0, 6, 0));
	mermaid_teleport(&S->witch, S->witchHome, PI_F);
}

static void next(Story* S) { S->beat++; S->bt = 0; hush(S); }

// orbit/track helpers for the camera
static void shot(Story* S, V3 eye, V3 target, float fov)
{
	float gy = ocean_ground(eye.x, eye.z) + 0.6f;
	if (eye.y < gy) eye.y = gy;
	S->camEye = eye;
	S->camTarget = target;
	S->fov = fov;
}

static V3 mid(V3 a, V3 b) { return v3mul(v3add(a, b), 0.5f); }

#define LINE_OVER (!S->lineWait)

// Every beat: returns when it's time for the next one.
static void opening(Game* g, const Input* in, float dt)
{
	Story* S = &g->story;
	Mermaid* h = &g->twins[g->sel];
	Mermaid* f = &S->friendM;
	Mermaid* w = &S->witch;
	const char* hero = g->looks[g->sel].name[0] ? g->looks[g->sel].name : "Coral";
	float t = S->bt;
	bool enter = t == 0;
	S->bt += dt;
	V3 fOff = v3(0, 0, 1.0f); // Marigold walks at her side

	switch (S->beat) {
	case 0: { // the island from the sky, golden afternoon
		if (enter) { S->title = "TAIL TWINS"; S->subtitle = "Chapter 1:  The Storm"; }
		S->fade = 1 - ease(t / 2.0f);
		S->titleA = ease((t - 1.0f) / 1.0f) * (1 - ease((t - 5.5f) / 1.0f));
		float a = 2.4f + t * 0.06f;
		V3 c = v3add(P_ISLE_C, v3(0, 6, 0));
		shot(S, v3add(c, v3(sinf(a) * 62, 30 - t * 1.2f, cosf(a) * 62)), c, 46);
		if (t > 7.0f) next(S);
	} break;
	case 1: { // skimming the waves toward the castle
		float u = t / 6.0f;
		V3 e = v3(P_ISLE_C.x + 6, OCEAN_SURFACE + 1.0f + u * 1.5f, P_ISLE_C.z + 70 - u * 18);
		shot(S, e, v3add(P_CASTLE, v3(0, 4, 0)), 44);
		if (t > 6.0f) next(S);
	} break;
	case 2: { // tracking shot: the princesses strolling along the castle walk
		V3 tgtF = v3add(P_PATH_B, fOff);
		walk(h, P_PATH_B, 1.15f, dt);
		walk(f, tgtF, 1.15f, dt);
		V3 m = mid(h->pos, f->pos);
		shot(S, v3add(m, v3(-1.2f + t * 0.05f, 0.5f, 4.2f)), v3add(m, v3(0.4f, 0.35f, 0)), 42);
		if (enter) say(S, FRIEND_NAME, C_FRIEND, "What a perfect day for a stroll, %s!", hero);
		if (S->bt > 1.0f && LINE_OVER && !S->speaker) {}
		if (LINE_OVER && S->bt > 2.5f) { next(S); }
	} break;
	case 3: { // close two-shot, still walking
		walk(h, P_PATH_B, 1.15f, dt);
		walk(f, v3add(P_PATH_B, fOff), 1.15f, dt);
		V3 m = mid(face(h), face(f));
		shot(S, v3add(m, v3(2.4f, 0.1f, 1.6f)), v3add(m, v3(0, -0.05f, 0)), 34);
		if (enter) say(S, hero, C_HERO, "Not a cloud in the sky. The sea is like glass!");
		if (LINE_OVER) next(S);
	} break;
	case 4: { // peripheral: low behind them, the castle towering ahead
		walk(h, P_PATH_B, 1.15f, dt);
		walk(f, v3add(P_PATH_B, fOff), 1.15f, dt);
		V3 m = mid(h->pos, f->pos);
		shot(S, v3add(m, v3(-3.2f - t * 0.2f, -0.6f, 1.8f)), v3add(P_CASTLE, v3(0, 2, 0)), 52);
		if (enter) say(S, FRIEND_NAME, C_FRIEND, "Race you to the overlook? Loser polishes the crowns!");
		if (LINE_OVER && t > 2) next(S);
	} break;
	case 5: { // linger: the castle, a slow push in (meanwhile they reach the beach)
		if (enter) { stand(h, P_BEACH_A, 0); stand(f, P_BEACH_FA, 0); mermaid_teleport(h, h->pos, h->yaw); mermaid_teleport(f, f->pos, f->yaw); }
		float u = t / 5.5f;
		V3 c = v3add(P_CASTLE, v3(0, 2.5f, 0));
		shot(S, v3add(c, v3(-14 + u * 3, 3 - u * 1.5f, 26 - u * 6)), c, 40 - u * 6);
		if (t > 5.5f) next(S);
	} break;
	case 6: { // they arrive at the overlook; the sea below
		bool a1 = walk(h, P_OVER_H, 1.0f, dt), a2 = walk(f, P_OVER_F, 1.0f, dt);
		if (a1) turn_to(h, P_WITCH, dt);
		if (a2) turn_to(f, P_WITCH, dt);
		V3 m = mid(h->pos, f->pos);
		shot(S, v3add(m, rel(-1.0f, 1.6f, -5.0f)), v3add(m, rel(0.4f, -0.2f, 6.0f)), 50);
		if (enter) say(S, FRIEND_NAME, C_FRIEND, "Ha! I win. Look at that view...");
		if (LINE_OVER && t > 3.0f) next(S);
	} break;
	case 7: { // the sky turns
		walk(h, P_OVER_H, 1.6f, dt); walk(f, P_OVER_F, 1.6f, dt);
		turn_to(h, P_WITCH, dt); turn_to(f, P_WITCH, dt);
		g_storm = fminf(0.45f, g_storm + dt * 0.12f);
		S->rain = 0;
		V3 m = mid(face(h), face(f));
		shot(S, v3add(m, rel(0.8f, 0.0f, 2.6f)), v3add(m, rel(0, -0.05f, 0)), 36);
		if (enter) say(S, hero, C_HERO, "...Is it just me, or did it get cold all of a sudden?");
		if (LINE_OVER) next(S);
	} break;
	case 8: { // the sea boils; something rises
		g_storm = fminf(0.6f, g_storm + dt * 0.1f);
		float u = ease((t - 1.0f) / 2.5f);
		if (enter) {
			w->hidden = false;
			mermaid_teleport(w, v3sub(P_WITCH, v3(0, 5, 0)), PI_F);
			S->splashT = 1.6f; S->splashAt = v3(P_WITCH.x, OCEAN_SURFACE, P_WITCH.z);
		}
		S->witchHome = v3lerp3(v3sub(P_WITCH, v3(0, 5, 0)), P_WITCH, u);
		S->witchGlow = u;
		S->shake = 0.04f * (1 - u);
		if (t > 1.0f && (int)(t * 10) % 3 == 0) world_bubbles(g, v3(P_WITCH.x, OCEAN_SURFACE - 0.5f, P_WITCH.z), 2, 2.0f);
		shot(S, v3add(v3(P_WITCH.x, OCEAN_SURFACE + 0.5f, P_WITCH.z), rel(-3, 0, -6)), v3add(P_WITCH, v3(0, -1.5f + u * 1.5f, 0)), 40);
		if (t > 2.2f && !S->speaker && !S->line[0] && t < 2.4f) say(S, WITCH_NAME, C_WITCH, "Ahahaha! Well, well, WELL. Two little princesses, all alone!");
		if (t > 2.4f && LINE_OVER) next(S);
	} break;
	case 9: { // the princesses, startled
		pose(h, POSE_SHIELD, dt); pose(f, POSE_HUG, dt);
		turn_to(h, w->pos, dt); turn_to(f, w->pos, dt);
		V3 m = mid(face(h), face(f));
		shot(S, v3add(m, rel(-0.6f, 0.1f, 2.4f)), m, 38);
		if (enter) say(S, hero, C_HERO, "Who... who are you?!");
		if (LINE_OVER) next(S);
	} break;
	case 10: { // low hero shot of the witch
		pose(h, POSE_NONE, dt); pose(f, POSE_HUG, dt);
		pose(w, POSE_RAISE, dt);
		V3 wf = face(w);
		shot(S, v3add(wf, rel(-1.4f, -1.6f, -2.6f)), v3add(wf, rel(0, 0.2f, 0)), 44);
		if (enter) say(S, WITCH_NAME, C_WITCH, "I am Morwenna! Terror of the Tides! Queen of the Deep!");
		if (LINE_OVER) next(S);
	} break;
	case 11: {
		pose(w, POSE_HIPS, dt);
		V3 wf = face(w);
		shot(S, v3add(wf, rel(1.2f, -0.2f, -2.0f)), wf, 34);
		if (enter) say(S, WITCH_NAME, C_WITCH, "...And part-time fortune teller. Weekends only.");
		if (LINE_OVER) next(S);
	} break;
	case 12: { // the cages slam down
		pose(w, POSE_CAST, dt);
		if (enter) say(S, WITCH_NAME, C_WITCH, "And I'll be helping myself to your magic, thank you!");
		if (t > 0.6f) { S->cage[0] = fminf(1, S->cage[0] + dt * 2.5f); S->cage[1] = fminf(1, S->cage[1] + dt * 2.5f); }
		if (S->cage[0] > 0.95f && S->shake < 0.01f && t < 1.3f) { S->shake = 0.08f; spark(S, h->pos, HEXC(0xC890FF), 8, 1.4f, &g->rng); spark(S, f->pos, HEXC(0xC890FF), 8, 1.4f, &g->rng); }
		V3 m = mid(h->pos, f->pos);
		shot(S, v3add(m, rel(-4.0f, 1.8f, -3.2f)), v3add(m, rel(0, 0.6f, 0)), 46);
		if (LINE_OVER && t > 2.0f) next(S);
	} break;
	case 13: { // inside the cages
		pose(h, POSE_BARS, dt); pose(f, POSE_BARS, dt);
		V3 m = mid(face(h), face(f));
		shot(S, v3add(m, rel(0.4f, 0.0f, 2.3f)), m, 40);
		if (enter) say(S, FRIEND_NAME, C_FRIEND, "Let us out, you overgrown sea slug!");
		if (LINE_OVER) next(S);
	} break;
	case 14: {
		pose(w, POSE_HIPS, dt);
		V3 wf = face(w);
		shot(S, v3add(wf, rel(-0.9f, 0.1f, -1.9f)), wf, 32);
		if (enter) say(S, WITCH_NAME, C_WITCH, "Hmm, let me think about it... Mmm... no.");
		if (LINE_OVER) next(S);
	} break;
	case 15: { // the heroine's magic breaks her friend's cage
		pose(h, POSE_CAST, dt); pose(f, POSE_BARS, dt);
		turn_to(h, f->pos, dt);
		S->heroGlow = fminf(1, S->heroGlow + dt * 1.5f);
		if (t > 1.2f && t < 2.4f) { S->beamT = 1; S->beamA = hands(h); S->beamB = chest(f); S->beamCol = HEXC(0xFF8AD0); }
		if (t > 1.8f && S->cage[1] > 0) { S->cage[1] = -1; spark(S, f->pos, HEXC(0xFFB0E0), 14, 1.6f, &g->rng); }
		V3 m = mid(h->pos, f->pos);
		shot(S, v3add(m, rel(-2.6f, 0.9f, 1.8f)), v3add(m, rel(0, 0.5f, 0)), 44);
		if (enter) say(S, hero, C_HERO, "Hold on, %s!", FRIEND_NAME);
		if (LINE_OVER && t > 2.8f) next(S);
	} break;
	case 16: { // ...and the witch notices
		pose(h, POSE_NONE, dt); pose(f, POSE_NONE, dt);
		S->heroGlow = fmaxf(0, S->heroGlow - dt);
		pose(w, POSE_CAST, dt);
		V3 wf = face(w);
		shot(S, v3add(wf, rel(0.8f, -0.3f, -1.6f)), wf, 30);
		if (enter) say(S, WITCH_NAME, C_WITCH, "Ah-ah-ah! Naughty, naughty!");
		if (LINE_OVER) next(S);
	} break;
	case 17: { // she drinks the friend's magic
		pose(w, POSE_CAST, dt); pose(f, POSE_SHIELD, dt);
		turn_to(h, w->pos, dt);
		S->wispT = fminf(1, S->wispT + dt * 0.5f);
		S->friendGlow = 1 - S->wispT;
		S->witchGlow = 1 + S->wispT * 1.2f;
		if (enter) say(S, WITCH_NAME, C_WITCH, "Ooh, that tickles... Ooh, that's LOVELY. Mine now!");
		V3 m = mid(f->pos, w->pos);
		shot(S, v3add(m, rel(-7.5f, 1.5f, -1.0f)), v3add(m, rel(0, 0.6f, 0)), 50);
		if (LINE_OVER && t > 3.0f) next(S);
	} break;
	case 18: {
		S->wispT = fmaxf(0, S->wispT - dt);
		pose(f, POSE_HUG, dt);
		V3 ff = face(f);
		shot(S, v3add(ff, rel(0.3f, 0.05f, 1.2f)), ff, 30);
		if (enter) say(S, FRIEND_NAME, C_FRIEND, "My magic! Give it back!");
		if (LINE_OVER) next(S);
	} break;
	case 19: { // the heroine strikes back: no effect at all
		pose(h, POSE_CAST, dt);
		if (S->cage[0] > 0 && t > 0.8f) { S->cage[0] = -1; spark(S, h->pos, HEXC(0xFFB0E0), 14, 1.6f, &g->rng); }
		S->heroGlow = fminf(1, S->heroGlow + dt * 2);
		if (t > 0.9f && t < 2.6f) { S->beamT = 1; S->beamA = hands(h); S->beamB = chest(w); S->beamCol = HEXC(0xFF6AC0); }
		V3 m = mid(h->pos, w->pos);
		shot(S, v3add(m, rel(6.5f, 2.0f, -2.0f)), v3add(m, rel(0, 0.8f, 0)), 52);
		if (enter) say(S, hero, C_HERO, "Leave her ALONE!");
		if (LINE_OVER && t > 2.8f) next(S);
	} break;
	case 20: {
		pose(h, POSE_NONE, dt);
		S->heroGlow = fmaxf(0, S->heroGlow - dt);
		pose(w, POSE_HIPS, dt);
		V3 wf = face(w);
		shot(S, v3add(wf, rel(-1.0f, 0.15f, -1.7f)), wf, 30);
		if (enter) say(S, WITCH_NAME, C_WITCH, "Was that meant to hurt? Darling, I've had stronger sneezes.");
		if (LINE_OVER) next(S);
	} break;
	case 21: { // she plucks the heroine's magic out and hurls it far out to sea
		pose(w, POSE_CAST, dt); pose(h, POSE_SHIELD, dt);
		if (enter) say(S, WITCH_NAME, C_WITCH, "Yours is far too pink for me. Off it goes!");
		if (t > 1.0f && S->orbT == 0) {
			S->orbT = 0.001f;
			S->orbFrom = chest(h);
			V3 away = v3norm(v3sub(P_WITCH, h->pos));
			away.y = 0;
			away = v3norm(v3add(v3norm(away), v3(0.7f, 0, 0)));
			S->orbTo = v3add(v3(h->pos.x, OCEAN_SURFACE, h->pos.z), v3mul(away, 150));
		}
		if (S->orbT > 0 && S->orbT < 2) S->orbT = fminf(2, S->orbT + dt / 3.2f);
		if (S->orbT >= 1 && S->twinkleT == 0) { S->twinkleT = 1.6f; S->twinkleAt = v3add(S->orbTo, v3(0, 4, 0)); }
		V3 from = v3add(h->pos, v3(0, 2.0f, 0));
		V3 look = S->orbT > 0 ? v3lerp3(from, S->orbTo, ease(fminf(S->orbT, 1))) : chest(h);
		shot(S, v3add(h->pos, rel(-2.0f, 2.5f, -3.5f)), v3add(look, rel(0, 1, 0)), 46);
		if (LINE_OVER && S->twinkleT > 0 && S->twinkleT < 0.6f) next(S);
	} break;
	case 22: { // the storm proper: the typhoon over the sea
		pose(w, POSE_RAISE, dt); pose(h, POSE_NONE, dt);
		g_storm = fminf(1, g_storm + dt * 0.3f);
		S->vortex = fminf(1, S->vortex + dt * 0.35f);
		S->rain = fminf(1, S->rain + dt * 0.4f);
		if (enter) say(S, WITCH_NAME, C_WITCH, "And now for my favourite part... the WEATHER!");
		V3 m = mid(h->pos, f->pos);
		shot(S, v3add(m, rel(-6.0f + t * 0.4f, 1.2f, -16.0f)), v3add(P_WITCH, v3(0, 9 + t * 1.5f, 0)), 66);
		if (LINE_OVER && t > 4.0f) next(S);
	} break;
	case 23: { // faces in the lightning
		static const float CUT = 1.7f;
		int c = (int)(t / CUT);
		if (c == 0) { V3 hf = face(h); shot(S, v3add(hf, rel(0.7f, -0.1f, 1.7f)), v3add(hf, v3(0, -0.06f, 0)), 30); }
		else if (c == 1) { V3 ff = face(f); shot(S, v3add(ff, rel(-0.7f, -0.15f, 1.7f)), v3add(ff, v3(0, -0.06f, 0)), 30); }
		else { V3 wf = face(w); shot(S, v3add(wf, rel(0.5f, -0.7f, -2.0f)), v3add(wf, v3(0, -0.02f, 0)), 32); }
		pose(h, POSE_SHIELD, dt); pose(f, POSE_HUG, dt);
		if (enter) say(S, hero, C_HERO, "%s, stay behind me!", FRIEND_NAME);
		if (t > CUT * 3) next(S);
	} break;
	case 24: { // lightning strikes the heroine and blasts her clean off the island
		if (enter) {
			S->boltT = 0.5f; S->boltA = v3add(P_WITCH, v3(0, 22, 0)); S->boltB = h->pos; S->boltSeed = 77;
			g_flash = 1; S->shake = 0.15f;
			spark(S, h->pos, HEXC(0xFFF4C0), 16, 1.0f, &g->rng);
		}
		float u = clampf((t - 0.3f) / 2.2f, 0, 1);
		V3 start = P_OVER_H;
		start.y += hip_height(h);
		V3 dir = v3sub(ground(62, -20), start);
		dir.y = 0;
		dir = v3norm(dir);
		V3 p = v3add(start, v3mul(dir, u * 70));
		p.y += sinf(u * PI_F * 0.9f) * 46 + u * 8;
		if (t > 0.3f) { h->pos = p; h->walkSpeed = 0; h->lookPitch = -u * 3; pose(h, POSE_VICTORY, dt); }
		if (u >= 1 && S->twinkleT <= 0) { S->twinkleT = 1.4f; S->twinkleAt = h->pos; h->hidden = true; }
		shot(S, v3add(P_OVER_F, rel(1.5f, 1.4f, 8.0f)), v3lerp3(v3add(P_OVER_H, v3(0, 1, 0)), h->pos, fminf(1, u * 2.5f)), 60);
		if (enter) say(S, FRIEND_NAME, C_FRIEND, "%s! NOOO!", hero);
		if (t > 3.6f && LINE_OVER) { h->lookPitch = 0; next(S); }
	} break;
	case 25: { // the witch catches herself
		pose(w, POSE_TALK, dt);
		V3 m = mid(face(f), face(w));
		shot(S, v3add(m, rel(-5.0f, 0.4f, 0.5f)), m, 40);
		if (enter) say(S, WITCH_NAME, C_WITCH, "Right then, sweetie. Down to my lair we go...");
		if (LINE_OVER) next(S);
	} break;
	case 26: {
		V3 wf = face(w);
		shot(S, v3add(wf, rel(0.9f, 0.0f, -1.4f)), wf, 30);
		pose(w, POSE_HIPS, dt);
		if (enter) say(S, WITCH_NAME, C_WITCH, "...Oh. Right. You can't breathe underwater, can you?");
		if (LINE_OVER) next(S);
	} break;
	case 27: { // and so Marigold becomes a mermaid
		pose(w, POSE_CAST, dt);
		if (enter) say(S, WITCH_NAME, C_WITCH, "Well, take THIS before we go under! Hold your breath!");
		if (t > 1.0f && t < 1.9f) { S->beamT = 1; S->beamA = hands(w); S->beamB = chest(f); S->beamCol = HEXC(0xB070FF); }
		if (t > 1.6f && S->sparkleT <= 0 && f->legT > 0.5f) { S->sparkleT = 1.2f; S->sparkleAt = chest(f); spark(S, f->pos, HEXC(0x90FFE0), 20, 1.6f, &g->rng); }
		if (S->sparkleT > 0 && S->sparkleT < 0.9f && f->onLand) {
			f->onLand = false;
			f->legT = 0;
			f->tilt = 0;
		}
		V3 m = mid(f->pos, w->pos);
		shot(S, v3add(m, rel(-6.0f, 1.0f, -1.5f)), v3add(m, rel(0, 0.6f, 0)), 48);
		if (LINE_OVER && t > 3.0f) next(S);
	} break;
	case 28: { // into the deep they go
		V3 down = v3(P_WITCH.x, OCEAN_SURFACE - 6, P_WITCH.z);
		float u = ease((t - 1.0f) / 2.0f);
		S->witchHome = v3lerp3(P_WITCH, down, u);
		if (t > 1.6f && S->splashT <= 0) { S->splashT = 1.6f; S->splashAt = v3(P_WITCH.x, OCEAN_SURFACE, P_WITCH.z); }
		V3 c = v3(P_WITCH.x, OCEAN_SURFACE + 1, P_WITCH.z);
		shot(S, v3add(c, rel(-9, 4, -12)), c, 48);
		if (enter) say(S, FRIEND_NAME, C_FRIEND, "Wait, I've got a TAIL?! Put me DOWN!");
		if (t > 3.0f) { w->hidden = true; f->hidden = true; }
		if (LINE_OVER && t > 4.5f) next(S);
	} break;
	case 29: { // the storm drifts away over an empty sea
		S->vortex = fmaxf(0, S->vortex - dt * 0.25f);
		g_storm = fmaxf(0.2f, g_storm - dt * 0.15f);
		S->rain = fmaxf(0, S->rain - dt * 0.3f);
		float a = 1.2f + t * 0.05f;
		V3 c = v3add(P_ISLE_C, v3(0, 5, 0));
		shot(S, v3add(c, v3(sinf(a) * 70, 22, cosf(a) * 70)), c, 46);
		S->fade = ease((t - 3.5f) / 1.5f);
		if (t > 3.5f && !S->title) { S->title = ""; S->subtitle = "Far, far across the sea..."; }
		S->titleA = ease((t - 4.0f) / 0.8f);
		if (t > 6.5f) {
			// Coralbloom Atoll
			g_storm = 0; S->vortex = 0; S->rain = 0;
			h->hidden = false;
			float yaw;
			V3 sp = story_stranded_spot(&yaw);
			stand(h, sp, yaw);
			h->pos.y += 30;
			mermaid_teleport(h, h->pos, yaw);
			pose(h, POSE_NONE, 1);
			next(S);
		}
	} break;
	case 30: { // she drops out of the sky onto Coralbloom
		float yaw;
		V3 sp = story_stranded_spot(&yaw);
		S->fade = 1 - ease(t / 1.0f);
		S->titleA = 1 - ease(t / 0.8f);
		float u = clampf((t - 0.6f) / 1.1f, 0, 1);
		V3 top = v3add(sp, v3(0, 30 + hip_height(h), 0)), land = v3add(sp, v3(0, hip_height(h), 0));
		h->pos = v3lerp3(top, land, u * u);
		h->yaw = yaw;
		if (u >= 1 && S->splashT <= 0 && t < 2.0f) { S->splashT = 1.0f; S->splashAt = sp; S->shake = 0.12f; spark(S, sp, HEXC(0xF4E6C0), 16, 2.0f, &g->rng); }
		for (int k = 0; k < FOLK_COUNT; k++) turn_to(&S->folk[k], sp, dt);
		shot(S, v3add(sp, v3(-4.5f, 1.2f, 4.5f)), v3add(sp, v3(0, 1.0f + (1 - u) * 6, 0)), 50);
		if (t > 2.4f && !S->line[0] && t < 2.5f) say(S, hero, C_HERO, "Ow, ow, ow... Where... am I?");
		if (t > 2.5f && LINE_OVER) next(S);
	} break;
	case 31: {
		Mermaid* c = &S->folk[0];
		pose(c, POSE_TALK, dt);
		V3 m = mid(face(c), face(h));
		shot(S, v3add(m, v3(3.2f, 0.4f, 1.2f)), m, 42);
		if (enter) say(S, FOLK_NAMES[0], C_FOLK, "Oh my stars! She fell right out of the sky!");
		if (LINE_OVER) next(S);
	} break;
	case 32: {
		Mermaid* c = &S->folk[0];
		pose(c, POSE_TALK, dt);
		V3 cf = face(c);
		shot(S, v3add(cf, v3(-1.2f, 0.1f, 1.8f)), cf, 34);
		if (enter) say(S, FOLK_NAMES[0], C_FOLK, "You're on Coralbloom Atoll, dear. Come, talk to us.");
		if (LINE_OVER) {
			pose(c, POSE_NONE, 1);
			S->active = false;
			S->camOn = false;
			S->letterbox = 0;
			S->fade = 0;
			S->title = NULL;
			S->chapter = CH_STRANDED;
			story_save(g);
			snprintf(g->toast, sizeof g->toast, "Talk to the island folk (A)");
			g->toastT = 4;
			g->camInit = false;
			g->ocYaw = h->yaw;
		}
	} break;
	}
}

// ------------------------------------------------------------------ talking to the folk

static int folk_lines(Game* g, int who, int idx, const char** speaker, Col* col, char* out, size_t n)
{
	Story* S = &g->story;
	const char* hero = g->looks[g->sel].name[0] ? g->looks[g->sel].name : "Coral";
	bool first = !(S->talked & (1u << who));
	*speaker = FOLK_NAMES[who];
	*col = who == 4 ? C_FIN : C_FOLK;
	switch (who) {
	case 0: { // the quest
		static const char* const L[] = {
			"You poor thing. We saw the witch's storm over the castle.",
			"Morwenna has taken your friend down into the deep.",
			"And you can't swim after her. Not without your magic.",
			"But listen: in the grotto beneath the reef lives the Clam.",
			"He's ancient, and grumpy, and very, very wise.",
			"If anyone can help you, it's him. We'll take you there!",
		};
		static const char* const AGAIN[] = { "The grotto is beneath the reef. Be brave, dear!", "(Chapter 2 swims in with the next build!)" };
		if (S->chapter >= CH_QUEST) { if (idx >= 2) return 0; snprintf(out, n, "%s", AGAIN[idx]); return 1; }
		if (idx >= 6) return 0;
		snprintf(out, n, "%s", L[idx]);
		return 1;
	}
	case 1: {
		static const char* const L[] = { "Did you SEE that lightning? My hood is still frizzy!", "Your friend is in good hands. Well. In hands. Tentacles?" };
		if (idx >= 2) return 0;
		snprintf(out, n, "%s", L[first ? idx : 1 - idx]);
		return 1;
	}
	case 2: {
		static const char* const L[] = { "The Clam? He hasn't spoken to anyone in years.", "Well, except to complain about sand. Constantly." };
		if (idx >= 2) return 0;
		snprintf(out, n, "%s", L[idx]);
		return 1;
	}
	case 3: {
		static const char* const L[] = { "On land we wear our tail-dresses. Very fashionable.", "In the water? Oh, you'll see, %s. You'll see!" };
		if (idx >= 2) return 0;
		snprintf(out, n, L[idx], hero);
		return 1;
	}
	case 4: { // Finnegan: storms, stats and tips
		static const char* const TIPS[] = {
			"Tip: hold Y to dash. Cardio is king!",
			"Tip: the C-Stick, or L and R, spin the camera round.",
			"Tip: underwater, A swims up and B dives down.",
			"Tip: pearls sparkle. Follow the sparkle!",
			"Tip: X takes you home to the studio. Rest days matter!",
			"Tip: push the stick back and you'll turn to face me. Nice.",
		};
		const int NT = sizeof TIPS / sizeof TIPS[0];
		if (first) {
			static const char* const L[] = { "Whoa, did you see that over there on that island?", "That storm was CRAZY.", "Name's Finnegan. Keeper of stats, lifter of rocks." };
			if (idx >= 3) return 0;
			snprintf(out, n, "%s", L[idx]);
			return 1;
		}
		if (idx == 0) { snprintf(out, n, "You've found %d of %d pearls! %s", g->ocean.pearls, g->ocean.total, g->ocean.pearls ? "Gains!" : "Let's GO!"); return 1; }
		if (idx == 1) { snprintf(out, n, "%s", TIPS[S->finTip % NT]); return 1; }
		if (idx == 2) S->finTip = (uint8_t)((S->finTip + 1) % NT);
		return 0;
	}
	}
	return 0;
}

static bool talk_line(Game* g)
{
	Story* S = &g->story;
	const char* who;
	Col c;
	char buf[200];
	if (!folk_lines(g, S->talkWho, S->talkLine, &who, &c, buf, sizeof buf)) return false;
	say(S, who, c, "%s", buf);
	return true;
}

static void talk_end(Game* g)
{
	Story* S = &g->story;
	int who = S->talkWho;
	S->talked |= (uint8_t)(1u << who);
	if (who == 0 && S->chapter == CH_STRANDED) {
		S->chapter = CH_QUEST;
		snprintf(g->toast, sizeof g->toast, "Chapter 2 is coming next build!");
		g->toastT = 4;
	}
	if (who == 4) S->finTip = (uint8_t)(S->finTip + 1);
	story_save(g);
	S->talkWho = -1;
	S->camOn = false;
	S->letterbox = 0;
	hush(S);
	pose(&S->folk[who], POSE_NONE, 1);
	g->camInit = false;
}

// ------------------------------------------------------------------ per frame

void story_update_cast(Game* g, float dt)
{
	Story* S = &g->story;
	if (!S->castInit) return;
	// the folk: idle, glance at the heroine, Finnegan strikes poses
	Mermaid* h = &g->twins[g->sel];
	bool home = h->onLand && v3dist(h->pos, ground(64, -24)) < 40;
	for (int k = 0; k < FOLK_COUNT; k++) {
		Mermaid* m = &S->folk[k];
		bool talking = S->talkWho == k && S->line[0];
		if (home && !S->active) turn_to(m, h->pos, dt * 0.5f);
		if (talking) pose(m, POSE_TALK, dt);
		else if (k == 4) {
			// Finnegan can't help himself
			S->folkPoseT[k] -= dt;
			if (S->folkPoseT[k] < -3.0f) S->folkPoseT[k] = 2.0f + hash1((int)(g->time * 3), k) * 2.5f;
			static const int P[3] = { POSE_FLEX, POSE_ONEFLEX, POSE_VICTORY };
			int p = P[(int)(g->time / 7.0f) % 3];
			pose(m, S->folkPoseT[k] > 0 ? p : POSE_HIPS, dt);
		} else if (!(S->active && S->beat >= 30)) pose(m, POSE_NONE, dt);
		m->pos.y = ocean_ground(m->pos.x, m->pos.z) + hip_height(m);
		// far away they keep still; a little way off they move at half rate
		float cd = v3dist(g->camEye, m->pos);
		if (!S->active && cd > 40) continue;
		if (cd > 14 && ((g->frame + k) & 1)) continue;
		mermaid_update(m, 0, 0, 0, true, m->pos, cd > 14 ? dt * 2 : dt, g->time, 0);
	}
	// sparks and timers
	for (int i = 0; i < MAX_SPARKS; i++) {
		Spark* s = &S->sparks[i];
		if (s->life <= 0) continue;
		s->t += dt;
		s->p.y += s->vy * dt;
		if (s->t > s->life) s->life = 0;
	}
	if (S->beamT > 0) S->beamT -= dt * 3;
	if (S->twinkleT > 0) S->twinkleT -= dt;
	if (S->boltT > 0) S->boltT -= dt;
	if (S->splashT > 0) S->splashT -= dt;
	if (S->sparkleT > 0) S->sparkleT -= dt;
	g_flash = fmaxf(0, g_flash - dt * 3.0f);
	S->shake *= expf(-5 * dt);
	if (S->cage[0] < 0) S->cage[0] = fminf(0, S->cage[0] + dt * 1.5f);
	if (S->cage[1] < 0) S->cage[1] = fminf(0, S->cage[1] + dt * 1.5f);
	// lightning flickers through the storm
	if (S->vortex > 0.3f && S->boltT <= 0 && rng_float(&g->rng) < dt * 0.5f * S->vortex) {
		S->boltT = 0.35f;
		S->boltSeed = rng_next(&g->rng);
		float a = rng_float(&g->rng) * TAU_F;
		S->boltA = v3add(P_WITCH, v3(cosf(a) * 14, 24, sinf(a) * 14));
		S->boltB = v3(P_WITCH.x + cosf(a + 1) * 20, OCEAN_SURFACE, P_WITCH.z + sinf(a + 1) * 20);
		g_flash = fmaxf(g_flash, 0.7f);
	}
}

bool story_update(Game* g, const void* input, float dt)
{
	const Input* in = input;
	Story* S = &g->story;
	Mermaid* h = &g->twins[g->sel];
	if (S->active) {
		if (in->down & BTN_START) {
			// skip: jump to the end of the opening
			S->beat = 32;
			S->bt = 0.01f;
			g_storm = 0; S->vortex = 0; S->rain = 0; g_flash = 0;
			S->cage[0] = S->cage[1] = 0;
			S->witch.hidden = true; S->friendM.hidden = true; h->hidden = false;
			float yaw;
			V3 sp = story_stranded_spot(&yaw);
			stand(h, sp, yaw);
			mermaid_teleport(h, h->pos, yaw);
			h->lookPitch = 0;
			S->title = NULL;
			S->fade = 0;
			hush(S);
			S->lineWait = false;
			S->active = false;
			S->camOn = false;
			S->letterbox = 0;
			S->chapter = CH_STRANDED;
			story_save(g);
			snprintf(g->toast, sizeof g->toast, "Talk to the island folk (A)");
			g->toastT = 4;
			g->camInit = false;
			g->ocYaw = h->yaw;
		} else {
			dialogue_update(S, in, dt, true);
			opening(g, in, dt);
		}
		// the cast acts
		h->onLand = h->legT > 0.5f;
		mermaid_update(h, 0, 0, 0, true, h->pos, dt, g->time, 0);
		Mermaid* f = &S->friendM;
		if (f->onLand) {
			mermaid_update(f, 0, 0, 0, true, f->pos, dt, g->time, 0);
		} else {
			V3 at = v3add(S->witchHome, rel(1.3f, -0.5f, -0.6f));
			f->faceYaw = yaw_to(f->pos, S->witch.pos);
			f->vel = v3(0, 0, 0);
			f->pos = v3lerp3(f->pos, at, 1 - expf(-2.2f * dt));
			mermaid_update(f, 0, 0, 0, false, f->pos, dt, g->time, 0.3f);
		}
		Mermaid* w = &S->witch;
		w->faceYaw = w->hidden ? PI_F : yaw_to(S->witchHome, h->hidden ? f->pos : h->pos);
		mermaid_update(w, 0, 0, 0, false, v3add(S->witchHome, v3(0, 0.15f * fsin(g->time * 1.3f), 0)), dt, g->time, 0.5f + 0.5f * S->vortex);
		story_update_cast(g, dt);
		if (S->title && S->titleA <= 0 && S->beat != 0 && S->beat != 29 && S->beat != 30) S->title = NULL;
		return true;
	}
	if (S->talkWho >= 0) {
		dialogue_update(S, in, dt, false);
		if (!S->lineWait) {
			S->talkLine++;
			if (!talk_line(g)) talk_end(g);
		}
		Mermaid* m = &S->folk[S->talkWho >= 0 ? S->talkWho : 0];
		if (S->talkWho >= 0) {
			// a gentle two-shot over the heroine's shoulder
			turn_to(h, m->pos, dt);
			V3 a = face(h), b = face(m);
			V3 d = v3sub(b, a); d.y = 0;
			d = v3len(d) > 0.01f ? v3norm(d) : v3(0, 0, 1);
			V3 side = v3(d.z, 0, -d.x);
			S->camEye = v3add(v3madd(v3madd(a, d, -2.3f), side, 1.6f), v3(0, 0.35f, 0));
			S->camTarget = v3lerp3(a, b, 0.7f);
			S->fov = 40;
			S->letterbox = fminf(1, S->letterbox + dt * 4);
		}
		h->walkSpeed *= expf(-8 * dt);
		mermaid_update(h, 0, 0, 0, true, h->pos, dt, g->time, 0);
		story_update_cast(g, dt);
		return true;
	}
	// free to roam: is anyone close enough to chat?
	S->nearFolk = -1;
	if (S->castInit && h->onLand) {
		float best = 2.6f;
		for (int k = 0; k < FOLK_COUNT; k++) {
			float d = v3dist(h->pos, S->folk[k].pos);
			if (d < best) { best = d; S->nearFolk = k; }
		}
	}
	if (S->nearFolk >= 0 && (in->down & BTN_A)) {
		S->talkWho = S->nearFolk;
		S->talkLine = 0;
		S->camOn = true;
		if (!talk_line(g)) talk_end(g);
		return true;
	}
	return false;
}

// ------------------------------------------------------------------ drawing

static void ribbon(Frame3D* f, int mat, V3 a, V3 b, float w, Col ca, Col cb)
{
	V3 d = v3sub(b, a), e = v3sub(f->cam.eye, a);
	V3 s = v3cross(d, e);
	float l = v3len(s);
	if (l < 1e-6f) return;
	s = v3mul(s, w * 0.5f / l);
	r3_quad(f, mat, vtx(v3sub(a, s), 0, 0, ca), vtx(v3add(a, s), 0, 0, ca), vtx(v3add(b, s), 0, 0, cb), vtx(v3sub(b, s), 0, 0, cb));
}

static void draw_cage(Frame3D* f, int mat, V3 at, float k)
{
	float drop = k >= 0 ? (1 - k) * 6 : 0;
	float alpha = k >= 0 ? 1 : 1 + k; // dissolving
	if (alpha <= 0.02f || k == 0) return;
	enum { BARS = 10 };
	const float R = 0.62f, H = 2.1f;
	V3 base = v3add(at, v3(0, drop - 0.05f, 0));
	Col c = col_alpha(HEXC(0xE8C860), alpha);
	for (int i = 0; i < BARS; i++) {
		float a = TAU_F * i / BARS;
		V3 p[2] = { v3add(base, v3(cosf(a) * R, 0, sinf(a) * R)), v3add(base, v3(cosf(a) * R * 0.85f, H, sinf(a) * R * 0.85f)) };
		float r[2] = { 0.03f, 0.028f };
		r3_tube(f, mat, p, r, 2, v3(0, 1, 0), 4, c, FINISH_METAL);
	}
	for (int ring = 0; ring < 2; ring++) {
		V3 p[BARS + 1];
		float r[BARS + 1];
		float rr = ring ? R * 0.85f : R, y = ring ? H : 0.02f;
		for (int i = 0; i <= BARS; i++) { float a = TAU_F * i / BARS; p[i] = v3add(base, v3(cosf(a) * rr, y, sinf(a) * rr)); r[i] = 0.045f; }
		r3_tube(f, mat, p, r, BARS + 1, v3(0, 1, 0), 4, c, FINISH_METAL);
	}
	// an onion dome on top
	V3 top[3] = { v3add(base, v3(0, H, 0)), v3add(base, v3(0, H + 0.35f, 0)), v3add(base, v3(0, H + 0.6f, 0)) };
	float tr[3] = { R * 0.82f, R * 0.4f, 0.03f };
	r3_tube(f, mat, top, tr, 3, v3(0, 0, 1), 8, c, FINISH_METAL);
}

static void draw_bolt(Frame3D* f, int mat, V3 a, V3 b, uint32_t seed, float k)
{
	enum { N = 10 };
	V3 p[N + 1];
	uint32_t s = seed ? seed : 1;
	for (int i = 0; i <= N; i++) {
		float u = (float)i / N;
		p[i] = v3lerp3(a, b, u);
		if (i > 0 && i < N) p[i] = v3add(p[i], v3((rng_float(&s) - 0.5f) * 3.0f, (rng_float(&s) - 0.5f) * 1.0f, (rng_float(&s) - 0.5f) * 3.0f));
	}
	Col core = col_alpha(HEXC(0xFFFFFF), k), glow = col_alpha(HEXC(0xC8A8FF), k * 0.5f);
	for (int i = 0; i < N; i++) {
		ribbon(f, mat, p[i], p[i + 1], 0.9f, glow, glow);
		ribbon(f, mat, p[i], p[i + 1], 0.22f, core, core);
	}
}

static void draw_tentacles(Frame3D* f, const Mermaid* w, float t)
{
	int mat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	for (int k = 0; k < 6; k++) {
		float a = TAU_F * k / 6 + 0.3f;
		V3 out = v3add(v3mul(w->body.x, cosf(a)), v3mul(w->body.z, sinf(a)));
		V3 p[6];
		float r[6];
		for (int i = 0; i < 6; i++) {
			float u = i / 5.0f;
			float curl = fsin(t * 1.6f + k * 1.1f + u * 3) * 0.25f * u;
			p[i] = v3add(w->pos, v3add(v3mul(out, 0.16f + u * 0.75f + curl), v3mul(w->body.y, -0.05f - u * 0.9f + u * u * 0.5f + 0.2f * fsin(t * 1.3f + k + u * 4) * u)));
			r[i] = 0.085f * (1 - u) + 0.012f;
		}
		r3_tube(f, mat, p, r, 6, w->body.y, 5, k & 1 ? HEXC(0x4A1C66) : HEXC(0x3A145A), FINISH_GLOSS);
	}
}

void story_draw(Game* g, Frame3D* f)
{
	Story* S = &g->story;
	if (!S->castInit) return;
	Mermaid* h = &g->twins[g->sel];
	V3 cam = f->cam.eye;
	// the folk, when the camera is anywhere near Coralbloom
	for (int k = 0; k < FOLK_COUNT; k++)
		if (v3dist(cam, S->folk[k].pos) < 45) mermaid_draw(&S->folk[k], f);
	if (S->active) {
		mermaid_draw(&S->friendM, f);
		if (!S->witch.hidden) {
			mermaid_draw(&S->witch, f);
			draw_tentacles(f, &S->witch, g->time);
		}
	}
	int metal = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_OPAQUE, 0);
	int glow = r3_mat(f, TEX_GLOW, MODE_MODULATE, PASS_BLEND, 0);
	int flat = r3_mat(f, TEX_WHITE, MODE_MODULATE, PASS_BLEND, 0);
	if (S->active) {
		draw_cage(f, metal, v3(h->pos.x, ocean_ground(h->pos.x, h->pos.z), h->pos.z), S->cage[0]);
		draw_cage(f, metal, v3(S->friendM.pos.x, ocean_ground(S->friendM.pos.x, S->friendM.pos.z), S->friendM.pos.z), S->cage[1]);
	}
	// auras
	float pulse = 0.85f + 0.15f * fsin(g->time * 6);
	if (S->heroGlow > 0.01f && !h->hidden) r3_billboard(f, glow, chest(h), 1.1f * pulse, col_alpha(HEXC(0xFF7AC8), 0.55f * S->heroGlow));
	if (S->friendGlow > 0.01f && S->active) r3_billboard(f, glow, chest(&S->friendM), 0.9f * pulse, col_alpha(HEXC(0xFFC040), 0.5f * S->friendGlow));
	if (S->active && !S->witch.hidden && S->witchGlow > 0.01f) {
		V3 behind = v3madd(chest(&S->witch), S->witch.body.z, -0.5f);
		r3_billboard(f, glow, behind, 1.4f * S->witchGlow * pulse, col_alpha(HEXC(0x9A50FF), 0.22f));
		if (S->witchGlow > 1.05f) r3_billboard(f, glow, behind, 1.0f * S->witchGlow, col_alpha(HEXC(0xFFC040), 0.2f * (S->witchGlow - 1)));
		// glowing eyes
		V3 wf = face(&S->witch);
		for (int s = -1; s <= 1; s += 2) r3_billboard(f, glow, v3add(v3madd(wf, S->witch.head.x, 0.035f * s), v3mul(S->witch.head.z, 0.1f)), 0.028f, HEXC(0x7CFFE8));
	}
	// a beam of magic
	if (S->beamT > 0) {
		float k = clampf(S->beamT, 0, 1);
		ribbon(f, flat, S->beamA, S->beamB, 0.35f, col_alpha(S->beamCol, 0.35f * k), col_alpha(S->beamCol, 0.35f * k));
		ribbon(f, flat, S->beamA, S->beamB, 0.1f, col_alpha(HEXC(0xFFFFFF), 0.9f * k), col_alpha(HEXC(0xFFFFFF), 0.9f * k));
		r3_billboard(f, glow, S->beamA, 0.5f, col_alpha(S->beamCol, k));
		r3_billboard(f, glow, S->beamB, 0.8f * pulse, col_alpha(S->beamCol, k));
	}
	// Marigold's magic streams across to the witch
	if (S->wispT > 0.01f && S->active) {
		V3 a = chest(&S->friendM), b = chest(&S->witch);
		for (int i = 0; i < 14; i++) {
			float u = fmodf(g->time * 0.8f + i / 14.0f, 1.0f);
			V3 p = v3lerp3(a, b, u);
			p.y += sinf(u * PI_F) * 1.2f + 0.15f * fsin(g->time * 5 + i);
			r3_billboard(f, glow, p, 0.25f, col_alpha(HEXC(0xFFC850), 0.8f * S->wispT * sinf(u * PI_F)));
		}
	}
	// the heroine's magic, hurled out to sea
	if (S->orbT > 0 && S->orbT < 1) {
		float u = ease(S->orbT);
		V3 p = v3lerp3(S->orbFrom, S->orbTo, u);
		p.y += sinf(u * PI_F) * 20;
		float sz = 0.5f + v3dist(p, cam) * 0.02f;
		r3_billboard(f, glow, p, sz * 1.6f, col_alpha(HEXC(0xFF7AC8), 0.6f));
		r3_billboard(f, glow, p, sz * 0.6f, HEXC(0xFFFFFF));
	}
	// the classic twinkle on the horizon
	if (S->twinkleT > 0) {
		float k = sinf(clampf(S->twinkleT / 1.4f, 0, 1) * PI_F);
		float sz = v3dist(S->twinkleAt, cam) * 0.035f * k;
		V3 r = v3mul(f->cam.right, sz), u = v3mul(f->cam.up, sz);
		Col c = col_alpha(HEXC(0xFFFFFF), k);
		ribbon(f, flat, v3sub(S->twinkleAt, r), v3add(S->twinkleAt, r), sz * 0.12f, c, c);
		ribbon(f, flat, v3sub(S->twinkleAt, u), v3add(S->twinkleAt, u), sz * 0.12f, c, c);
		r3_billboard(f, glow, S->twinkleAt, sz * 0.6f, col_alpha(HEXC(0xFFC8F0), k));
	}
	if (S->boltT > 0) draw_bolt(f, flat, S->boltA, S->boltB, S->boltSeed, clampf(S->boltT * 4, 0, 1));
	// the typhoon: dark cloud arms wheeling overhead around a violet eye
	if (S->vortex > 0.01f) {
		// cloud arms spiralling in to a glowing eye, with pale bands along
		// each arm so the swirl reads even in the gloom
		V3 c = v3add(P_WITCH, v3(0, 26, 0));
		float rot = g->time * 0.45f, k = S->vortex;
		for (int arm = 0; arm < 5; arm++) {
			V3 prev = c;
			for (int i = 0; i < 18; i++) {
				float u = i / 17.0f;
				float a = rot + arm * TAU_F / 5 + u * 4.8f;
				float rad = (2 + u * 40) * (0.4f + 0.6f * k);
				V3 p = v3add(c, v3(cosf(a) * rad, -u * 7 + 1.2f * fsin(a * 2 + g->time), sinf(a) * rad));
				Col cc = col_lerp(HEXC(0x1E1828), HEXC(0x54486A), hash1(arm, i));
				r3_billboard(f, glow, p, (4 + u * 11) * k, col_alpha(cc, 0.8f * k));
				if (i) ribbon(f, flat, prev, p, 0.6f + u * 1.6f, col_alpha(HEXC(0xB8A0E8), 0.25f * k * (1 - u)), col_alpha(HEXC(0xB8A0E8), 0.25f * k * (1 - u)));
				prev = p;
			}
		}
		r3_billboard(f, glow, c, 10 * k, col_alpha(HEXC(0xA060FF), 0.55f * k));
		r3_billboard(f, glow, c, 4 * k, col_alpha(HEXC(0xF0D8FF), 0.7f * k));
	}
	// rain
	if (S->rain > 0.01f) {
		for (int i = 0; i < 90; i++) {
			float x = (hash1(i, 1) - 0.5f) * 16, z = (hash1(i, 2) - 0.5f) * 16;
			float y = fmodf(hash1(i, 3) * 12 - g->time * 14, 12.0f);
			if (y < 0) y += 12;
			V3 a = v3add(cam, v3(x, y - 5, z)), b = v3add(a, v3(0.3f, -0.9f, 0.2f));
			ribbon(f, flat, a, b, 0.025f, col_alpha(HEXC(0xC8D4F0), 0.5f * S->rain), col_alpha(HEXC(0xC8D4F0), 0));
		}
	}
	// splash and dust rings
	if (S->splashT > 0) {
		float k = S->splashT / 1.6f;
		for (int i = 0; i < 14; i++) {
			float a = TAU_F * i / 14;
			float r = (1 - k) * 4 + 0.5f;
			r3_billboard(f, glow, v3add(S->splashAt, v3(cosf(a) * r, 0.3f + (1 - k) * 1.2f * hash1(i, 9), sinf(a) * r)), 0.9f, col_alpha(HEXC(0xF4FAFF), k));
		}
	}
	if (S->sparkleT > 0) r3_billboard(f, glow, S->sparkleAt, 2.5f * sinf(S->sparkleT / 1.2f * PI_F), col_alpha(HEXC(0xB8FFF0), 0.9f));
	for (int i = 0; i < MAX_SPARKS; i++) {
		const Spark* s = &S->sparks[i];
		if (s->life <= 0) continue;
		float k = 1 - s->t / s->life;
		r3_billboard(f, glow, s->p, 0.18f * k + 0.04f, col_alpha(s->c, k));
	}
	// who can she talk to?
	if (!S->active && S->talkWho < 0 && S->nearFolk >= 0) {
		V3 p = v3add(face(&S->folk[S->nearFolk]), v3(0, 0.55f + 0.05f * fsin(g->time * 4), 0));
		r3_billboard(f, glow, p, 0.22f, HEXC(0xFFF4B0));
	}
}

// ------------------------------------------------------------------ the top screen overlay

static void wrap_text(DrawList* dl, float x, float y, float scale, Col c, const char* s, int shown)
{
	// break into lines of at most 46 letters on spaces
	char line[48];
	int n = (int)strlen(s);
	if (shown < n) n = shown;
	int start = 0, row = 0;
	while (start < n && row < 3) {
		int end = start + 46;
		if (end >= n) end = n;
		else {
			int sp = end;
			while (sp > start && s[sp] != ' ') sp--;
			if (sp > start) end = sp;
		}
		int len = end - start;
		memcpy(line, s + start, (size_t)len);
		line[len] = 0;
		dl_text(dl, x, y + row * 15, scale, c, 0, line);
		start = end;
		while (start < n && s[start] == ' ') start++;
		row++;
	}
}

void story_overlay(Game* g, DrawList* dl)
{
	Story* S = &g->story;
	dl_clear(dl);
	float lb = S->letterbox;
	if (lb > 0.01f) {
		float hb = 26 * lb;
		dl_rect_solid(dl, 0, 0, 400, hb, HEXC(0x000000));
		dl_rect_solid(dl, 0, 240 - hb, 400, hb, HEXC(0x000000));
	}
	if (S->fade > 0.01f) dl_rect_solid(dl, 0, 0, 400, 240, col_alpha(S->fadeCol, S->fade));
	if (g_flash > 0.05f && S->active) dl_rect_solid(dl, 0, 0, 400, 240, col_alpha(HEXC(0xF0F0FF), g_flash * 0.35f));
	if (S->title && S->titleA > 0.01f) {
		if (S->title[0]) dl_text(dl, 200, 104, 1.0f, col_alpha(HEXC(0xFFE6F4), S->titleA), TXT_CENTER | TXT_VCENTER, S->title);
		if (S->subtitle) dl_text(dl, 200, S->title[0] ? 138 : 120, 0.55f, col_alpha(HEXC(0xC8F0FF), S->titleA), TXT_CENTER | TXT_VCENTER, S->subtitle);
	}
	if (S->line[0]) {
		int shown = (int)(S->lineT * 38);
		float y0 = 178;
		dl_roundrect(dl, 8, y0, 384, 56, 8, col_alpha(HEXC(0x0A0E22), 0.86f));
		if (S->speaker) dl_text(dl, 18, y0 + 4, 0.48f, S->speakerCol, 0, S->speaker);
		wrap_text(dl, 18, y0 + 20, 0.45f, HEXC(0xF4F2FF), S->line, shown);
		if (S->lineDone && fmodf(g->time, 1.0f) < 0.6f) dl_text(dl, 384, y0 + 44, 0.4f, HEXC(0xFFF4B0), TXT_RIGHT | TXT_VCENTER, G_A);
	}
	if (!S->active && S->talkWho < 0 && S->nearFolk >= 0) {
		char s[48];
		snprintf(s, sizeof s, G_A " Talk to %s", FOLK_NAMES[S->nearFolk]);
		dl_roundrect(dl, 120, 206, 160, 22, 11, col_alpha(HEXC(0x0A0E22), 0.75f));
		dl_text(dl, 200, 217, 0.45f, HEXC(0xFFF4B0), TXT_CENTER | TXT_VCENTER, s);
	}
}

void story_bottom(Game* g, DrawList* dl)
{
	Story* S = &g->story;
	dl_clear(dl);
	dl_rect(dl, 0, 0, 320, 240, HEXC(0x1A1030), HEXC(0x1A1030), HEXC(0x060814), HEXC(0x060814));
	for (int i = 0; i < 24; i++) {
		float x = hash1(i, 4) * 320, y = hash1(i, 5) * 240;
		dl_circle(dl, v2(x, y), 1 + hash1(i, 6) * 1.5f, col_alpha(HEXC(0xFFF4FA), 0.3f + 0.3f * fsin(g->time * 2 + i)), 0, 6);
	}
	dl_text(dl, 160, 96, 0.7f, HEXC(0xFFE6F4), TXT_CENTER | TXT_VCENTER, "Tail Twins");
	dl_text(dl, 160, 122, 0.45f, HEXC(0xC8F0FF), TXT_CENTER | TXT_VCENTER, S->talkWho >= 0 ? FOLK_NAMES[S->talkWho] : "Chapter 1:  The Storm");
	dl_text(dl, 160, 200, 0.4f, HEXC(0xA8A0C8), TXT_CENTER | TXT_VCENTER, G_A " next line");
	if (S->active) dl_text(dl, 160, 220, 0.4f, HEXC(0xA8A0C8), TXT_CENTER | TXT_VCENTER, "START  skip the scene");
}
