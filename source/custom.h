// custom.h - imported character models, made by tools/import_model.py and
// bundled with the game: the heroine (mermaid and princess forms), her friend
// (both forms) and the island folk. Each is skinned to a body, head, arms, a
// tail chain (or a skirt) and a set of hair chains, so they swim, walk and act.
#pragma once
#include <stddef.h>
#include "mermaid.h"
#include "r3d.h"

enum {
	MODEL_HERO_SEA, MODEL_HERO_LAND, MODEL_FRIEND_LAND, MODEL_FRIEND_SEA,
	MODEL_MERLADY, MODEL_MERMAN, MODEL_COUNT
};
enum { POSE_NONE, POSE_TALK, POSE_FLEX, POSE_VICTORY, POSE_HIPS, POSE_ONEFLEX,
       POSE_CAST, POSE_RAISE, POSE_BARS, POSE_SHIELD, POSE_HUG, POSES };

// The frontend hands over each bundled file once, before game_init(); the
// slot comes from the file's header.
void custom_set_blob(const void* data, size_t size);
bool custom_available(void);           // the heroine's mermaid model
bool custom_model_ok(int model);
float custom_tail_len(void);
float custom_tail_len_of(const Mermaid* m);
// The princess form she takes on land (data/princess_model.bin), if bundled.
bool custom_land_available(void);
float custom_land_height(void);        // her waist above the ground
float custom_model_height(int model);  // waist above the ground for any land model
// A recoloured copy of a model's texture (hue turned by `hue`, 0..1), for the
// island folk. Returns the texture id to put in Mermaid.texVariant.
int custom_make_variant(int model, int slot, float hue, float sat);
// Called by mermaid.c for characters with an imported model.
bool custom_uses(const Mermaid* m);
void custom_update(Mermaid* m, float dt, float time, float ripple, float flutter);
void custom_draw(const Mermaid* m, Frame3D* f);
// The middle of her face, for close-ups (falls back to the built-in head).
V3 custom_face(const Mermaid* m);
