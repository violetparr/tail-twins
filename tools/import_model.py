#!/usr/bin/env python3
"""Turn a textured character model (T-pose, Y up, facing +Z, standing on y=0)
into a model file for Tail Twins.

  mermaid  : the swimming form, a .glb with a tail  -> data/custom_model.bin
  princess : the walking form on islands, a .glb or .obj (with its .mtl and
             texture) in a long gown                -> data/princess_model.bin

It finds the hair from the texture colour, threads a few physics chains
through it, and skins every vertex to the body, head, arms, tail (or skirt)
and hair chains so the game can bend the model in real time.

Usage: python3 tools/import_model.py mermaid  tools/mermaid_model.glb data/custom_model.bin
       python3 tools/import_model.py princess tools/princess_model.obj data/princess_model.bin
Needs numpy and Pillow. Heights below are in units of the model's height.
"""
import colorsys
import io
import json
import os
import struct
import sys

import numpy as np
from PIL import Image

GOLD = (0.09, 0.19, 0.35, 0.45)     # hair colour: hue range, min saturation, min value
AUBURN = (0.015, 0.085, 0.45, 0.35)
HOOD = (0.82, 0.97, 0.25, 0.35)      # the mer-lady's pink hood flows like hair
SEVEN = [-120, -80, -40, 0, 40, 80, 120]
CONFIGS = {
    # the heroine
    'mermaid': dict(kind=0, scale=2.0, hip=0.57, neck=0.815, root=0.87, head_c=0.915, hz=0.02,
                    sh_x=0.08, el_x=0.215, hand_x=0.38, torso=(0.085, 0.065, 0.02), arm_band=(0.72, 0.8, 0.15),
                    tail_segs=13, hair_lo=0.57),
    'princess': dict(kind=1, scale=1.9, hip=0.58, neck=0.80, root=0.85, head_c=0.89, hz=0.01,
                     sh_x=0.13, el_x=0.26, hand_x=0.40, torso=(0.12, 0.075, 0.0), arm_band=(0.64, 0.72, 0.2),
                     tail_segs=0, hair_lo=0.40),
    # her friend, the princess the sea witch steals
    'princess2': dict(kind=2, scale=1.85, hip=0.60, neck=0.805, root=0.87, head_c=0.89, hz=0.0,
                      sh_x=0.12, el_x=0.25, hand_x=0.40, torso=(0.11, 0.07, 0.0), arm_band=(0.66, 0.74, 0.2),
                      tail_segs=0, hair_lo=0.72, hair_col=AUBURN),
    'mermaid2': dict(kind=3, scale=1.95, hip=0.60, neck=0.81, root=0.88, head_c=0.90, hz=0.01,
                     sh_x=0.09, el_x=0.20, hand_x=0.32, torso=(0.085, 0.065, 0.0), arm_band=(0.71, 0.78, 0.15),
                     tail_segs=13, hair_lo=0.62, hair_col=AUBURN),
    # the island folk
    'merlady': dict(kind=4, scale=1.25, hip=0.45, neck=0.69, root=0.93, head_c=0.84, hz=0.06,
                    sh_x=0.16, el_x=0.32, hand_x=0.50, torso=(0.17, 0.14, 0.05), arm_band=(0.56, 0.64, 0.25),
                    tail_segs=0, hair_lo=0.30, hair_col=HOOD, chains=[-50, -25, 0, 25, 50], hair_xmax=0.32,
                    hair_back=True, tex=256),
    'merman': dict(kind=5, scale=1.95, hip=0.55, neck=0.84, root=0.95, head_c=0.91, hz=-0.02,
                   sh_x=0.15, el_x=0.31, hand_x=0.50, torso=(0.14, 0.08, -0.02), arm_band=(0.68, 0.76, 0.25),
                   tail_segs=0, hair_lo=2.0, chains=[], rigid_legs=True, tex=256),
}
CHAIN_NODES = 9
MAX_INF = 4

B_BODY, B_HEAD, B_UP_R, B_UP_L, B_FO_R, B_FO_L, B_SH_R, B_SH_L, B_TAIL = 0, 1, 2, 3, 4, 5, 6, 7, 8
B_SKIRT = B_TAIL  # the princess has a skirt where the mermaid has her tail


def load_obj(path):
    """Positions, smooth normals, UVs (top-left origin) and triangles from a .obj + .mtl."""
    vs, vts, faces, mtl = [], [], [], None
    for line in open(path):
        p = line.split()
        if not p:
            continue
        if p[0] == 'v':
            vs.append([float(x) for x in p[1:4]])
        elif p[0] == 'vt':
            vts.append([float(x) for x in p[1:3]])
        elif p[0] == 'f':
            idx = [(int(q.split('/')[0]) - 1, int(q.split('/')[1]) - 1) for q in p[1:]]
            for k in range(1, len(idx) - 1):
                faces.append((idx[0], idx[k], idx[k + 1]))
        elif p[0] == 'mtllib':
            mtl = os.path.join(os.path.dirname(path), p[1])
    vs, vts = np.array(vs), np.array(vts)
    key, P, UV, I = {}, [], [], []
    for f in faces:
        tri = []
        for vi, ti in f:
            if (vi, ti) not in key:
                key[(vi, ti)] = len(P)
                P.append(vs[vi])
                UV.append([vts[ti][0], 1 - vts[ti][1]])
            tri.append(key[(vi, ti)])
        I.append(tri)
    P, UV, I = np.array(P), np.array(UV), np.array(I)
    # smooth normals shared by every copy of a position
    pid = {}
    for i, p in enumerate(P):
        pid.setdefault(tuple(np.round(p, 6)), []).append(i)
    acc = np.zeros_like(P)
    fn = np.cross(P[I[:, 1]] - P[I[:, 0]], P[I[:, 2]] - P[I[:, 0]])
    for t, n in zip(I, fn):
        acc[t] += n
    N = np.zeros_like(P)
    for ids in pid.values():
        s_ = acc[ids].sum(0)
        N[ids] = s_ / (np.linalg.norm(s_) + 1e-12)
    texfile = None
    for line in open(mtl):
        if line.split()[:1] == ['map_Kd']:
            texfile = os.path.join(os.path.dirname(path), line.split()[1])
    return P, N, UV, I, Image.open(texfile).convert('RGB')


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


def main(kind, src, dst):
    cfg = CONFIGS[kind]
    TEX = cfg.get('tex', 512)
    CHAIN_ANGLES = cfg.get('chains', SEVEN)
    hue0, hue1, sat0, val0 = cfg.get('hair_col', GOLD)
    P, N, UV, I, tex = load_obj(src) if src.endswith('.obj') else load_glb(src)
    P = P / P[:, 1].max()  # heights in units of the model's height
    nv = len(P)
    SCALE, Y_HIP, Y_NECK, Y_ROOT = cfg['scale'], cfg['hip'], cfg['neck'], cfg['root']
    TAIL_SEGS = cfg['tail_segs']
    B_HAIR = B_TAIL + max(TAIL_SEGS, 1)
    HZ = cfg['hz']
    small = tex.resize((TEX, TEX), Image.LANCZOS)
    T = np.asarray(small, dtype=np.float64) / 255

    # --- hair from the texture colour (golden yellows), majority of each vertex's triangles
    def samp(uv):
        x = np.clip((uv[:, 0] * (TEX - 1)).astype(int), 0, TEX - 1)
        y = np.clip((uv[:, 1] * (TEX - 1)).astype(int), 0, TEX - 1)
        return T[y, x]
    C = np.stack([samp(UV[I[:, k]]) for k in range(3)] + [samp(UV[I].mean(1))]).mean(0)
    hsv = np.array([colorsys.rgb_to_hsv(*c) for c in C])
    tri_hair = (hsv[:, 0] > hue0) & (hsv[:, 0] < hue1) & (hsv[:, 1] > sat0) & (hsv[:, 2] > val0)
    hv = np.zeros(nv)
    tv = np.zeros(nv)
    for t, h in zip(I, tri_hair):
        tv[t] += 1
        hv[t] += h
    hair = (hv / np.maximum(tv, 1) >= 0.5) & (np.abs(P[:, 0]) < cfg.get('hair_xmax', 0.2)) & (P[:, 1] > cfg['hair_lo'])
    # gold trim on her clothes is the same colour: below the head, hair only hangs behind her
    hair &= (P[:, 1] > Y_NECK - 0.045) | (P[:, 2] < HZ - 0.02)
    hair &= (P[:, 1] > Y_NECK) | (P[:, 2] < HZ + 0.02)
    if cfg.get('hair_back'):
        hair &= P[:, 2] < HZ - 0.03  # only what hangs down her back
    if not CHAIN_ANGLES:
        hair[:] = False

    L = (P - np.array([0, Y_HIP, 0])) * SCALE  # body-local metres, hip at the origin
    loc = lambda y: (y - Y_HIP) * SCALE

    # --- landmarks
    tl = Y_HIP * SCALE                    # tail length: hip down to the fluke tips
    pivot = np.array([0, loc(Y_NECK), 0.0])
    ab = cfg['arm_band']
    arm = P[(P[:, 1] > ab[0]) & (P[:, 1] < ab[1]) & (P[:, 0] > ab[2])]
    arm_y, arm_z = arm[:, 1].mean(), arm[:, 2].mean()
    SH_X, EL_X, HAND_X = cfg['sh_x'], cfg['el_x'], cfg['hand_x']
    shoulder = np.array([SH_X * SCALE, loc(arm_y), arm_z * SCALE])
    upper_len = (EL_X - SH_X) * SCALE

    # tail centreline nodes
    nodes = []
    for i in range(TAIL_SEGS + 1):
        y = Y_HIP - i * Y_HIP / max(TAIL_SEGS, 1)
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
    if TAIL_SEGS == 0:
        frames[B_SKIRT] = (np.zeros(3), I3)  # swings about her waist

    # hair chains, threaded through the middle of the hair at each angle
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
    chains = np.array(chains).reshape(len(CHAIN_ANGLES), CHAIN_NODES, 3)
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
        elif y < Y_HIP + 0.03 and TAIL_SEGS == 0 and cfg.get('rigid_legs'):
            add(B_BODY, 1.0)  # he stands on his own two feet
        elif y < Y_HIP + 0.03 and TAIL_SEGS == 0:
            # the gown: rigid at the waist, swinging more toward the hem
            ws_ = float(smooth(Y_HIP + 0.02, Y_HIP - 0.4, y))
            add(B_BODY, 1 - ws_)
            add(B_SKIRT, ws_)
        elif y < Y_HIP + 0.03:
            wb = float(smooth(Y_HIP - 0.03, Y_HIP + 0.03, y))
            add(B_BODY, wb)
            t = min(max((Y_HIP - y) / (Y_HIP / TAIL_SEGS), 0), TAIL_SEGS)
            for b, w in seg_weights(t, TAIL_SEGS, B_TAIL):
                add(b, (1 - wb) * w)
        elif arm_y - 0.067 < y < arm_y + 0.083 and not (y > Y_NECK - 0.03 and abs(x) < 0.07):
            # shoulders and arms: weight by distance to each bone's surface
            # (torso as an elliptic cylinder, arm bones as capsules), so the
            # skin bends round the shoulder instead of being cut at a line
            side = 1 if x > 0 else -1
            up, fo, sh = (B_UP_R, B_FO_R, B_SH_R) if x > 0 else (B_UP_L, B_FO_L, B_SH_L)
            q = np.array([abs(x), y, z])
            trx, trz, tzc = cfg['torso']
            d_body = (np.hypot(abs(x) / trx, (z - tzc) / trz) - 1) * 0.07
            J = np.array([SH_X, arm_y, arm_z]); E = np.array([EL_X, arm_y, arm_z]); Hn = np.array([HAND_X, arm_y, arm_z])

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
    hc = np.array([0, loc(cfg['head_c']), HZ * SCALE])
    hd = P[(P[:, 1] > Y_NECK) & ~hair]
    hr = np.array([np.abs(hd[:, 0]).max(), (hd[:, 1].max() - hd[:, 1].min()) / 2, (hd[:, 2].max() - hd[:, 2].min()) / 2]) * SCALE
    allnodes = chains.reshape(-1, 3)
    # shrink the head so every rest node sits outside it
    q = (allnodes[:, None] if False else allnodes) - (hc - pivot) - pivot
    if len(allnodes):
        k = np.sqrt(((q / hr) ** 2).sum(1)).min()
        hr *= min(1.0, k * 0.97)
    spheres = []
    for y in np.arange(Y_HIP + 0.02 - (0.36 if TAIL_SEGS == 0 else 0), Y_NECK, 0.04):
        s = P[(np.abs(P[:, 1] - y) < 0.02) & ~hair & (np.abs(P[:, 0]) < (0.3 if y < Y_HIP else 0.12))]
        if not len(s):
            continue
        zc = (s[:, 2].min() + s[:, 2].max()) / 2
        c = np.array([0, loc(y), zc * SCALE])
        rb = np.hypot(s[:, 0], s[:, 2] - zc).max() * SCALE * 0.85
        dn = np.linalg.norm(allnodes - c, axis=1).min() if len(allnodes) else rb
        spheres.append((c, min(rb, dn * 0.97)))

    # --- write
    params = [tl, pivot[1], pivot[2], shoulder[0], shoulder[1], shoulder[2], upper_len,
              hc[1] - pivot[1], hc[2] - pivot[2], hr[0], hr[1], hr[2], cfg['kind'], Y_HIP * SCALE, 0, 0]
    out = bytearray()
    out += b'TTM3'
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
    main(sys.argv[1], sys.argv[2], sys.argv[3])
