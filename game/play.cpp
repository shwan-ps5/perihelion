#include "play.h"

#include <algorithm>

namespace play {
using namespace orbit;

void Play::start(const Level &l) {
  const Play o = *this;
  *this = Play();
  throwing = o.throwing, preview = o.preview, pull = o.pull, tap = o.tap;
  for (int c = 0; c < 2; c++) was[c] = o.was[c], raw[c] = o.raw[c];  // a trigger still held from before must not count as pressed
  level = l, bodies = l.bodies;
  litAt.assign(l.stars.size(), -1);
}

void Play::startOrrery() {
  Level l{};
  l.name = "The Orrery", l.cradle = {0, 1.2f, -0.5f};
  Body b;
  b.pos = b.sol = {0, 1.35f, -0.85f}, b.mass = 1, b.movable = true;
  l.bodies = {b};
  start(l);
  orrery = true;
}

int noteAt(V3 p) {
  const V3 d = p - kCentre;
  return std::clamp((int)(std::sqrt(d.y * d.y + d.z * d.z) * 16), 0, 14);
}

// the sling: from the hand back through the anchor. a throw: the hand's own speed, over the last 0.08 s.
V3 Play::launchVelocity(int side, V3 hand) const {
  V3 v;
  if (!throwing) v = (anchor - held(hand)) * kPullGain;
  else if (track[side].size() > 1) {
    const auto &a = track[side].front(), &b = track[side].back();
    if (b.first > a.first) v = (b.second - a.second) * (pull / (b.first - a.first));
  }
  const float s = len(v);
  return s > kMaxSpeed ? v * (kMaxSpeed / s) : v;
}

bool Play::sunWaits() const {
  if (orrery || solved()) return false;
  for (size_t i = 0; i < bodies.size() && i < level.bodies.size(); i++)
    if (bodies[i].movable && len(bodies[i].pos - level.bodies[i].pos) < 0.03f) return true;
  return false;
}
bool Play::showsPlace(int i) const {
  return !orrery && !solved() && preview && throws >= kPlaceAfter && i < (int)level.bodies.size() && bodies[i].movable && len(bodies[i].pos - bodies[i].sol) > 1e-4f;
}

int Play::sunFor(int side, V3 hand) const {
  int best = -1;
  float d = orrery ? kGrabSun : 99;  // in a puzzle the nearest, however far. in the Orrery a grip in the open makes a new one
  for (int i = 0; i < (int)bodies.size(); i++)
    if (bodies[i].movable && i != sunIn[1 - side] && len(bodies[i].pos - hand) < d) d = len(bodies[i].pos - hand), best = i;
  return best;
}

void Play::settle(const Hand hands[2]) {
  for (int c = 0; c < 2; c++) {
    raw[c] = hands[c];
    if (holder != c) was[c].trigger = hands[c].trigger;
    if (sunIn[c] < 0) was[c].grip = hands[c].grip;
  }
}

// whole: the way ends where it ends. else it is only the first part of one, and a star nearest to its last point may yet be reached: say nothing
void Play::findGaps(const std::vector<V3> &way, uint32_t lit, bool whole, std::vector<Gap> &out) const {
  out.clear();
  for (size_t s = 0; s < level.stars.size(); s++) {
    if (lit >> s & 1) continue;
    Gap g{level.stars[s], {}, 0.35f};
    bool end = false;
    for (size_t i = 1; i < way.size(); i++) {
      const V3 a = way[i - 1], d = way[i] - a;
      const float l2 = dot(d, d);
      if (l2 > 0.04f) continue;  // through a gate
      const float u = l2 > 1e-10f ? std::clamp(dot(g.star - a, d) / l2, 0.0f, 1.0f) : 0;
      const V3 p = a + d * u;
      if (len(g.star - p) < g.d) g.d = len(g.star - p), g.way = p, end = i + 1 == way.size() && u >= 1;
    }
    if (g.d < 0.35f && (whole || !end)) out.push_back(g);
  }
}

void Play::endTry() {
  if (path.size() > 10) {
    uint32_t lit = 0;
    for (size_t i = 0; i < litAt.size(); i++) lit |= (uint32_t)(litAt[i] >= 0) << i;
    findGaps(path, lit, true, missGaps);
    ghosts.push_back(path);
    if (ghosts.size() > 3) ghosts.erase(ghosts.begin());
  }
  path.clear();
  if (!solved()) std::fill(litAt.begin(), litAt.end(), -1.0f);
}

void Play::update(float dt, const Hand hands[2], std::vector<Event> &out) {
  dt = std::min(dt, 0.1f);
  clock += dt;
  auto say = [&](Event::Kind k, int side, int index, V3 pos, float power = 1) { out.push_back({k, side, index, pos, power}); };
  for (int c = 0; c < 2; c++) {
    Hand h = hands[c];
    if (tap) {
      const bool t = h.trigger && !raw[c].trigger, g = h.grip && !raw[c].grip;
      h.trigger = holder == c ? !t : t, h.grip = sunIn[c] >= 0 ? !g : g;
    }
    raw[c] = hands[c];
    track[c].push_back({clock, h.pos});
    while (track[c].size() > 2 && clock - track[c].front().first > 0.08f) track[c].pop_front();
    const bool press = h.tracked && h.trigger && !was[c].trigger, let = !h.trigger && was[c].trigger;
    // a comet: born in the cradle (anywhere in the Orrery), let go to launch
    if (press && holder < 0 && !solved() && sunIn[c] < 0) {
      holder = c, anchor = orrery ? h.pos : level.cradle, tick = 0;
      lend = len(h.pos - anchor) < kGrabCradle ? V3{} : anchor - h.pos;  // a hand in the cradle holds the comet itself
      say(Event::Take, c, 0, anchor);
    }
    if (holder == c) {
      const V3 v = launchVelocity(c, h.pos);
      const float power = len(v) / kMaxSpeed;
      const int t = (int)(power * 10);
      if (!throwing && t != tick) tick = t, say(Event::Tick, c, t, h.pos, power);
      aim.clear(), aimGaps.clear();
      const uint32_t touched = aimLit;
      aimLit = 0;
      if (!throwing && preview && len(v) > 0.25f) {
        Flight f;
        f.p = anchor, f.v = v, f.sky = sky;
        fly(level, bodies, f, &aim, 8, previewTime());
        aimLit = f.lit;
        findGaps(aim, aimLit, f.state != Flight::Flying, aimGaps);
        if (__builtin_popcount(aimLit) > __builtin_popcount(touched)) say(Event::Aimed, c, __builtin_popcount(aimLit), h.pos);
      }
      if (let) {
        holder = -1, aim.clear(), aimGaps.clear(), aimLit = 0;
        if (len(v) < 0.25f) say(Event::Cancel, c, 0, h.pos);
        else {
          if (!orrery) endTry(), comets.clear();
          if ((int)comets.size() >= kMaxComets) comets.erase(comets.begin());
          Comet k;
          k.f.p = throwing ? held(h.pos) : anchor, k.f.v = v, k.f.sky = sky, k.hue = 0.13f * hue++;
          comets.push_back(k);
          throws++;
          say(Event::Launch, c, 0, k.f.p, power);
        }
      }
    }
    // suns: grip near one. in a puzzle they are fixed while a comet flies, so taking one calls the comet back.
    if (h.tracked && h.grip && !was[c].grip && holder != c && !solved()) {
      int best = sunFor(c, h.pos);
      if (best < 0 && orrery && (int)bodies.size() < kMaxSuns) {
        Body b;
        // what the sky has least of: a small sun, then a pulsar, then a black hole
        bool have[3] = {false, false, false};
        for (const Body &x : bodies) have[x.kind] = have[x.kind] || x.kind != Body::Plain || x.mass < 1;
        b.pos = b.sol = h.pos, b.mass = 0.7f, b.movable = true;
        if (have[0] && !have[1]) b.kind = Body::Pulsar, b.mass = 1.1f, b.orbitW = 1.5707963f;
        else if (have[0] && !have[2]) b.kind = Body::Hole, b.mass = 1.8f;
        bodies.push_back(b), best = (int)bodies.size() - 1;
      }
      if (best >= 0) {
        if (!orrery && !comets.empty()) endTry(), comets.clear();
        sunIn[c] = best, grabOffset[c] = bodies[best].pos - h.pos, grabHand[c] = h.pos;
        say(Event::SunTaken, c, best, bodies[best].pos);
      }
    }
    if (sunIn[c] >= 0) {
      Body &b = bodies[sunIn[c]];
      const V3 p = grabHand[c] + (h.pos - grabHand[c]) * pull + grabOffset[c];
      b.pos = {std::clamp(p.x, -0.9f, 0.9f), std::clamp(p.y, 0.6f, 2.0f), std::clamp(p.z, -1.5f, -0.2f)};
      if (!h.grip) {
        // let go under the sheet: it is gone (free play only, and never the last)
        if (orrery && b.pos.y < 0.72f && bodies.size() > 1) {
          say(Event::SunGone, c, sunIn[c], b.pos);
          bodies.erase(bodies.begin() + sunIn[c]);
          if (sunIn[1 - c] > sunIn[c]) sunIn[1 - c]--;
        } else {
          if (b.pos.y < 0.8f) b.pos.y = 0.8f;
          if (showsPlace(sunIn[c]) && len(b.pos - b.sol) < kPlaceSnap) b.pos = b.sol;
          say(Event::SunDropped, c, sunIn[c], b.pos);
        }
        sunIn[c] = -1;
      }
    }
    was[c] = h;
  }

  // the comets, in whole physics steps
  acc += dt * kSlow;
  trailAcc += dt;
  while (acc >= kDt) {
    acc -= kDt;
    for (const Body &b : bodies)
      if (b.kind == Body::Pulsar && std::floor(sky * std::fabs(b.orbitW) / 3.14159265f) != std::floor((sky + kDt) * std::fabs(b.orbitW) / 3.14159265f)) say(Event::Beat, -1, 0, b.pos);
    sky += kDt;
    for (Comet &k : comets) {
      if (k.f.state != Flight::Flying) continue;
      const V3 before = k.f.p;
      const float t0 = k.f.t;
      step(level, bodies, k.f, orrery ? 120 : solved() ? 1e9f : kLife);
      for (const Body &b : bodies)
        if (!blown(b, t0) && blown(b, k.f.t)) say(Event::Nova, -1, 0, b.pos);
      if (k.f.jumped) k.trail.push_back({0, -99, 0}), say(Event::Gate, -1, 0, k.f.p);
      if (orrery && (before.x < kCentre.x) != (k.f.p.x < kCentre.x)) say(Event::Note, -1, noteAt(k.f.p), k.f.p, std::min(1.0f, len(k.f.v) / 2));
      if (k.f.lastStar >= 0) {
        litAt[k.f.lastStar] = clock;
        int lit = 0;
        for (float a : litAt) lit += a >= 0;
        say(Event::Star, -1, lit, level.stars[k.f.lastStar]);
        if (lit == (int)litAt.size()) solvedAt = clock, say(Event::Solved, -1, throws, k.f.p);
      }
      if (k.f.state != Flight::Flying) {
        bool hole = false;
        for (const Body &b : bodies) hole |= b.kind == Body::Hole && len(k.f.p - bodyAt(b, k.f.t)) < bodyRadius(b) + 0.03f;
        say(k.f.state != Flight::Burnt ? Event::Lost : hole ? Event::Swallowed : Event::Burnt, -1, 0, k.f.p);
        if (!orrery) endTry();
      }
    }
  }
  while (trailAcc >= 1.0f / 60) {
    trailAcc -= 1.0f / 60;
    for (Comet &k : comets) {
      if (k.f.state == Flight::Flying) {
        k.trail.push_back(k.f.p);
        if (!orrery && !solved()) path.push_back(k.f.p);
      } else if (!k.trail.empty()) k.trail.pop_front();
      while ((int)k.trail.size() > kTrail) k.trail.pop_front();
    }
  }
  comets.erase(std::remove_if(comets.begin(), comets.end(), [](const Comet &k) { return k.f.state != Flight::Flying && k.trail.empty(); }), comets.end());
  if (busy && comets.empty()) quietAt = clock;
  busy = !comets.empty();
}

// timetable: each movable sun takes 1.6 s (reach, grip, carry, let go) with the left hand, then the right reaches the cradle, pulls and lets go.
float Bot::launchTime() const {
  float t = 0.3f;
  for (const Body &b : level.bodies) t += b.movable ? 1.6f : 0;
  t += 1.6f;
  // a pulsar: hold on until its beams are where they were for the known throw, a whole number of beats after the start
  for (const Body &b : level.bodies)
    if (b.kind == Body::Pulsar) {
      const float beat = 3.14159265f / std::fabs(b.orbitW) / kSlow;
      t = std::ceil(t / beat) * beat;
    }
  return t;
}

void Bot::hands(float t, Hand out[2]) const {
  auto mix = [](V3 a, V3 b, float u) { u = std::clamp(u, 0.0f, 1.0f), u = u * u * (3 - 2 * u); return a + (b - a) * u; };
  const V3 rest[2] = {{-0.25f, 1.0f, -0.35f}, {0.25f, 1.0f, -0.35f}};
  for (int c = 0; c < 2; c++) out[c] = Hand(), out[c].pos = rest[c], out[c].tracked = true;
  float at = 0.3f;
  V3 from = rest[0];
  for (const Body &b : level.bodies) {
    if (!b.movable) continue;
    if (t >= at && t < at + 1.6f) {
      const float u = t - at;
      out[0].pos = u < 0.5f ? mix(from, b.pos, u / 0.45f) : mix(b.pos, b.sol, (u - 0.6f) / 0.7f);
      out[0].grip = u > 0.5f && u < 1.5f;
      return;
    }
    if (t >= at + 1.6f) from = b.sol;
    at += 1.6f;
  }
  out[0].pos = mix(from, rest[0], (t - at) / 0.5f);
  const V3 back = level.cradle - level.throwV * (1 / kPullGain);
  const float u = t - at, go = launchTime() - at;
  out[1].pos = u < 0.5f ? mix(rest[1], level.cradle, u / 0.45f) : u < go + 0.2f ? mix(level.cradle, back, (u - 0.6f) / 0.7f) : mix(back, rest[1], (u - go - 0.2f) / 0.6f);
  out[1].trigger = u > 0.5f && u < go;
}

}  // namespace play
