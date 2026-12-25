// make test. physics, every level, and the whole game loop played by the Bot through its hands.
#include <cstdio>
#include <random>

#include "../game/intro.h"
#include "../game/play.h"
using namespace orbit;

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static int count(const std::vector<play::Event> &e, play::Event::Kind k) { int n = 0; for (auto &x : e) n += x.kind == k; return n; }

int main() {
  // 1. a circle stays a circle for two minutes (the Orrery's music depends on it)
  {
    Level l{};
    Body b; b.pos = kCentre; l.bodies = {b};
    Flight f; f.p = kCentre + V3{0.35f, 0, 0}; f.v = {0, std::sqrt(kGravity / 0.35f), 0};
    float lo = 9, hi = 0;
    while (f.t < 120 && f.state == Flight::Flying) step(l, l.bodies, f, 200), lo = std::min(lo, len(f.p - kCentre)), hi = std::max(hi, len(f.p - kCentre));
    CHECK(f.t >= 119 && lo > 0.33f && hi < 0.37f, "orbit drifts: %.3f..%.3f at %.0f s", lo, hi, f.t);
  }
  // 2. falling straight in burns; flying straight out is lost
  {
    Level l{};
    Body b; b.pos = kCentre; l.bodies = {b};
    Flight f; f.p = kCentre + V3{0.4f, 0, 0};
    fly(l, l.bodies, f);
    CHECK(f.state == Flight::Burnt, "state %d", f.state);
    Flight g; g.p = kCentre + V3{0.4f, 0, 0}; g.v = {2.2f, 0, 0};
    fly(l, l.bodies, g);
    CHECK(g.state == Flight::Lost, "state %d", g.state);
  }
  // 3. every level: solvable, forgiving enough, needs its gravity
  CHECK(levels().size() == kWorlds * kPerWorld, "%zu levels", levels().size());
  std::mt19937 rng(7);
  std::normal_distribution<float> n(0, 1);
  for (size_t i = 0; i < levels().size(); i++) {
    const Level &l = levels()[i];
    const auto bodies = solvedBodies(l);
    Flight f; f.p = l.cradle, f.v = l.throwV;
    CHECK(fly(l, bodies, f), "%zu %s: known throw fails", i, l.name);
    // in the middle of the view, and within reach: the cradle always, the suns that are to be carried
    float lo = 9, hi = -9;
    for (V3 s : l.stars) lo = std::fmin(lo, s.x), hi = std::fmax(hi, s.x);
    for (const Body &b : l.bodies) lo = std::fmin(lo, b.pos.x), hi = std::fmax(hi, b.pos.x);
    CHECK(lo > -0.75f && hi < 0.75f && std::fabs(lo + hi) < 0.75f, "%zu %s off centre: %.2f..%.2f", i, l.name, lo, hi);
    CHECK(std::fabs(l.cradle.x) < 0.6f && l.cradle.y > 0.8f && l.cradle.y < 1.75f, "%zu %s cradle at %.2f %.2f", i, l.name, l.cradle.x, l.cradle.y);
    for (const Body &b : l.bodies)
      if (b.movable) CHECK(len(b.sol - V3{0, 1.4f, 0}) < 1.1f && len(b.pos - V3{0, 1.4f, 0}) < 1.1f, "%zu %s sun out of reach", i, l.name);
    CHECK(l.cradle.y - l.throwV.y / kPullGain > kLap - 0.01f, "%zu %s: the hand goes down to %.2f, into a lap", i, l.name, l.cradle.y - l.throwV.y / kPullGain);
    CHECK(len(l.throwV) <= kMaxSpeed && l.throwV.x == l.throwV.x, "%zu speed", i);
    Flight s; s.p = l.cradle, s.v = l.throwV;
    CHECK(!fly(l, {}, s), "%zu %s: solved without gravity", i, l.name);
    int ok = 0;
    for (int k = 0; k < 300; k++) {
      const float v = len(l.throwV);
      Flight q; q.p = l.cradle;
      q.v = (unit(l.throwV) + V3{n(rng), n(rng), n(rng)} * 0.028f) * (v * (1 + 0.04f * n(rng)));
      if (l.bodies[0].kind == Body::Pulsar) q.sky = 0.05f * n(rng);
      ok += fly(l, bodies, q);
    }
    CHECK(ok >= 75, "%zu %s: only %d%% of near misses work", i, l.name, ok / 3);
    std::printf("%2zu %-18s stars %zu  forgives %3d%%  first try %.1f s%s\n", i, l.name, l.stars.size(), ok / 3, f.t, i % 6 == 5 ? "\n" : "");
    // 4. the same through the hands, at the console's frame rate and an uneven one
    for (float dt : {1 / 60.0f, 1 / 47.0f}) {
      play::Play p;
      p.start(l);
      play::Bot bot(l);
      std::vector<play::Event> e;
      for (float t = 0; t < bot.launchTime() + kLife / play::kSlow && !p.solved(); t += dt) {
        play::Hand h[2];
        bot.hands(t, h);
        p.update(dt, h, e);
      }
      CHECK(p.solved() && p.throws == 1, "%zu %s: bot at %.0f Hz: solved %d, %d throws", i, l.name, 1 / dt, p.solved(), p.throws);
      CHECK(count(e, play::Event::Nova) == (l.bodies[0].kind == Body::Giant), "%zu novas", i);
      CHECK(count(e, play::Event::Star) == (int)l.stars.size() && count(e, play::Event::Solved) == 1, "%zu events", i);
    }
  }
  // 4b. nobody has to reach: every sky with the hands resting low at the sides, each movement half as long, and buttons tapped instead of held
  for (size_t i = 0; i < levels().size(); i++) {
    const Level &l = levels()[i];
    int movable = 0;
    for (const Body &b : l.bodies) movable += b.movable;
    play::Play p;
    p.start(l), p.pull = 2, p.tap = true;
    play::Bot bot(l);
    std::vector<play::Event> e;
    play::Hand was[2];
    V3 base[2], rest[2] = {{-0.35f, 0.85f, -0.10f}, {0.35f, 0.85f, -0.10f}}, at[2] = {rest[0], rest[1]};
    float far = 0;
    for (float t = 0; t < bot.launchTime() + kLife / play::kSlow && !p.solved(); t += 1 / 60.0f) {
      play::Hand h[2], g[2];
      bot.hands(t, h);
      for (int c = 0; c < 2; c++) {
        const bool now = c ? h[c].trigger : h[c].grip, before = c ? was[c].trigger : was[c].grip;
        if (now && !before) base[c] = h[c].pos, at[c] = c || movable == 1 ? rest[c] : h[c].pos;  // with two suns to choose from, the hand goes to the one meant
        g[c].tracked = true, g[c].pos = now || before ? at[c] + (h[c].pos - base[c]) * 0.5f : at[c];
        if (now || before) far = std::max(far, len(g[c].pos - at[c]));
        (c ? g[c].trigger : g[c].grip) = now != before;
        was[c] = h[c];
      }
      p.update(1 / 60.0f, g, e);
    }
    CHECK(p.solved() && p.throws == 1, "%zu %s: not without reaching: solved %d, %d throws", i, l.name, p.solved(), p.throws);
    CHECK(movable || far < 0.20f, "%zu %s: the hand still moves %.2f m", i, l.name, far);
  }
  // a button held since the menu takes nothing until it is pressed again
  for (bool tap : {false, true}) {
    play::Play p;
    p.start(levels()[0]), p.tap = tap;
    std::vector<play::Event> e;
    play::Hand h[2];
    h[1].tracked = h[1].trigger = true;
    p.settle(h), p.update(1 / 60.0f, h, e);
    CHECK(p.holder < 0, "the menu's press took a comet");
    h[1].trigger = false, p.update(1 / 60.0f, h, e), h[1].trigger = true, p.update(1 / 60.0f, h, e);
    CHECK(p.holder == 1, "a fresh press must take it");
    h[1].trigger = false, p.update(1 / 60.0f, h, e);
    CHECK((p.holder == 1) == tap, "tap keeps hold, hold lets go");
  }
  // a comet let go on another beat of the pulsar flies the same; off the beat it does not
  for (size_t i = 36; i < 42; i++) {
    const Level &l = levels()[i];
    const float beat = 3.14159265f / std::fabs(l.bodies[0].orbitW);
    Flight a; a.p = l.cradle, a.v = l.throwV, a.sky = 5 * beat;
    CHECK(fly(l, l.bodies, a), "%zu %s: fails five beats later", i, l.name);
    Flight b; b.p = l.cradle, b.v = l.throwV, b.sky = beat / 2;
    CHECK(!fly(l, l.bodies, b), "%zu %s: timing does not matter", i, l.name);
  }
  // true pairs: their middle stands still, they keep their distance, and gravity alone would hold them on the same circles
  for (size_t i = 27; i < 30; i++) {
    const Body &a = levels()[i].bodies[0], &b = levels()[i].bodies[1];
    const float d = a.orbitR + b.orbitR;
    CHECK(b.orbitR > 0 && std::fabs(a.mass * a.orbitR - b.mass * b.orbitR) < 1e-3f, "%zu not balanced", i);
    for (float t : {0.0f, 0.7f, 3.1f}) CHECK(std::fabs(len(bodyAt(a, t) - bodyAt(b, t)) - d) < 1e-3f, "%zu apart", i);
    CHECK(std::fabs(a.orbitW * a.orbitW * a.orbitR - kGravity * b.mass / (d * d)) < 0.02f * kGravity * b.mass / (d * d), "%zu not Kepler", i);
  }
  // supergiants: the blast comes while the comet flies, and without it the throw fails
  for (size_t i = 48; i < 54; i++) {
    const Level &l = levels()[i];
    Flight f; f.p = l.cradle, f.v = l.throwV;
    CHECK(fly(l, l.bodies, f) && f.t > l.bodies[0].fuse, "%zu %s: over before the blast", i, l.name);
    std::vector<Body> calm = l.bodies;
    calm[0].fuse = 99;
    Flight g; g.p = l.cradle, g.v = l.throwV;
    CHECK(!fly(l, calm, g), "%zu %s: the blast does not matter", i, l.name);
  }
  // a hooped sun has to be moved: the sky says so until it is, then marks the place, and helps it in
  for (size_t i = 0; i < levels().size(); i++) {
    const Level &l = levels()[i];
    play::Play p; p.start(l);
    std::vector<play::Event> e; play::Hand h[2]; h[0].tracked = true, h[0].pos = {-0.2f, 0.8f, -0.2f};
    int hooped = 0;
    for (const Body &b : l.bodies) hooped += b.movable;
    CHECK(p.sunWaits() == (hooped > 0), "%zu %s", i, l.name);
    if (!hooped) continue;
    Flight left; left.p = l.cradle, left.v = l.throwV;
    CHECK(!fly(l, l.bodies, left), "%zu %s: won without moving the sun", i, l.name);
    for (int k = 0; k < (int)p.bodies.size(); k++) CHECK(!p.showsPlace(k), "%zu: told too soon", i);
    p.throws = play::kPlaceAfter;
    for (int n = 0; n < hooped; n++) {
      h[0].grip = true, p.update(1 / 60.0f, h, e);
      const int k = p.sunIn[0];
      CHECK(k >= 0 && (p.showsPlace(k) || n), "%zu: no place shown", i);
      if (k < 0) break;
      h[0].pos = h[0].pos + p.bodies[k].sol - p.bodies[k].pos + V3{0.04f, 0.03f, 0}, p.update(1 / 60.0f, h, e);
      h[0].grip = false, p.update(1 / 60.0f, h, e);
      CHECK(len(p.bodies[k].pos - p.bodies[k].sol) < 1e-4f && !p.showsPlace(k), "%zu: did not settle", i);
      h[0].pos = {-0.2f, 0.8f, -0.2f};
      for (int j = 0; j < (int)p.bodies.size(); j++) if (p.showsPlace(j)) h[0].pos = p.bodies[j].pos;  // the next one, if there is one
    }
    CHECK(!p.sunWaits(), "%zu %s: still asks", i, l.name);
    Flight f; f.p = l.cradle, f.v = l.throwV;
    CHECK(fly(l, p.bodies, f), "%zu %s: the marked place does not win", i, l.name);
  }
  // 5. hands: nothing far from the cradle, a tiny pull cancels, a miss puts the stars back to sleep, suns lock
  {
    play::Play p;
    const Level &l = levels()[12];
    p.start(l);
    std::vector<play::Event> e;
    play::Hand h[2];
    h[1].tracked = h[0].tracked = true;
    auto run = [&](float t) { for (; t > 0; t -= 1 / 60.0f) p.update(1 / 60.0f, h, e); };
    h[1].pos = l.cradle + V3{0, -0.4f, 0}; h[1].trigger = true; run(0.1f);
    CHECK(p.holder == 1 && p.aim.empty(), "a comet must come to a hand anywhere, and not pull by itself");
    h[1].trigger = false; run(0.1f);
    h[1].pos = l.cradle; h[1].trigger = true; run(0.1f); h[1].trigger = false; run(0.1f);
    CHECK(count(e, play::Event::Cancel) == 2 && p.throws == 0, "tiny pull launched");
    h[1].trigger = true; run(0.1f); h[1].pos = l.cradle + V3{0.2f, 0, 0.2f} * (l.cradle.x < p.bodies[0].pos.x ? 1 : -1); run(0.1f);
    CHECK(!p.aim.empty(), "no preview");
    h[1].trigger = false; run(0.2f);
    CHECK(p.throws == 1 && p.comets.size() == 1, "no comet");
    h[0].pos = p.bodies[0].pos; h[0].grip = true; run(0.05f);
    CHECK(p.comets.empty() && p.sunIn[0] == 0, "taking a sun must call the comet back");
    h[0].pos = {9, 9, 9}; run(0.05f);
    CHECK(p.bodies[0].pos.x <= 0.9f && p.bodies[0].pos.y <= 2.0f, "sun out of reach");
    for (float a : p.litAt) CHECK(a < 0, "star still lit");
    // help grows with the misses, until holding the known throw shows every star touched, on every level without moved suns
    CHECK(p.previewTime() < 1.5f, "too much help at once");
    CHECK(play::Play().previewTime() <= 1.0f, "too much help at first");
    for (size_t i = 0; i < levels().size(); i++) {
      const Level &m = levels()[i];
      if (m.bodies[0].movable || m.bodies[0].kind == Body::Pulsar) continue;
      play::Play q;
      q.start(m), q.throws = 11;
      play::Hand g[2];
      std::vector<play::Event> v;
      g[1].tracked = true, g[1].pos = m.cradle, g[1].trigger = true, q.update(1 / 60.0f, g, v);
      g[1].pos = m.cradle - m.throwV * (1 / kPullGain), q.update(1 / 60.0f, g, v);
      CHECK(q.aimLit == (1u << m.stars.size()) - 1, "%zu %s: the shown path misses a star", i, m.name);
      CHECK(count(v, play::Event::Aimed) == 1, "%zu aimed events", i);
      CHECK(q.aimGaps.empty(), "%zu: a gap to a star that is touched", i);
      // a little off: every star is either touched or, when the way passes near, tied to it by the true shortest line
      g[1].pos = g[1].pos + V3{0.02f, 0.015f, 0}, q.update(1 / 60.0f, g, v);
      for (const play::Play::Gap &a : q.aimGaps) {
        float d = 9;
        for (V3 w : q.aim) d = std::min(d, len(w - a.star));
        CHECK(std::fabs(len(a.star - a.way) - a.d) < 1e-4f && a.d <= d + 1e-4f && a.d > d - 0.03f && a.d > kStarReach - 0.012f, "%zu: gap %.3f, nearest point %.3f", i, a.d, d);
      }
    }
  }
  // 6. the Orrery: suns made and dropped, a comet in orbit keeps singing, never more than the maximum
  {
    play::Play p;
    p.startOrrery();
    std::vector<play::Event> e;
    play::Hand h[2];
    h[0].tracked = h[1].tracked = true;
    auto run = [&](float t) { for (; t > 0; t -= 1 / 60.0f) p.update(1 / 60.0f, h, e); };
    for (int i = 0; i < 20; i++) {
      h[1].pos = {0.35f, 1.35f, -0.85f}; h[1].trigger = true; run(0.05f);
      h[1].pos = h[1].pos - V3{0, 1.0f / play::kPullGain, 0}; run(0.05f); h[1].trigger = false; run(0.05f);
    }
    CHECK((int)p.comets.size() <= play::kMaxComets, "%zu comets", p.comets.size());
    e.clear(); run(30);
    CHECK(count(e, play::Event::Note) > 60, "%d notes in 30 s", count(e, play::Event::Note));
    for (int i = 0; i < 6; i++) { h[0].pos = {-0.6f + 0.2f * i, 1.7f, -0.5f}; h[0].grip = true; run(0.05f); h[0].grip = false; run(0.05f); }
    CHECK((int)p.bodies.size() == play::kMaxSuns, "%zu suns", p.bodies.size());
    for (int i = 0; i < 8; i++) { h[0].pos = p.bodies.back().pos; h[0].grip = true; run(0.05f); h[0].pos.y = 0.3f; run(0.05f); h[0].grip = false; run(0.05f); }
    CHECK(p.bodies.size() == 1, "%zu suns left, must keep one", p.bodies.size());
  }
  // 7. the opening: the comet's way has no jumps, never comes into the face, is at each letter on its note, and the film is under 30 s
  {
    const float width = 2.2f;
    float near = 9, fastest = 0;
    for (float t = 0; t < intro::kEnd; t += 0.005f) {
      const V3 p = intro::comet(t, width), q = intro::comet(t + 0.005f, width);
      near = std::min(near, len(p - V3{0, 1.6f, 0})), fastest = std::max(fastest, len(q - p) / 0.005f);
      if (t > intro::kIgnite - 1.5f && t < intro::kIgnite + 1.5f) CHECK(len(p - intro::kSun) > 0.3f, "through the sun at %.2f", t);
    }
    CHECK(near > 0.35f && near < 0.7f, "passes the head at %.2f m", near);
    CHECK(fastest < 6, "%.1f m/s: a jump", fastest);
    for (int i = 0; i < intro::kLetters; i++) CHECK(std::fabs(intro::comet(intro::letterAt(i), width).x - intro::letterX(i, width)) < 0.06f, "letter %d missed", i);
    CHECK(intro::kEnd < 30, "%.1f s", intro::kEnd);
    std::printf("the opening: %.1f s, passes %.2f m from the head\n", intro::kEnd, near);
  }
  std::printf(failures ? "%d FAILED\n" : "all passed\n", failures);
  return failures != 0;
}
