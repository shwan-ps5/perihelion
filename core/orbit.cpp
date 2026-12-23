#include "orbit.h"

namespace orbit {

V3 bodyAt(const Body &b, float t) {
  if (b.orbitR <= 0) return b.pos;
  const float a = b.phase + b.orbitW * t;
  return {b.pos.x + b.orbitR * std::cos(a), b.pos.y + b.orbitR * std::sin(a), b.pos.z};
}

static V3 pull(const std::vector<Body> &bodies, V3 p, float t) {
  V3 a;
  for (const Body &b : bodies) {
    const V3 d = bodyAt(b, t) - p;
    const float r2 = dot(d, d) + 0.0009f;  // softened: no infinite kick
    a = a + d * (kGravity * b.mass / (r2 * std::sqrt(r2)));
  }
  return a;
}

// kick-drift-kick: keeps an orbit closed for minutes, so the music of the Orrery stays in time.
void step(const Level &l, const std::vector<Body> &bodies, Flight &f, float life) {
  f.lastStar = -1, f.jumped = false;
  f.v = f.v + pull(bodies, f.p, f.t) * (kDt / 2);
  f.p = f.p + f.v * kDt;
  f.t += kDt;
  f.v = f.v + pull(bodies, f.p, f.t) * (kDt / 2);
  if (f.gateRest > 0) f.gateRest -= kDt;
  else
    for (const Gate &g : l.gates) {
      const bool a = len(f.p - g.a) < kGateReach, b = len(f.p - g.b) < kGateReach;
      if (!a && !b) continue;
      f.p = a ? g.b + (f.p - g.a) : g.a + (f.p - g.b);
      f.gateRest = 0.4f, f.jumped = true;
      break;
    }
  for (size_t i = 0; i < l.stars.size(); i++)
    if (!(f.lit >> i & 1) && len(f.p - l.stars[i]) < kStarReach) f.lit |= 1u << i, f.lastStar = (int)i;
  for (const Body &b : bodies)
    if (len(f.p - bodyAt(b, f.t)) < sunRadius(b.mass)) f.state = Flight::Burnt;
  if (len(f.p - kCentre) > kLost) f.state = Flight::Lost;
  else if (f.t > life) f.state = Flight::Spent;
}

bool fly(const Level &l, const std::vector<Body> &bodies, Flight &f, std::vector<V3> *path, int every, float maxT) {
  const uint32_t all = (1u << l.stars.size()) - 1;
  for (int n = 0; f.state == Flight::Flying && f.t < maxT; n++) {
    if (path && n % every == 0) path->push_back(f.p);
    step(l, bodies, f);
    if (all && f.lit == all) return true;
  }
  return false;
}

std::vector<Body> solvedBodies(const Level &l) {
  std::vector<Body> b = l.bodies;
  for (Body &x : b)
    if (x.movable) x.pos = x.sol;
  return b;
}

const char *const kWorldNames[kWorlds] = {"FIRST LIGHT", "BINARY", "THE SHEPHERD", "THE SHY STAR", "CLOCKWORK", "THE WAY THROUGH"};

const std::vector<Level> &levels() {
  static const std::vector<Level> all = {
#include "levels.inc"
  };
  return all;
}

}  // namespace orbit
