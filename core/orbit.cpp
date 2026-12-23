#include "orbit.h"

namespace orbit {

V3 bodyAt(const Body &b, float t) {
  if (b.orbitR <= 0) return b.pos;  // pulsars too: theirs is the spin
  const float a = b.phase + b.orbitW * t;
  return {b.pos.x + b.orbitR * std::cos(a), b.pos.y + b.orbitR * std::sin(a), b.pos.z};
}

static V3 pull(const std::vector<Body> &bodies, V3 p, float t, float sky) {
  V3 a;
  for (const Body &b : bodies) {
    const V3 d = bodyAt(b, t) - p;
    const bool giant = b.kind == Body::Giant && !blown(b, t);
    const float r2 = dot(d, d) + (giant ? kGiantSoft * kGiantSoft : 0.0009f);  // softened: no infinite kick
    a = a + d * (kGravity * massAt(b, t) / (r2 * std::sqrt(r2)));
    if (blown(b, t)) {
      const float shell = (t - b.fuse) * kShellSpeed, r = len(d), off = std::fabs(r - shell) / kShellWidth;
      if (off < 1 && shell < kShellReach) a = a + unit(d) * (-kShellPush * (1 - off) * (1 - shell / kShellReach));
    }
    if (b.kind == Body::Pulsar) {
      const V3 beam = beamDir(b, sky + t), out = d * -1;
      const float along = dot(out, beam), side = len(out - beam * along), far = std::fabs(along);
      if (side < kBeamWidth && far < kBeamLength) {
        const float k = 1 - side * side / (kBeamWidth * kBeamWidth);
        a = a + beam * ((along > 0 ? 1 : -1) * kBeamPush * k * (1 - far / kBeamLength));
      }
    }
  }
  return a;
}

// kick-drift-kick: keeps an orbit closed for minutes, so the music of the Orrery stays in time.
void step(const Level &l, const std::vector<Body> &bodies, Flight &f, float life) {
  f.lastStar = -1, f.jumped = false;
  f.v = f.v + pull(bodies, f.p, f.t, f.sky) * (kDt / 2);
  f.p = f.p + f.v * kDt;
  f.t += kDt;
  f.v = f.v + pull(bodies, f.p, f.t, f.sky) * (kDt / 2);
  for (const Body &b : bodies)
    if (b.kind == Body::Giant && !blown(b, f.t) && len(f.p - b.pos) < bodyRadius(b)) f.v = f.v * (1 - kGas * kDt);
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
    if (len(f.p - bodyAt(b, f.t)) < burnRadius(b, f.t)) f.state = Flight::Burnt;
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

const char *const kWorldNames[kWorlds] = {"FIRST LIGHT", "TWO LANTERNS", "THE SHEPHERD", "THE SHY STAR", "CLOCKWORK", "THE WAY THROUGH", "THE LIGHTHOUSE", "THE HORIZON", "THE LAST LIGHT"};

// the forge hangs its skies anywhere in the volume. moving a whole sky changes no flight in it, so each is moved to the middle of the view
// (x and y; the depth is about reach, and stays).
static void centre(Level &l) {
  float lo[2] = {l.cradle.x, l.cradle.y}, hi[2] = {lo[0], lo[1]};
  auto cover = [&](V3 p, float r) {
    lo[0] = std::fmin(lo[0], p.x - r), hi[0] = std::fmax(hi[0], p.x + r), lo[1] = std::fmin(lo[1], p.y - r), hi[1] = std::fmax(hi[1], p.y + r);
  };
  for (const Body &b : l.bodies) cover(b.pos, b.orbitR), cover(b.sol, b.orbitR);
  for (V3 s : l.stars) cover(s, 0);
  for (const Gate &g : l.gates) cover(g.a, 0), cover(g.b, 0);
  float up = kCentre.y + 0.05f - (lo[1] + hi[1]) / 2;
  const float hand = l.cradle.y - std::fmax(0.0f, l.throwV.y) / kPullGain;  // the lowest the solution takes the hand
  up = std::fmax(up, kLap - hand);
  const V3 by = {-(lo[0] + hi[0]) / 2, up, 0};
  l.cradle = l.cradle + by;
  for (Body &b : l.bodies) b.pos = b.pos + by, b.sol = b.sol + by;
  for (V3 &s : l.stars) s = s + by;
  for (Gate &g : l.gates) g.a = g.a + by, g.b = g.b + by;
}

const std::vector<Level> &levels() {
  static const std::vector<Level> all = [] {
    std::vector<Level> l = {
#include "levels.inc"
    };
    for (Level &x : l) centre(x);
    return l;
  }();
  return all;
}

}  // namespace orbit
