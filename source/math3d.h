// math3d.h - small 3D vector library (right-handed, +y up).
#pragma once
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#define PI_F ((float)M_PI)
#define TAU_F (2.0f * PI_F)

typedef struct { float x, y, z; } V3;
// Orthonormal frame: x = her left->right side axis, y = spine (up), z = chest forward
typedef struct { V3 x, y, z; } Basis;

static inline V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static inline V3 v3add(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 v3sub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 v3mul(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline V3 v3madd(V3 a, V3 b, float s) { return v3(a.x + b.x * s, a.y + b.y * s, a.z + b.z * s); }
static inline float v3dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V3 v3cross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline float v3len(V3 a) { return sqrtf(v3dot(a, a)); }
static inline V3 v3norm(V3 a) { float l = v3len(a); return l > 1e-7f ? v3mul(a, 1.0f / l) : v3(0, 1, 0); }
static inline V3 v3lerp(V3 a, V3 b, float t) { return v3(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t); }
static inline float v3dist(V3 a, V3 b) { return v3len(v3sub(a, b)); }

// local -> world direction / point
static inline V3 bdir(const Basis* b, V3 l) { return v3add(v3add(v3mul(b->x, l.x), v3mul(b->y, l.y)), v3mul(b->z, l.z)); }
static inline V3 bpt(const Basis* b, V3 o, V3 l) { return v3add(o, bdir(b, l)); }
// world -> local direction
static inline V3 binv(const Basis* b, V3 w) { return v3(v3dot(w, b->x), v3dot(w, b->y), v3dot(w, b->z)); }

// Rodrigues rotation of v about unit axis k
static inline V3 v3rot(V3 v, V3 k, float a)
{
	float c = cosf(a), s = sinf(a);
	return v3add(v3add(v3mul(v, c), v3mul(v3cross(k, v), s)), v3mul(k, v3dot(k, v) * (1 - c)));
}

static inline float smoothstepf(float a, float b, float x)
{
	float t = (x - a) / (b - a);
	t = t < 0 ? 0 : (t > 1 ? 1 : t);
	return t * t * (3 - 2 * t);
}

// Fast sine for per-vertex effects (max error ~0.001)
static inline float fsin(float x)
{
	x = x * (1.0f / TAU_F);
	x -= floorf(x + 0.5f);          // -0.5..0.5 turns
	x *= TAU_F;                      // -pi..pi
	float y = 1.27323954f * x - 0.405284735f * x * fabsf(x);
	return 0.225f * (y * fabsf(y) - y) + y;
}
static inline float fcos(float x) { return fsin(x + PI_F * 0.5f); }
