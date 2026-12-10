#!/usr/bin/env python3
"""Turn a textured mermaid .glb (T-pose, Y up, facing +Z, tail at y=0, height 1)
into data/custom_model.bin for Tail Twins.

It finds the hair from the texture colour, threads a few physics chains
through it, and skins every vertex to the body, head, arms, tail segments and
hair chains so the game can bend the model in real time.

Usage: python3 tools/import_model.py tools/mermaid_model.glb data/custom_model.bin
Needs numpy and Pillow.
"""
import colorsys
import io
import json
import struct
import sys

import numpy as np
from PIL import Image

SCALE = 2.0          # model units -> metres
Y_HIP = 0.57         # top of the tail (model units)
Y_NECK = 0.815       # head pivot height (the neck, below the jaw)
Y_ROOT = 0.87        # where the hair chains leave the head
TAIL_SEGS = 13       # must match TAIL_NODES - 1 in mermaid.h
CHAIN_ANGLES = [-120, -80, -40, 0, 40, 80, 120]  # degrees around the head, 0 = straight back
CHAIN_NODES = 9
TEX = 512
MAX_INF = 4

B_BODY, B_HEAD, B_UP_R, B_UP_L, B_FO_R, B_FO_L, B_SH_R, B_SH_L, B_TAIL = 0, 1, 2, 3, 4, 5, 6, 7, 8
B_HAIR = B_TAIL + TAIL_SEGS


def load_glb(path):
    d = open(path, 'rb').read()
    n = struct.unpack('<I', d[12:16])[0]
    j = json.loads(d[20:20 + n])
    b0 = 20 + n + 8

    def acc(i):
        a = j['accessors'][i]
        bv = j['bufferViews'][a['bufferView']]
        ct = {5126: '<f4', 5125: '<u4', 5123: '<u2'}[a['componentType']]
        nc = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3}[a['type']]
        off = b0 + bv.get('byteOffset', 0) + a.get('byteOffset', 0)
        arr = np.frombuffer(d[off:off + a['count'] * nc * np.dtype(ct).itemsize], dtype=ct)
        return arr.reshape(a['count'], nc) if nc > 1 else arr

    prim = j['meshes'][0]['primitives'][0]
    P = acc(prim['attributes']['POSITION']).astype(np.float64)
    N = acc(prim['attributes']['NORMAL']).astype(np.float64)
    UV = acc(prim['attributes']['TEXCOORD_0']).astype(np.float64)
    I = acc(prim['indices']).astype(np.int64).reshape(-1, 3)
    img = j['images'][j['textures'][j['materials'][prim['material']]['pbrMetallicRoughness']['baseColorTexture']['index']]['source']]
    bv = j['bufferViews'][img['bufferView']]
    off = b0 + bv.get('byteOffset', 0)
    tex = Image.open(io.BytesIO(d[off:off + bv['byteLength']])).convert('RGB')
    return P, N, UV, I, tex


def smooth(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def norm(v):
    return v / (np.linalg.norm(v) + 1e-12)


def main(src, dst):
    P, N, UV, I, tex = load_glb(src)
    nv = len(P)
    small = tex.resize((TEX, TEX), Image.LANCZOS)
    T = np.asarray(small, dtype=np.float64) / 255

    # --- hair from the texture colour (golden yellows), majority of each vertex's triangles
    def samp(uv):
        x = np.clip((uv[:, 0] * (TEX - 1)).astype(int), 0, TEX - 1)
        y = np.clip((uv[:, 1] * (TEX - 1)).astype(int), 0, TEX - 1)
        return T[y, x]
    C = np.stack([samp(UV[I[:, k]]) for k in range(3)] + [samp(UV[I].mean(1))]).mean(0)
    hsv = np.array([colorsys.rgb_to_hsv(*c) for c in C])
    tri_hair = (hsv[:, 0] > 0.09) & (hsv[:, 0] < 0.19) & (hsv[:, 1] > 0.35) & (hsv[:, 2] > 0.45)
    hv = np.zeros(nv)
    tv = np.zeros(nv)
    for t, h in zip(I, tri_hair):
        tv[t] += 1
        hv[t] += h
    hair = (hv / np.maximum(tv, 1) >= 0.5) & (np.abs(P[:, 0]) < 0.2) & (P[:, 1] > Y_HIP)
    # gold trim on her top is the same colour: below the head, hair only hangs behind her
    hair &= (P[:, 1] > 0.77) | (P[:, 2] < 0.0)
    hair &= (P[:, 1] > Y_NECK) | (P[:, 2] < 0.04)

    L = (P - np.array([0, Y_HIP, 0])) * SCALE  # body-local metres, hip at the origin
    loc = lambda y: (y - Y_HIP) * SCALE

    # --- landmarks
    tl = Y_HIP * SCALE                    # tail length: hip down to the fluke tips
    pivot = np.array([0, loc(Y_NECK), 0.0])
    arm = P[(P[:, 1] > 0.72) & (P[:, 1] < 0.8) & (P[:, 0] > 0.15)]
    arm_y, arm_z = arm[:, 1].mean(), arm[:, 2].mean()
    SH_X, EL_X = 0.08, 0.215
    shoulder = np.array([SH_X * SCALE, loc(arm_y), arm_z * SCALE])
    upper_len = (EL_X - SH_X) * SCALE

    # tail centreline nodes
    nodes = []
    for i in range(TAIL_SEGS + 1):
        y = Y_HIP - i * Y_HIP / TAIL_SEGS
        s = P[(np.abs(P[:, 1] - y) < 0.03) & (np.abs(P[:, 0]) < 0.08) & ~hair]
        zc = (s[:, 2].min() + s[:, 2].max()) / 2 if len(s) else (nodes[-1][2] / SCALE if nodes else 0.03)
        nodes.append(np.array([0, loc(y), zc * SCALE]))
    nodes = np.array(nodes)

    # --- bone rest frames: origin + 3 axes (local coords = dot with each axis)
    frames = {}
    I3 = np.eye(3)
    frames[B_BODY] = (np.zeros(3), I3)
    frames[B_HEAD] = (pivot, I3)
    for side, bu, bf, bs in [(1, B_UP_R, B_FO_R, B_SH_R), (-1, B_UP_L, B_FO_L, B_SH_L)]:
        A = np.array([side, 0, 0.0])
        ax = np.array([A, [0, 1, 0], [0, 0, 1.0]])
        o = shoulder * np.array([side, 1, 1])
        frames[bu] = (o, ax)
        frames[bs] = (o, ax)  # halfway between body and upper arm, softens the shoulder
        frames[bf] = (o + A * upper_len, ax)

    def seg_frame(a, b, ref):
        t = norm(b - a)
        x = norm(ref - t * np.dot(ref, t))
        n = np.cross(t, x)
        return (a, np.array([x, t, n]))
    for i in range(TAIL_SEGS):
        frames[B_TAIL + i] = seg_frame(nodes[i], nodes[i + 1], np.array([1, 0, 0.0]))

    # hair chains, threaded through the middle of the hair at each angle
    HZ = 0.02  # head axis (model z)
    ang = np.degrees(np.arctan2(P[:, 0], -(P[:, 2] - HZ)))
    rad = np.hypot(P[:, 0], P[:, 2] - HZ)
    chains, refs, ends = [], [], []
    for a0 in CHAIN_ANGLES:
        sel = hair & (np.abs(((ang - a0 + 180) % 360) - 180) < 25) & (P[:, 1] < Y_ROOT + 0.01)
        y_end = P[sel, 1].min() + 0.015 if sel.any() else Y_ROOT - 0.1
        y_end = min(y_end, Y_ROOT - 0.06)
        ends.append(y_end)
        pts = []
        for j in range(CHAIN_NODES):
            y = Y_ROOT + (y_end - Y_ROOT) * j / (CHAIN_NODES - 1)
            s = sel & (np.abs(P[:, 1] - y) < 0.035)
            r = rad[s].mean() if s.any() else (pts[-1][1] if pts else 0.09)
            pts.append((y, r))
        out = np.array([np.sin(np.radians(a0)), 0, -np.cos(np.radians(a0))])
        cp = [np.array([out[0] * r, loc(y), (HZ + out[2] * r) * SCALE]) * np.array([SCALE, 1, 1]) for y, r in pts]
        chains.append(np.array(cp))
        refs.append(out)
    chains = np.array(chains)
    for k in range(len(CHAIN_ANGLES)):
        ref = refs[k]  # carried down the chain (parallel transport), as the game does
        for j in range(CHAIN_NODES - 1):
            fr = seg_frame(chains[k][j], chains[k][j + 1], ref)
            frames[B_HAIR + k * (CHAIN_NODES - 1) + j] = fr
            ref = fr[1][0]

    # --- weights
    def seg_weights(t, nseg, base):
        """blend two segment bones centred on their midpoints"""
        x = t - 0.5
        s0 = int(np.floor(x))
        g = x - s0
        out = []
        for s, w in [(s0, 1 - g), (s0 + 1, g)]:
            s = min(max(s, 0), nseg - 1)
            out.append((base + s, w))
        return out

    infl = []
    for v in range(nv):
        x, y, z = P[v]
        ws = {}

        def add(b, w):
            if w > 1e-4:
                ws[b] = ws.get(b, 0) + w
        if hair[v]:
            # rigid with the head down to the nape, then handed over to the chains
            wh = float(smooth(Y_ROOT - 0.11, Y_ROOT - 0.01, y))
            add(B_HEAD, wh)
            if wh < 1:
                a = ang[v]
                ks = sorted(range(len(CHAIN_ANGLES)), key=lambda k: abs(((a - CHAIN_ANGLES[k] + 180) % 360) - 180))
                k0 = ks[0]
                d0 = abs(((a - CHAIN_ANGLES[k0] + 180) % 360) - 180)
                # neighbour on the other side of the vertex, if any
                k1 = None
                for k in ks[1:]:
                    if abs(k - k0) == 1 and np.sign(CHAIN_ANGLES[k] - CHAIN_ANGLES[k0]) == np.sign(a - CHAIN_ANGLES[k0]):
                        k1 = k
                        break
                pairs = [(k0, 1.0)] if k1 is None else [(k0, 1 - d0 / 40.0), (k1, d0 / 40.0)]
                for k, wk in pairs:
                    t = (Y_ROOT - y) / (Y_ROOT - ends[k]) * (CHAIN_NODES - 1)
                    t = min(max(t, 0), CHAIN_NODES - 1)
                    for b, w in seg_weights(t, CHAIN_NODES - 1, B_HAIR + k * (CHAIN_NODES - 1)):
                        add(b, (1 - wh) * wk * w)
        elif y < Y_HIP + 0.03:
            wb = float(smooth(Y_HIP - 0.03, Y_HIP + 0.03, y))
            add(B_BODY, wb)
            t = min(max((Y_HIP - y) / (Y_HIP / TAIL_SEGS), 0), TAIL_SEGS)
            for b, w in seg_weights(t, TAIL_SEGS, B_TAIL):
                add(b, (1 - wb) * w)
        elif 0.69 < y < 0.84 and not (y > Y_NECK - 0.03 and abs(x) < 0.07):
            # shoulders and arms: weight by distance to each bone's surface
            # (torso as an elliptic cylinder, arm bones as capsules), so the
            # skin bends round the shoulder instead of being cut at a line
            side = 1 if x > 0 else -1
            up, fo, sh = (B_UP_R, B_FO_R, B_SH_R) if x > 0 else (B_UP_L, B_FO_L, B_SH_L)
            q = np.array([abs(x), y, z])
            d_body = (np.hypot(abs(x) / 0.085, (z - 0.02) / 0.065) - 1) * 0.07
            J = np.array([SH_X, arm_y, arm_z]); E = np.array([EL_X, arm_y, arm_z]); Hn = np.array([0.38, arm_y, arm_z])

            def seg(a, b, r):
                t = np.clip(np.dot(q - a, b - a) / np.dot(b - a, b - a), 0, 1)
                return np.linalg.norm(q - (a + (b - a) * t)) - r
            d_up = seg(J, E, 0.03)
            d_fo = seg(E, Hn, 0.026)
            if abs(x) < SH_X - 0.01:
                d_up += (SH_X - 0.01 - abs(x)) * 3  # inside the chest: keep it on the body
            cand = [(B_BODY, d_body), (up, d_up), (fo, d_fo)]
            cand = [(b, 1.0 / max(dd, 0.004) ** 4) for b, dd in cand]
            cand.sort(key=lambda kv: -kv[1])
            cand = cand[:2]
            tot = sum(w for _, w in cand)
            wd = {b: w / tot for b, w in cand}
            wb, wu = wd.get(B_BODY, 0), wd.get(up, 0)
            half = 2 * min(wb, wu)  # body-to-arm blends go through the halfway bone
            add(B_BODY, wb - half / 2)
            add(sh, half)
            add(up, wu - half / 2)
            add(fo, wd.get(fo, 0))
        else:
            wh = float(smooth(Y_NECK - 0.02, Y_NECK + 0.008, y))
            add(B_HEAD, wh)
            add(B_BODY, 1 - wh)
        top = sorted(ws.items(), key=lambda kv: -kv[1])[:MAX_INF]
        tot = sum(w for _, w in top)
        rec = []
        for b, w in top:
            o, ax = frames[b]
            rec.append((b, w / tot, ax @ (L[v] - o), ax @ N[v]))
        while len(rec) < MAX_INF:
            rec.append((0, 0.0, np.zeros(3), np.zeros(3)))
        infl.append(rec)

    # --- collision shapes for the hair chains
    hc = np.array([0, loc(0.915), HZ * SCALE])
    hd = P[(P[:, 1] > Y_NECK) & ~hair]
    hr = np.array([np.abs(hd[:, 0]).max(), (hd[:, 1].max() - hd[:, 1].min()) / 2, (hd[:, 2].max() - hd[:, 2].min()) / 2]) * SCALE
    allnodes = chains.reshape(-1, 3)
    # shrink the head so every rest node sits outside it
    q = (allnodes[:, None] if False else allnodes) - (hc - pivot) - pivot
    k = np.sqrt(((q / hr) ** 2).sum(1)).min()
    hr *= min(1.0, k * 0.97)
    spheres = []
    for y in np.arange(Y_HIP + 0.02, Y_NECK, 0.04):
        s = P[(np.abs(P[:, 1] - y) < 0.02) & ~hair & (np.abs(P[:, 0]) < 0.12)]
        if not len(s):
            continue
        zc = (s[:, 2].min() + s[:, 2].max()) / 2
        c = np.array([0, loc(y), zc * SCALE])
        rb = np.hypot(s[:, 0], s[:, 2] - zc).max() * SCALE * 0.85
        dn = np.linalg.norm(allnodes - c, axis=1).min()
        spheres.append((c, min(rb, dn * 0.97)))

    # --- write
    params = [tl, pivot[1], pivot[2], shoulder[0], shoulder[1], shoulder[2], upper_len,
              hc[1] - pivot[1], hc[2] - pivot[2], hr[0], hr[1], hr[2], 0, 0, 0, 0]
    out = bytearray()
    out += b'TTM2'
    out += struct.pack('<8I', nv, len(I), TEX, TEX, len(CHAIN_ANGLES), CHAIN_NODES, len(spheres), TAIL_SEGS)
    out += struct.pack('<16f', *params)
    for v in range(nv):
        rec = infl[v]
        out += struct.pack('<2f', UV[v, 0], UV[v, 1])
        out += struct.pack('<4B', *[r[0] for r in rec])
        out += struct.pack('<4f', *[r[1] for r in rec])
        for r in rec:
            out += struct.pack('<3f', *r[2])
        for r in rec:
            out += struct.pack('<3f', *r[3])
    for t in I:
        out += struct.pack('<3H', *t)
    if len(I) % 2:
        out += b'\0\0'
    for k in range(len(CHAIN_ANGLES)):
        for j in range(CHAIN_NODES):
            out += struct.pack('<3f', *(chains[k][j] - pivot))  # head-local rest pose
        out += struct.pack('<3f', *refs[k])
    for c, r in spheres:
        out += struct.pack('<4f', c[0], c[1], c[2], r)
    out += small.tobytes()
    open(dst, 'wb').write(out)
    print(f'{nv} vertices, {len(I)} triangles, {int(hair.sum())} hair vertices, '
          f'{len(CHAIN_ANGLES)} hair chains, {len(spheres)} spheres, tail {tl:.2f} m -> {dst} ({len(out)} bytes)')


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
