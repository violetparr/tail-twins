// level.c - see level.h. File layout is written by tools/envbake.c.
#include "level.h"
#include <string.h>

bool level_load(Level* L, const void* blob, size_t size)
{
	memset(L, 0, sizeof(*L));
	L->scale = 1;
	const uint8_t* b = blob;
	if (!b || size < 44 || memcmp(b, "TTE1", 4) != 0) return false;
	uint32_t h[4];
	memcpy(h, b + 4, 16);
	memcpy(L->lo, b + 20, 12);
	memcpy(L->hi, b + 32, 12);
	L->nvert = (int)h[0]; L->ntri = (int)h[1]; L->texSize = (int)h[2]; L->grid = (int)h[3];
	size_t need = 44 + (size_t)L->nvert * sizeof(LevelVtx) + (size_t)L->texSize * L->texSize * 2 + (size_t)L->grid * L->grid * 4;
	if (L->nvert != L->ntri * 3 || L->texSize < 8 || L->texSize > 1024 || L->grid < 2 || need > size) return false;
	// the blob is 4-byte aligned in memory, and so is every section
	L->v = (const LevelVtx*)(b + 44);
	L->tex565 = (const uint16_t*)(b + 44 + (size_t)L->nvert * sizeof(LevelVtx));
	L->height = (const float*)((const uint8_t*)L->tex565 + (size_t)L->texSize * L->texSize * 2);
	L->ok = true;
	return true;
}

V3 level_world(const Level* L, V3 p) { return v3add(L->offset, v3mul(p, L->scale)); }

bool level_covers(const Level* L, float x, float z, float pad)
{
	if (!L->ok) return false;
	float lx = (x - L->offset.x) / L->scale, lz = (z - L->offset.z) / L->scale, pd = pad / L->scale;
	return lx > L->lo[0] - pd && lx < L->hi[0] + pd && lz > L->lo[2] - pd && lz < L->hi[2] + pd;
}

static float cell(const Level* L, int i, int j)
{
	if (i < 0 || j < 0 || i >= L->grid || j >= L->grid) return -1e9f;
	return L->height[j * L->grid + i];
}

float level_height(const Level* L, float x, float z)
{
	if (!L->ok) return -1e9f;
	float lx = (x - L->offset.x) / L->scale, lz = (z - L->offset.z) / L->scale;
	float gx = (lx - L->lo[0]) / (L->hi[0] - L->lo[0]) * L->grid - 0.5f;
	float gz = (lz - L->lo[2]) / (L->hi[2] - L->lo[2]) * L->grid - 0.5f;
	int i = (int)floorf(gx), j = (int)floorf(gz);
	float fx = gx - i, fz = gz - j;
	float h[4] = { cell(L, i, j), cell(L, i + 1, j), cell(L, i, j + 1), cell(L, i + 1, j + 1) };
	// blend only between cells that have ground and sit at a similar height,
	// so walls stay walls instead of becoming ramps
	float best = -1e9f;
	for (int k = 0; k < 4; k++) if (h[k] > best) best = h[k];
	if (best < -1e8f) return -1e9f;
	float wsum = 0, acc = 0;
	for (int k = 0; k < 4; k++) {
		if (h[k] < best - 0.02f) continue;
		float w = ((k & 1) ? fx : 1 - fx) * ((k >> 1) ? fz : 1 - fz) + 1e-4f;
		acc += h[k] * w; wsum += w;
	}
	return L->offset.y + acc / wsum * L->scale;
}
