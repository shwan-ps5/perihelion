// Invents the puzzles: random skies, one random throw through each, stars hung along its path. Keeps, per slot, the candidate that best fits
// the difficulty wanted. Prints core/levels.inc. usage: forge [seconds per slot] [seed] [first slot] [end slot]
// A slot's level must: be solved by the known throw; still be solved by `forgive` of slightly wrong throws (a hand's error: 2.3 deg, 4 %);
// not be solved by a straight line, nor without the thing its world is about, nor (movable suns) with the suns left where they start.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <string>
#include <thread>

#include "../core/orbit.h"
using namespace orbit;

using Rng = std::mt19937;
static float uni(Rng &r, float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); }
static float gauss(Rng &r, float s) { return std::normal_distribution<float>(0, s)(r); }
static V3 dir(Rng &r) { return unit({gauss(r, 1), gauss(r, 1), gauss(r, 1)}); }
static bool inside(V3 p) { return std::fabs(p.x) < 0.85f && p.y > 0.85f && p.y < 1.95f && p.z > -1.5f && p.z < -0.42f; }

static bool solves(const Level &l, const std::vector<Body> &b, V3 v, float sky = 0) {
  Flight f;
  f.p = l.cradle, f.v = v, f.sky = sky;
  return fly(l, b, f);
}
static V3 shaky(Rng &r, V3 v) {
  const float s = len(v);
  return (unit(v) + V3{gauss(r, 0.028f), gauss(r, 0.028f), gauss(r, 0.028f)}) * (s * (1 + gauss(r, 0.04f)));
}

struct Want { int stars; float forgive, turn; bool pair = false, gas = false; float find = 0; };  // find: at least this share of rough throws lights all (0: do not ask)

// how hard the throw is to find, not to repeat: rough throws at the nearest star, any strength; the share that lights all (as tools/find.cpp)
static float findable(Rng &r, const Level &l, const std::vector<Body> &b, int n) {
  V3 near = l.stars[0];
  for (V3 s : l.stars) if (len(s - l.cradle) < len(near - l.cradle)) near = s;
  const V3 d = unit(near - l.cradle);
  int ok = 0;
  for (int i = 0; i < n; i++) ok += solves(l, b, unit(d + V3{gauss(r, 0.22f), gauss(r, 0.22f), gauss(r, 0.22f)}) * uni(r, 0.4f, 2.2f));
  return (float)ok / n;
}

static bool candidate(Rng &r, int world, const Want &w, Level &l, float &score) {
  l = Level();
  l.cradle = {uni(r, -0.3f, 0.3f), uni(r, 1.05f, 1.4f), uni(r, -0.55f, -0.45f)};
  auto place = [&](float x, float y, float z0, float z1) { return V3{uni(r, -x, x), uni(r, 1.35f - y, 1.35f + y), uni(r, z0, z1)}; };
  auto add = [&](float m) { Body b; b.pos = b.sol = place(0.45f, 0.3f, -1.15f, -0.75f); b.mass = m; l.bodies.push_back(b); return (int)l.bodies.size() - 1; };
  if (world == 0) add(uni(r, 0.8f, 1.5f));
  if (world == 1) add(uni(r, 0.6f, 1.3f)), add(uni(r, 0.6f, 1.3f));
  if (world == 2) {
    const int n = w.stars > 3 ? 2 : 1;
    for (int i = 0; i < n; i++) {
      Body &b = l.bodies[add(uni(r, 0.8f, 1.3f))];
      b.sol = {uni(r, -0.45f, 0.45f), uni(r, 1.05f, 1.6f), uni(r, -0.95f, -0.65f)};
      b.pos = {uni(r, -0.5f, 0.5f), uni(r, 1.05f, 1.6f), uni(r, -0.85f, -0.65f)};
      b.movable = i == 0 || w.forgive < 0.45f;
      if (!b.movable) b.pos = b.sol;
      if (b.movable && len(b.sol - b.pos) < 0.25f) return false;
    }
  }
  if (world == 3) add(uni(r, 0.7f, 1.2f)), add(-uni(r, 0.5f, 1.0f));
  if (world == 4 && w.pair) {
    const int a = add(uni(r, 0.6f, 1.2f)), b = add(uni(r, 0.4f, 1.0f));
    l.bodies[b].pos = l.bodies[b].sol = l.bodies[a].pos;
    pairUp(l.bodies[a], l.bodies[b], uni(r, 0.32f, 0.50f), uni(r, 0, 6.28f), r() & 1 ? 1 : -1);
  } else if (world == 4) {
    add(uni(r, 0.7f, 1.2f));
    Body &b = l.bodies[add(uni(r, 0.4f, 0.9f))];
    b.orbitR = uni(r, 0.12f, 0.3f), b.orbitW = uni(r, 1.0f, 2.4f) * (r() & 1 ? 1 : -1), b.phase = uni(r, 0, 6.28f);
  }
  if (world == 5) {
    add(uni(r, 0.7f, 1.2f));
    if (w.stars > 4) add(uni(r, 0.4f, 0.9f));
    Gate g{place(0.6f, 0.4f, -1.3f, -0.7f), place(0.6f, 0.4f, -1.3f, -0.7f)};
    if (len(g.a - g.b) < 0.55f) return false;
    l.gates.push_back(g);
  }
  if (world == 6) {
    Body &p = l.bodies[add(uni(r, 0.8f, 1.3f))];
    p.kind = Body::Pulsar, p.orbitW = uni(r, 1.3f, 2.1f) * (r() & 1 ? 1 : -1), p.phase = uni(r, 0, 3.14159f);
    if (w.stars > 3) add(uni(r, 0.5f, 1.0f));
  }
  if (world == 7) {
    l.bodies[add(uni(r, 1.7f, 2.4f))].kind = Body::Hole;
    if (w.stars > 3) add(uni(r, 0.5f, 1.1f));
  }
  if (world == 8) {
    Body &g = l.bodies[add(uni(r, 1.3f, 2.2f))];
    g.kind = Body::Giant, g.fuse = uni(r, 0.4f, 1.2f);
    if (w.stars > 3) add(uni(r, 0.4f, 0.9f));
  }
  std::vector<Body> bodies = solvedBodies(l);
  // nothing in anything else's way, whichever place a sun is in
  std::vector<std::pair<V3, float>> things = {{l.cradle, 0.1f}};
  for (const Gate &g : l.gates) things.push_back({g.a, 0.12f}), things.push_back({g.b, 0.12f});
  for (const Body &b : l.bodies)
    if (!(w.pair && &b == &l.bodies[1])) things.push_back({b.pos, 0.1f + (w.pair ? std::max(b.orbitR, l.bodies[1].orbitR) : b.kind == Body::Giant ? 0.09f : b.orbitR)});
  for (size_t i = 0; i < things.size(); i++)
    for (size_t j = 0; j < i; j++)
      if (len(things[i].first - things[j].first) < things[i].second + things[j].second) return false;
  for (const Body &b : bodies)
    if (len(b.pos - l.cradle) < 0.24f) return false;

  const V3 aim = unit(bodies[0].pos + dir(r) * 0.35f - l.cradle);
  l.throwV = aim * uni(r, 0.55f, 1.75f);
  Flight f;
  f.p = l.cradle, f.v = l.throwV;
  std::vector<V3> path;
  fly(l, bodies, f, &path, 8, 6.5f);  // a point every 1/60 s
  size_t n = 0;
  while (n < path.size() && inside(path[n])) n++;
  if (n < 70) return false;
  // how much the way bends (rad), and where it jumped
  float turn = 0, length = 0;
  std::vector<float> at = {0}, bent = {0};
  int jumps = 0;
  for (size_t i = 1; i < n; i++) {
    const V3 a = path[i] - path[i - 1];
    if (len(a) > 0.2f) jumps++;
    else {
      length += len(a);
      if (i > 1 && len(path[i - 1] - path[i - 2]) < 0.2f) turn += std::acos(std::min(1.0f, std::max(-1.0f, dot(unit(a), unit(path[i - 1] - path[i - 2])))));
    }
    at.push_back(length), bent.push_back(turn);
  }
  if (world == 5 && !jumps) return false;
  if (world == 7) {  // the point of a hole is to pass it close
    float close = 9;
    for (size_t i = 0; i < n; i++) close = std::min(close, len(path[i] - bodies[0].pos));
    if (close > 0.20f) return false;
  }
  if (world == 8) {  // through the gas in some, and in all of them the blast must catch the comet in flight
    if (n < bodies[0].fuse * 60 + 30) return false;
    float close = 9;
    for (size_t i = 0; i < n && i < bodies[0].fuse * 60; i++) close = std::min(close, len(path[i] - bodies[0].pos));
    if (w.gas && close > 0.14f) return false;
  }
  if (turn < w.turn) return false;
  // use just as much of the path as gives the bend wanted, so the early levels stay short
  size_t end = 0;
  while (end + 1 < n && (bent[end] < w.turn * 1.35f || at[end] < 0.3f + 0.24f * w.stars || (world == 8 && end < bodies[0].fuse * 60 + 24))) end++;
  const float total = at[end], first = 0.28f;
  if (total < first + 0.2f * (w.stars - 1)) return false;
  for (int s = 0; s < w.stars; s++) {
    const float want = w.stars == 1 ? total : first + (total - first) * s / (w.stars - 1);
    size_t i = 0;
    while (i < end && at[i] < want) i++;
    l.stars.push_back(path[i]);
  }
  for (size_t i = 0; i < l.stars.size(); i++) {
    if (!inside(l.stars[i]) || len(l.stars[i] - l.cradle) < 0.2f) return false;
    for (size_t j = 0; j < i; j++)
      if (len(l.stars[i] - l.stars[j]) < 0.2f) return false;
    for (const Body &b : l.bodies)
      if (b.kind == Body::Giant ? len(l.stars[i] - b.pos) < 0.17f : len(l.stars[i] - b.pos) < bodyRadius(b) + b.orbitR + 0.075f || len(l.stars[i] - b.sol) < bodyRadius(b) + b.orbitR + 0.075f) return false;
    for (const Gate &g : l.gates)
      if (len(l.stars[i] - g.a) < 0.17f || len(l.stars[i] - g.b) < 0.17f) return false;
  }
  if (!solves(l, bodies, l.throwV)) return false;
  // in the order they are woken
  Flight o;
  o.p = l.cradle, o.v = l.throwV;
  std::vector<V3> order;
  const uint32_t all = (1u << l.stars.size()) - 1;
  while (o.state == Flight::Flying && o.lit != all) {
    step(l, bodies, o);
    if (o.lastStar >= 0) order.push_back(l.stars[o.lastStar]);
  }
  l.stars = order;
  int ok = 0;
  const int tries = 160;
  for (int i = 0; i < 24; i++) ok += solves(l, bodies, shaky(r, l.throwV), world == 6 ? gauss(r, 0.05f) : 0);
  if (std::fabs(ok / 24.0f - w.forgive) > 0.3f) return false;
  for (int i = 24; i < tries; i++) ok += solves(l, bodies, shaky(r, l.throwV), world == 6 ? gauss(r, 0.05f) : 0);
  const float forgive = (float)ok / tries;
  // is the idea of the world needed?
  auto anyone = [&](const std::vector<Body> &b, const Level &x, int n) {
    int hits = 0;
    for (int i = 0; i < n; i++) hits += solves(x, b, unit(unit(l.stars[0] - l.cradle) + dir(r) * 0.6f) * uni(r, 0.4f, 2.0f));
    return hits;
  };
  if (anyone({}, l, 250)) return false;
  if (world == 1 || world == 3 || world == 4) {
    std::vector<Body> less = {bodies[0]};
    if (anyone(less, l, 400)) return false;
  }
  if (world == 2 && anyone(l.bodies, l, 900)) return false;
  if (world == 6) {  // the beam must do some of the work
    const float beat = 3.14159265f / std::fabs(bodies[0].orbitW);
    for (float late : {0.25f, 0.5f, 0.75f})  // and the moment must matter
      if (solves(l, bodies, l.throwV, beat * late)) return false;
    std::vector<Body> dull = bodies;
    dull[0].kind = Body::Plain, dull[0].mass = bodies[0].mass;
    if (anyone(dull, l, 500) || solves(l, dull, l.throwV)) return false;
  }
  if (w.pair) {  // the dance must matter: the same two suns standing still will not do
    std::vector<Body> still = bodies;
    for (Body &b : still) b.pos = bodyAt(b, 0), b.orbitR = 0;
    if (solves(l, still, l.throwV) || anyone(still, l, 200)) return false;
  }
  if (world == 8) {  // so must the blast
    std::vector<Body> calm = bodies;
    calm[0].fuse = 99;
    if (solves(l, calm, l.throwV) || anyone(calm, l, 200) > 1) return false;
  }
  if (world == 5) {
    Level shut = l;
    shut.gates.clear();
    if (anyone(bodies, shut, 400)) return false;
  }
  if (w.find > 0 && (findable(r, l, bodies, 400) < w.find * 0.5f || findable(r, l, bodies, 5000) < w.find)) return false;
  // wide, in front, and as hard as asked
  V3 lo = l.stars[0], hi = lo;
  for (V3 s : l.stars) lo = {std::min(lo.x, s.x), std::min(lo.y, s.y), std::min(lo.z, s.z)}, hi = {std::max(hi.x, s.x), std::max(hi.y, s.y), std::max(hi.z, s.z)};
  score = -6 * std::fabs(forgive - w.forgive) + (hi.x - lo.x) + 0.8f * (hi.y - lo.y) + 0.5f * (hi.z - lo.z) + 0.08f * std::min(turn, 9.0f);
  return true;
}

int main(int argc, char **argv) {
  const double seconds = argc > 1 ? std::atof(argv[1]) : 6;
  const unsigned seed = argc > 2 ? std::atoi(argv[2]) : 1;
  static const char *names[54] = {"The Lamp", "The Ladle", "The Kite", "The Sickle", "The Heron", "The Open Door",
                                  "The Bridge", "The Twins", "The Scales", "The Knot", "The Moth", "The Two Sisters",
                                  "The Crook", "The Lost Lamb", "The Fold", "The Well", "The Drover", "The Long Way Home",
                                  "The Hare", "The Shut Eye", "The Fern", "The Ghost Ship", "The Thorn", "The Quiet One",
                                  "The Pendulum", "The Mill", "The Cuckoo", "The Escapement", "The Waltz", "The Last Tram",
                                  "The Keyhole", "The Rabbit", "The Mirror", "The Needle", "The Ferryman", "The Far Door",
                                  "The Wick", "The Keeper", "The Foghorn", "The Metronome", "The Long Sweep", "The Storm Glass",
                                  "The Whirlpool", "The Skater", "The Drain", "The Eye", "The Long Fall", "The Last Step",
                                  "The Bellows", "The Old King", "The Ember", "The Long Goodbye", "The Chrysalis", "Perihelion"};
  std::vector<Level> best(54);
  std::vector<float> score(54, -1e9f);
  const int from = argc > 3 ? std::atoi(argv[3]) : 0, to = argc > 4 ? std::atoi(argv[4]) : 54;  // only these slots: keep the others
  std::atomic<int> next{from};
  auto work = [&] {
    for (int k; (k = next++) < to;) {
      const int world = k / 6, i = k % 6;
      Want w;
      w.stars = world == 0 ? (i < 2 ? 2 : i < 5 ? 3 : 4) : 3 + (i > 1) + (i > 4);
      w.forgive = (world == 0 ? 0.92f : 0.80f) - 0.075f * i - (world > 2 ? 0.05f : 0);
      w.turn = 0.7f + 0.38f * i + 0.18f * world;
      w.pair = world == 4 && i >= 3, w.gas = world == 8 && i % 2 == 1;
      if (w.pair) w.forgive += 0.12f;
      if (world == 8) w.turn = 0.5f + 0.2f * i, w.forgive -= 0.08f;
      w.find = 0.0035f;  // below this a sky is a wall, not a puzzle
      if (k == 5) w.find = 0.011f;  // the first world ends with a step, not a wall: 0.3 % took the first player 12 throws
      Rng r(seed * 1000 + k);
      long tried = 0;
      const auto t0 = std::chrono::steady_clock::now();
      while (std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < seconds) {
        Level l;
        float s;
        tried++;
        if (candidate(r, world, w, l, s) && s > score[k]) score[k] = s, best[k] = l;
      }
      std::fprintf(stderr, "%2d %-18s score %.2f of %ld\n", k, names[k], score[k], tried);
    }
  };
  std::vector<std::thread> pool;
  for (int i = 0; i < 6; i++) pool.emplace_back(work);
  for (auto &t : pool) t.join();
  std::printf("// Generated by tools/forge.cpp. Do not edit: stars lie on the path of the known throw.\n");
  auto v = [](V3 p) { char b[96]; std::snprintf(b, sizeof b, "{%.5ff, %.5ff, %.5ff}", p.x, p.y, p.z); return std::string(b); };
  int missing = 0;
  for (int k = from; k < to; k++) {
    const Level &l = best[k];
    if (l.stars.empty()) { missing++; std::fprintf(stderr, "NOTHING for %d\n", k); }
    std::printf("{\"%s\", %s, %s,\n {", names[k], v(l.cradle).c_str(), v(l.throwV).c_str());
    for (const Body &b : l.bodies) std::printf("{%s, %.4ff, %s, %s, %.4ff, %.4ff, %.4ff, Body::Kind(%d), %.4ff}, ", v(b.pos).c_str(), b.mass, b.movable ? "true" : "false", v(b.sol).c_str(), b.orbitR, b.orbitW, b.phase, (int)b.kind, b.fuse);
    std::printf("},\n {");
    for (V3 s : l.stars) std::printf("%s, ", v(s).c_str());
    std::printf("},\n {");
    for (const Gate &g : l.gates) std::printf("{%s, %s}, ", v(g.a).c_str(), v(g.b).c_str());
    std::printf("}},\n");
  }
  return missing;
}
