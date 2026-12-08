// gfx.h - platform-independent draw list.
// The game builds lists of coloured triangles and text; the 3DS frontend
// submits them to citro2d, and the desktop preview rasterises them in software.
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct { float x, y; } V2;
typedef uint32_t Col; // same packing as C2D_Color32: r | g<<8 | b<<16 | a<<24

#define RGBA(r,g,b,a) ((Col)(r) | ((Col)(g) << 8) | ((Col)(b) << 16) | ((Col)(a) << 24))
#define HEXC(h)       RGBA(((h) >> 16) & 255, ((h) >> 8) & 255, (h) & 255, 255)

enum { TXT_LEFT = 0, TXT_CENTER = 1, TXT_RIGHT = 2, TXT_VCENTER = 4 };

typedef struct {
	float x[3], y[3];
	Col c[3];
	float depth; // stereo layer: >0 behind the screen, <0 in front
} Tri;

typedef struct {
	char str[48];
	float x, y, scale;
	Col col;
	int flags;
	float depth;
} TextCmd;

#define DL_MAX_TRIS  4000
#define DL_MAX_TEXTS 96
#define DL_MAX_IMGS 4

// A texture drawn as a screen rectangle, placed in the triangle stream at atTri.
typedef struct { int tex; float x, y, w, h; int atTri; } ImgCmd;

typedef struct {
	Tri tris[DL_MAX_TRIS];
	int ntri;
	TextCmd texts[DL_MAX_TEXTS];
	int ntext;
	ImgCmd imgs[DL_MAX_IMGS];
	int nimg;
	float depth; // current layer for new primitives
} DrawList;

// ---- vector helpers ----
static inline V2 v2(float x, float y) { V2 r = { x, y }; return r; }
static inline V2 v2add(V2 a, V2 b) { return v2(a.x + b.x, a.y + b.y); }
static inline V2 v2sub(V2 a, V2 b) { return v2(a.x - b.x, a.y - b.y); }
static inline V2 v2mul(V2 a, float s) { return v2(a.x * s, a.y * s); }
static inline float v2dot(V2 a, V2 b) { return a.x * b.x + a.y * b.y; }
float v2len(V2 a);
V2 v2norm(V2 a);
V2 v2rot(V2 a, float ang);
static inline V2 v2perp(V2 a) { return v2(-a.y, a.x); }
static inline V2 v2lerp(V2 a, V2 b, float t) { return v2(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t); }
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }

// ---- colour helpers ----
Col col_lerp(Col a, Col b, float t);
Col col_scale(Col c, float k);          // multiply rgb, keep alpha
Col col_alpha(Col c, float a);          // replace alpha (0..1)
Col col_mulalpha(Col c, float a);       // multiply alpha
Col col_hsv(float h, float s, float v, float a);
void col_to_hsv(Col c, float* h, float* s, float* v);
Col col_light(Col c, float mul, Col add, float addAmt); // c*mul + add*amt

// ---- draw list ----
void dl_clear(DrawList* dl);
void dl_tri(DrawList* dl, V2 a, Col ca, V2 b, Col cb, V2 c, Col cc);
void dl_quad(DrawList* dl, V2 a, Col ca, V2 b, Col cb, V2 c, Col cc, V2 d, Col cd); // a-b-c-d in order
void dl_rect(DrawList* dl, float x, float y, float w, float h, Col tl, Col tr, Col bl, Col br);
void dl_rect_solid(DrawList* dl, float x, float y, float w, float h, Col c);
void dl_ellipse(DrawList* dl, V2 c, float rx, float ry, float ang, Col inner, Col outer, int segs);
void dl_circle(DrawList* dl, V2 c, float r, Col inner, Col outer, int segs);
void dl_ring(DrawList* dl, V2 c, float r0, float r1, Col c0, Col c1, int segs);
void dl_roundrect(DrawList* dl, float x, float y, float w, float h, float r, Col c);
void dl_line(DrawList* dl, V2 a, V2 b, float w, Col ca, Col cb);
// Ribbon along a polyline. widths[] are full widths; edgeShade darkens the
// edges relative to the centre colour to fake a rounded, lit volume.
void dl_ribbon(DrawList* dl, const V2* pts, int n, const float* widths, const Col* cols, float edgeShade);
void dl_star(DrawList* dl, V2 c, float r0, float r1, int points, float ang, Col inner, Col outer);
void dl_text(DrawList* dl, float x, float y, float scale, Col col, int flags, const char* str);
void dl_image(DrawList* dl, int tex, float x, float y, float w, float h);
