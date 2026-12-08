#include "physics.h"

V3 water_current(V3 p, float t)
{
	return v3(fsin(t * 0.8f + p.y * 1.7f + p.z * 0.6f) * 0.55f + fsin(t * 1.9f + p.x * 2.3f) * 0.18f,
	          fcos(t * 0.6f + p.x * 1.1f) * 0.22f,
	          fcos(t * 0.7f + p.y * 1.3f + p.x * 0.5f) * 0.45f);
}

void chain_init(Chain* c, V3 root, V3 dir, int n, float segLen)
{
	if (n > CHAIN_MAX) n = CHAIN_MAX;
	if (n < 2) n = 2;
	c->n = n;
	dir = v3norm(dir);
	for (int i = 0; i < n; i++) {
		c->p[i] = c->o[i] = v3madd(root, dir, segLen * i);
		c->len[i] = segLen;
	}
}

void chain_step(Chain* c, V3 root, const ChainParams* prm, float dt)
{
	const float keep = 1.0f - prm->drag;
	c->o[0] = c->p[0];
	c->p[0] = root;
	for (int i = 1; i < c->n; i++) {
		V3 vel = v3mul(v3sub(c->p[i], c->o[i]), keep);
		V3 acc = prm->accel;
		if (prm->field) acc = v3madd(acc, prm->field(c->p[i], prm->time), prm->fieldScale);
		c->o[i] = c->p[i];
		c->p[i] = v3add(c->p[i], v3madd(vel, acc, dt * dt));
		if (prm->rest && prm->stiff) {
			V3 d = v3mul(v3sub(prm->rest[i], c->p[i]), prm->stiff[i]);
			c->p[i] = v3add(c->p[i], d);
			c->o[i] = v3madd(c->o[i], d, 0.5f); // spring without injecting energy
		}
	}
	for (int it = 0; it < prm->iters; it++) {
		// follow-the-leader: root is pinned, so a single root-to-tip pass is inextensible
		for (int i = 1; i < c->n; i++) {
			V3 d = v3sub(c->p[i], c->p[i - 1]);
			float l = v3len(d);
			if (l < 1e-6f) continue;
			V3 target = v3madd(c->p[i - 1], d, c->len[i] / l);
			V3 corr = v3sub(target, c->p[i]);
			c->p[i] = target;
			c->o[i] = v3madd(c->o[i], corr, 0.85f);
		}
		for (int k = 0; k < prm->nspheres; k++) {
			const Sphere* s = &prm->spheres[k];
			for (int i = 1; i < c->n; i++) {
				V3 d = v3sub(c->p[i], s->c);
				float l2 = v3dot(d, d);
				if (l2 < s->r * s->r && l2 > 1e-10f) c->p[i] = v3madd(s->c, d, s->r / sqrtf(l2));
			}
		}
	}
}
