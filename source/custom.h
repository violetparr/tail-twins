// custom.h - the player's own mermaid model, imported from a .glb by
// tools/import_model.py into data/custom_model.bin and bundled with the game.
// The model is skinned to the mermaid's body, head, arms, tail chain and a set
// of hair chains, so it swims and its hair floats like the built-in twins.
#pragma once
#include <stddef.h>
#include "mermaid.h"
#include "r3d.h"

// The frontend hands over the bundled file once, before game_init().
void custom_set_blob(const void* data, size_t size);
bool custom_available(void);
float custom_tail_len(void);
// The princess form she takes on land (data/princess_model.bin), if bundled.
bool custom_land_available(void);
float custom_land_height(void); // her waist above the ground
// Called by mermaid.c when look->model is set.
void custom_update(Mermaid* m, float dt, float time, float ripple, float flutter);
void custom_draw(const Mermaid* m, Frame3D* f);
