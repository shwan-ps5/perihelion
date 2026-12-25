// Perihelion: throw comets, bend them round suns, wake the stars. The app: screens, input, sound and buzz for what play.cpp reports, the loop.
// LOOP: poll -> vr::begin -> hands (tracker -> scene) -> readNav -> screen logic -> Play::update -> events -> draw each eye -> submit.
// ! in VR only vr::submit presents: never platform::swap or the post chain (it crashed the console in Pulse).
// Desktop: mouse = right hand (left button trigger, right button grip), Q/E = away/nearer; --vr draws the headset view for --shot.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../platform/gl.h"
#include "../platform/platform.h"
#include "../platform/vr.h"
#include "../platform/vr_eyes.h"
#include "../render/render.h"
#include "intro.h"
#include "play.h"
#include "synth.h"

using orbit::V3;
#ifdef PLATFORM_PS5
#define STORAGE "/download0/"
extern "C" const size_t ps5_opengl_heap_size = 512u * 1024u * 1024u;
#else
#define STORAGE "build/"
#endif

namespace {
enum class Screen { Intro, Title, Levels, Playing, Pause, Options, Help, Credits };
Screen screen = Screen::Title, optionsFrom = Screen::Title;
play::Play game, backdrop;          // the one being played; the little sky behind the menus
int levelNo = 0, sel = 0, pageNo = 0;
bool bare = false, cover = false, filming = false;  // pictures without words (launcher art)
bool demo = false, quit = false, vrOn = false, centred = false;
bool seen = false;   // the opening film has been shown (saved)
float introT = 0;
float demoT = 0, demoEnd = 0, clockT = 0, shownAt = 0;
struct Best { int throws = 0; } best[orbit::kWorlds * orbit::kPerWorld];  // 0 = not solved
constexpr int kLevels = orbit::kWorlds * orbit::kPerWorld;
bool throwing = false, preview = true, ghosts = true, openAll = false, tap = false;
int musicVol = 7, fxVol = 9, sheet = 1, movement = 0;  // movement: 0 full, 1 less, 2 least
const float kWhite[3] = {1, 1, 1}, kGold[3] = {1.0f, 0.78f, 0.38f}, kDim[3] = {0.48f, 0.56f, 0.70f}, kSoft[3] = {0.75f, 0.82f, 0.95f}, kFaint[3] = {0.30f, 0.35f, 0.45f};
play::Hand hands[2];
render::HandPose poses[2];

// ---- progress and settings: STORAGE save.txt "p <level> <throws>" and "o <options>" ----
void save() {
  if (FILE *f = std::fopen(STORAGE "save.txt", "w")) {
    std::fprintf(f, "o %d %d %d %d %d %d %d\n", throwing, preview, ghosts, openAll, musicVol, fxVol, sheet);
    std::fprintf(f, "a %d %d\n", movement, tap);
    if (seen) std::fprintf(f, "i 1\n");
    for (int i = 0; i < kLevels; i++)
      if (best[i].throws) std::fprintf(f, "p %d %d\n", i, best[i].throws);
    std::fclose(f);
  }
}
void apply() {
  game.throwing = throwing && !demo, game.preview = preview, game.tap = tap && !demo, game.pull = demo ? 1 : 1 + 0.5f * movement;
  synth::volume(musicVol / 10.0f, fxVol / 10.0f);
}
void load() {
  if (FILE *f = std::fopen(STORAGE "save.txt", "r")) {
    char line[128];
    while (std::fgets(line, sizeof line, f)) {
      int a, b, v[7];
      if (line[0] == 'i') seen = true;
      else if (std::sscanf(line, "a %d %d", &a, &b) == 2) movement = std::clamp(a, 0, 2), tap = b;
      else if (std::sscanf(line, "p %d %d", &a, &b) == 2 && a >= 0 && a < kLevels && b > 0) best[a].throws = b;
      else if (std::sscanf(line, "o %d %d %d %d %d %d %d", v, v + 1, v + 2, v + 3, v + 4, v + 5, v + 6) == 7)
        throwing = v[0], preview = v[1], ghosts = v[2], openAll = v[3], musicVol = std::clamp(v[4], 0, 10), fxVol = std::clamp(v[5], 0, 10), sheet = std::clamp(v[6], 0, 1);
    }
    std::fclose(f);
  }
}
int solvedIn(int world) { int n = 0; for (int i = 0; i < orbit::kPerWorld; i++) n += best[world * orbit::kPerWorld + i].throws > 0; return n; }
// a world opens once three skies of the one before are lit: nobody is stuck behind one hard puzzle
bool open(int world) { return world == 0 || openAll || solvedIn(world - 1) >= 3; }

// ---- input ----
uint32_t sense = 0;
float senseX = 0, senseY = 0;
struct Nav { bool up, down, left, right, select, back, pause; };
Nav readNav() {
  static uint32_t was = 0;
  const platform::Pad p = platform::pad();
  const float x = std::fabs(senseX) > std::fabs(p.lx) ? senseX : p.lx, y = std::fabs(senseY) > std::fabs(p.ly) ? senseY : p.ly;
  const uint32_t b = p.buttons | sense;
  uint32_t now = 0;
  if ((b & platform::BTN_UP) || y < -0.6f) now |= 1;
  if ((b & platform::BTN_DOWN) || y > 0.6f) now |= 2;
  if ((b & platform::BTN_LEFT) || x < -0.6f) now |= 4;
  if ((b & platform::BTN_RIGHT) || x > 0.6f) now |= 8;
  if ((b & (platform::BTN_CROSS | platform::BTN_L2 | platform::BTN_R2)) || p.l2 > 0.5f || p.r2 > 0.5f || (!vrOn && hands[1].trigger && !demo)) now |= 16;
  if (b & (platform::BTN_CIRCLE | platform::BTN_SQUARE | platform::BTN_CREATE)) now |= 32;
  if (b & (platform::BTN_OPTIONS | platform::BTN_TRIANGLE)) now |= 64;
  const uint32_t e = now & ~was;
  was = now;
  return {(e & 1) != 0, (e & 2) != 0, (e & 4) != 0, (e & 8) != 0, (e & 16) != 0, (e & 32) != 0, (e & 64) != 0};
}
// tracker -> scene: about the recentre point, level, resting head at 1.6 m
void toScene(const float p[3], float out[3]) {
  float o[3], yaw[4];
  vr::origin(o, yaw);
  const float inv[4] = {0, -yaw[1], 0, yaw[3]}, t[3] = {p[0] - o[0], p[1] - o[1], p[2] - o[2]};
  rotate(inv, t, out);
  out[1] += 1.6f;
}
void quatToScene(const float q[4], float out[4]) {
  float o[3], yaw[4];
  vr::origin(o, yaw);
  const float inv[4] = {0, -yaw[1], 0, yaw[3]};
  qmul(inv, q, out);
}
constexpr float kTip = 0.085f;  // the pointer's hoop, ahead of the controller
void takeHand(int c, const vr::Hand &h) {
  play::Hand &o = hands[c];
  o.tracked = h.tracked;
  poses[c].shown = h.tracked;
  if (!h.tracked) { return; }  // a moment of lost tracking keeps the last pose and buttons: it must not launch a comet
  toScene(h.pos, poses[c].pos), quatToScene(h.quat, poses[c].quat);
  const float ahead[3] = {0, 0, -kTip};
  float d[3];
  rotate(poses[c].quat, ahead, d);
  o.pos = {poses[c].pos[0] + d[0], poses[c].pos[1] + d[1], poses[c].pos[2] + d[2]};
  o.trigger = h.trigger > (o.trigger ? 0.25f : 0.45f) || (h.buttons & (c ? platform::BTN_R2 : platform::BTN_L2));
  o.grip = (h.buttons & (c ? platform::BTN_R1 : platform::BTN_L1)) != 0;
}
void poseFromTip(int c) {  // desktop and demo: a pointer that aims a little up and in
  const float a = -0.35f, q[4] = {std::sin(-a / 2), 0, 0, std::cos(a / 2)};
  std::memcpy(poses[c].quat, q, sizeof q);
  const float back[3] = {0, 0, kTip};
  float d[3];
  rotate(q, back, d);
  poses[c].pos[0] = hands[c].pos.x + d[0], poses[c].pos[1] = hands[c].pos.y + d[1], poses[c].pos[2] = hands[c].pos.z + d[2];
  poses[c].shown = true;
}

// ---- what happened, as sound and touch ----
float panOf(V3 p) { return p.x / 0.8f; }
void react(const std::vector<play::Event> &events) {
  using E = play::Event;
  const int w = game.orrery ? 0 : levelNo / orbit::kPerWorld, stars = (int)game.level.stars.size();
  auto buzz = [&](int side, float k) { if (!demo) vr::haptic(side, k); };
  for (const E &e : events) switch (e.kind) {
    case E::Take: synth::play(synth::Pluck, synth::note(w, 2), 0.6f, panOf(e.pos)), buzz(e.side, 0.25f); break;
    case E::Tick: synth::play(synth::Tick, 500 + 90.0f * e.index, 0.35f, panOf(e.pos)), buzz(e.side, 0.10f + 0.03f * e.index); break;
    case E::Aimed: synth::play(synth::Pluck, synth::note(w, 4 + 2 * e.index), 0.35f, panOf(e.pos)), buzz(e.side, 0.3f); break;
    case E::Cancel: synth::play(synth::Tick, 260, 0.5f, panOf(e.pos)); break;
    case E::Launch: synth::play(synth::Whoosh, 500 + 700 * e.power, 0.5f + 0.5f * e.power, panOf(e.pos)), buzz(e.side, 0.5f + 0.4f * e.power); break;
    // the tune climbs with every star of the try; the last one lands on the octave
    case E::Star: {
      const int step = e.index == stars ? 10 : e.index == 1 ? 3 : 3 + (e.index - 1) * 2 - (e.index > 3);
      synth::play(synth::Bell, synth::note(w, step), 0.9f, panOf(e.pos)), buzz(0, 0.35f), buzz(1, 0.35f);
      break;
    }
    case E::Solved:
      for (int i = 0; i < 8; i++) synth::play(synth::Shimmer, synth::note(w, 2 + i * 2 - i / 3), 0.7f, i % 2 ? 0.5f : -0.5f, 0.35f + i * 0.13f);
      synth::play(synth::Bell, synth::note(w, 0) / 2, 0.9f, 0, 0.35f);
      buzz(0, 0.7f), buzz(1, 0.7f);
      break;
    case E::Burnt: synth::play(synth::Thud, 70, 0.9f, panOf(e.pos)), synth::play(synth::Whoosh, 260, 0.7f, panOf(e.pos)); break;
    case E::Lost: synth::play(synth::Whoosh, 180, 0.3f, panOf(e.pos)); break;
    case E::SunTaken: synth::play(synth::Pluck, synth::note(w, 0) / 2, 1, panOf(e.pos)), buzz(e.side, 0.45f); break;
    case E::SunDropped: synth::play(synth::Pluck, synth::note(w, 0) / 4, 1, panOf(e.pos)), buzz(e.side, 0.25f); break;
    case E::Beat: synth::play(synth::Beat, 55, 0.55f, panOf(e.pos)); break;
    case E::Swallowed: synth::play(synth::Thud, 34, 1.2f, panOf(e.pos)), synth::play(synth::Thud, 51, 0.7f, panOf(e.pos), 0.12f), synth::play(synth::Whoosh, 120, 0.8f, panOf(e.pos)); break;
    case E::Nova:  // a breath, a blow that rolls away, and the new star's first ring
      synth::play(synth::Thud, 40, 1.4f, panOf(e.pos)), synth::play(synth::Thud, 58, 0.8f, panOf(e.pos), 0.10f), synth::play(synth::Whoosh, 160, 1.0f, panOf(e.pos)), synth::play(synth::Whoosh, 900, 0.5f, panOf(e.pos), 0.05f);
      synth::play(synth::Shimmer, synth::note(w, 7), 0.6f, panOf(e.pos), 0.5f), buzz(0, 0.9f), buzz(1, 0.9f);
      break;
    case E::SunGone: synth::play(synth::Thud, 48, 1, panOf(e.pos)); break;
    case E::Gate: synth::play(synth::Shimmer, synth::note(w, 9), 0.9f, panOf(e.pos)), synth::play(synth::Whoosh, 1500, 0.4f, panOf(e.pos)); break;
    case E::Note: synth::play(e.pos.y > orbit::kCentre.y ? synth::Bell : synth::Pluck, synth::note(w, e.index), 0.35f + 0.4f * e.power, panOf(e.pos)); break;
  }
}

// ---- screens ----
void go(Screen s) { screen = s, sel = 0, shownAt = clockT; }
void startLevel(int n) {
  levelNo = std::clamp(n, 0, kLevels - 1);
  game.start(orbit::levels()[levelNo]);
  demoT = 0, demoEnd = 0;
  apply();
  synth::mood(levelNo / orbit::kPerWorld);
  go(Screen::Playing);
}
void startDemo() { demo = true, startLevel((int)(clockT * 7) % kLevels); }
void startIntro() { introT = 0, synth::hum(220, 0, 0), synth::mood(0), synth::volume(0, fxVol / 10.0f), go(Screen::Intro); }
void toTitle() { demo = false, synth::hum(220, 0, 0), synth::mood(0), go(Screen::Title); }

std::vector<std::string> pauseRows() {
  if (game.orrery) return {"CARRY ON", "CLEAR THE COMETS", "START AGAIN", "OPTIONS", "LEAVE"};
  return {"CARRY ON", "START THIS SKY AGAIN", "SKIP TO THE NEXT", "OPTIONS", "CHOOSE A SKY", "LEAVE"};
}
const int kOptions = 11;
std::string bar(int v) { return "< " + std::string(v, '|') + std::string(10 - v, '.') + " >"; }
std::string optionRow(int i) {
  auto on = [](const char *n, bool v) { return std::string(n) + (v ? "   ON" : "   OFF"); };
  switch (i) {
    case 0: return std::string("LAUNCH   < ") + (throwing ? "THROW" : "SLING") + " >";
    case 1: return std::string("MOVEMENT   < ") + (movement == 2 ? "LEAST" : movement ? "LESS" : "FULL") + " >";
    case 2: return std::string("BUTTONS   < ") + (tap ? "TAP" : "HOLD") + " >";
    case 3: return on("SHOW THE WAY", preview);
    case 4: return on("OLD PATHS", ghosts);
    case 5: return on("SHEET OF SPACE", sheet);
    case 6: return "MUSIC   " + bar(musicVol);
    case 7: return "SOUNDS   " + bar(fxVol);
    case 8: return on("OPEN EVERY WORLD", openAll);
    case 9: return "SEE THE OPENING AGAIN";
  }
  return "BACK";
}
const char *optionHelp(int i) {
  static const char *h[kOptions] = {"SLING: PULL BACK AND LET GO.  THROW: A REAL THROW, MUCH HARDER", "LESS: SMALLER MOVES OF THE HAND DO THE SAME.  LEAST: HALF THE WAY", "TAP: PRESS TO TAKE, PRESS AGAIN TO LET GO. NOTHING TO HOLD DOWN", "DOTS SHOW THE PATH. LINES SHOW HOW FAR IT PASSES FROM A STAR", "THIN LINES WHERE YOUR LAST THREE COMETS WENT",
                                    "THE NET BELOW, BENT BY EVERY SUN", " ", " ", "TRY ANY SKY WITHOUT SOLVING THE ONES BEFORE", "ANY BUTTON ENDS IT", " "};
  return h[i];
}
void setOption(int i, int dir) {
  auto vol = [&](int &v) { v = dir ? std::clamp(v + dir, 0, 10) : (v + 1) % 11; };
  if (i == 0) throwing = !throwing;
  if (i == 1) movement = (movement + (dir < 0 ? 2 : 1)) % 3;
  if (i == 2) tap = !tap;
  if (i == 3) preview = !preview;
  if (i == 4) ghosts = !ghosts;
  if (i == 5) sheet = !sheet;
  if (i == 6) vol(musicVol);
  if (i == 7) vol(fxVol), synth::play(synth::Bell, synth::note(0, 5), 0.8f, 0);
  if (i == 8) openAll = !openAll;
  apply(), save();
}

// the opening's sound. t0, t: the span of film since the last frame
void introSound(float t0, float t) {
  using namespace intro;
  const float width = render::textWidth("PERIHELION", kTitleEm), fx = fxVol / 10.0f;
  auto now = [&](float at) { return t0 < at && t >= at; };
  synth::volume(musicVol / 10.0f * ramp(t, kIgnite, kIgnite + 2.5f), fx);  // silence until the sun wakes
  const V3 head = {0, 1.6f, 0}, p = intro::comet(t, width), v = (p - intro::comet(t - 0.02f, width)) * 50, d = p - head;
  const float far = len(d), away = dot(v, d) / std::max(0.2f, far);  // the pitch falls as it goes by, as a passing train's does
  synth::hum((190 + 45 * std::min(4.0f, len(v))) * (1 - 0.09f * std::clamp(away, -4.0f, 4.0f)), std::min(1.1f, 0.75f / (0.35f + 0.55f * far)) * cometLight(t) * (t > kWord - 0.5f ? 0.45f : 1), std::clamp(d.x / std::max(0.4f, far), -1.0f, 1.0f));
  if (now(0.4f)) synth::play(synth::Shimmer, synth::note(0, 7), 0.45f, 0);
  if (now(kPass - 0.55f)) synth::play(synth::Whoosh, 420, 1.1f, 0.8f), synth::play(synth::Whoosh, 900, 0.7f, 0.5f, 0.35f);
  if (now(kPass)) vr::haptic(1, 0.6f);
  if (now(kIgnite)) {
    synth::play(synth::Thud, 38, 1.4f, 0), synth::play(synth::Thud, 57, 0.8f, 0, 0.08f), synth::play(synth::Whoosh, 220, 1.1f, 0), synth::play(synth::Whoosh, 700, 0.6f, 0, 0.25f);
    for (int i = 0; i < 4; i++) synth::play(synth::Shimmer, synth::note(0, i * 2 + (i > 2)), 0.6f, i % 2 ? 0.6f : -0.6f, 0.3f + 0.12f * i);
    vr::haptic(0, 0.8f), vr::haptic(1, 0.8f);
  }
  for (int i = 0; i < kLetters; i++)
    if (now(letterAt(i))) {
      const float hz = synth::note(0, kTune[i]), pan = letterX(i, 1.6f);
      synth::play(synth::Bell, hz, 0.85f, pan), synth::play(synth::Pluck, hz / 2, 0.5f, pan);
      vr::haptic(i >= kLetters / 2, 0.25f);
    }
  if (now(kWhole)) {
    for (int i = 0; i < 8; i++) synth::play(synth::Shimmer, synth::note(0, 2 + i * 2 - i / 3), 0.6f, i % 2 ? 0.5f : -0.5f, i * 0.07f);
    synth::play(synth::Bell, synth::note(0, 0) / 2, 1.0f, 0), synth::play(synth::Thud, 44, 0.8f, 0);
    vr::haptic(0, 0.6f), vr::haptic(1, 0.6f);
  }
}

void frameLogic(float dt, const Nav &nav) {
  const bool playing = screen == Screen::Playing;
  clockT += dt;
  const int rows = screen == Screen::Title ? 7 : screen == Screen::Pause ? (int)pauseRows().size() : screen == Screen::Options ? kOptions : 0;
  if (rows) {
    if (nav.up) sel = (sel + rows - 1) % rows;
    if (nav.down) sel = (sel + 1) % rows;
  }
  if ((nav.up || nav.down || nav.left || nav.right) && screen != Screen::Playing && screen != Screen::Intro) synth::play(synth::Tick, 700, 0.35f, 0);
  if (nav.select && screen != Screen::Playing && screen != Screen::Intro) synth::play(synth::Pluck, synth::note(0, 5), 0.5f, 0);
  switch (screen) {
    case Screen::Intro: {
      const float before = introT;
      introT += dt;
      introSound(before, introT);
      if (introT >= intro::kEnd || nav.select || nav.back || nav.pause) {
        if (!seen) seen = true, save();
        apply(), toTitle();
      }
      break;
    }
    case Screen::Title:
      if (nav.select) {
        if (sel == 0) {  // the first sky not lit yet
          int n = 0;
          while (n < kLevels - 1 && best[n].throws) n++;
          startLevel(n);
        } else if (sel == 1) go(Screen::Levels);
        else if (sel == 2) game.startOrrery(), apply(), synth::mood(0), go(Screen::Playing);
        else if (sel == 3) startDemo();
        else if (sel == 4) pageNo = 0, go(Screen::Help);
        else if (sel == 5) optionsFrom = Screen::Title, go(Screen::Options);
        else pageNo = 0, go(Screen::Credits);
      }
      break;
    case Screen::Credits:
      if (nav.select || nav.back) go(Screen::Title);
      if (nav.pause) quit = true;
      break;
    case Screen::Help:
      if (nav.left) pageNo = std::max(0, pageNo - 1);
      if (nav.right || nav.select) { if (pageNo == 2 && nav.select) go(Screen::Title); else pageNo = std::min(2, pageNo + 1); }
      if (nav.back) go(Screen::Title);
      break;
    case Screen::Levels: {
      int w = levelNo / orbit::kPerWorld, i = levelNo % orbit::kPerWorld;
      if (nav.up) w = (w + orbit::kWorlds - 1) % orbit::kWorlds;
      if (nav.down) w = (w + 1) % orbit::kWorlds;
      if (nav.left) i = (i + orbit::kPerWorld - 1) % orbit::kPerWorld;
      if (nav.right) i = (i + 1) % orbit::kPerWorld;
      levelNo = w * orbit::kPerWorld + i;
      if (nav.back) go(Screen::Title);
      else if (nav.select && open(w)) startLevel(levelNo);
      break;
    }
    case Screen::Options:
      if (sel == kOptions - 1 ? nav.select : false) go(optionsFrom);
      else if (sel == kOptions - 2) { if (nav.select) startIntro(); }
      else if (sel < kOptions - 2 && (nav.left || nav.right || nav.select)) setOption(sel, nav.right - nav.left);
      if (nav.back) go(optionsFrom);
      break;
    case Screen::Pause:
      if (nav.back || nav.pause) { screen = Screen::Playing; break; }
      if (nav.select) {
        const std::string r = pauseRows()[sel];
        if (r == "CARRY ON") screen = Screen::Playing;
        else if (r == "CLEAR THE COMETS") game.clearComets(), screen = Screen::Playing;
        else if (r == "START AGAIN") game.startOrrery(), apply(), screen = Screen::Playing;
        else if (r == "START THIS SKY AGAIN") startLevel(levelNo);
        else if (r == "SKIP TO THE NEXT") startLevel((levelNo + 1) % kLevels);
        else if (r == "OPTIONS") optionsFrom = Screen::Pause, go(Screen::Options);
        else if (r == "CHOOSE A SKY") synth::hum(220, 0, 0), go(Screen::Levels);
        else toTitle();
      }
      break;
    case Screen::Playing: {
      if (demo && (nav.select || nav.back || nav.pause)) { toTitle(); break; }
      if (nav.pause) { synth::hum(220, 0, 0), go(Screen::Pause); break; }
      if (nav.back && !game.solved()) game.clearComets();
      if (demo) {
        demoT += dt;
        play::Bot(game.level).hands(demoT, hands);
        poseFromTip(0), poseFromTip(1);
      }
      std::vector<play::Event> events;
      game.update(dt, hands, events);
      react(events);
      for (const play::Event &e : events)
        if (e.kind == play::Event::Solved && !demo && (!best[levelNo].throws || game.throws < best[levelNo].throws)) best[levelNo].throws = game.throws, save();
      // the comet's own voice: high when it is fast, so a close pass sings
      if (!game.orrery && !game.comets.empty() && game.comets[0].f.state == orbit::Flight::Flying) {
        const orbit::Flight &f = game.comets[0].f;
        const float fade = game.solved() ? std::max(0.0f, 1 - (game.clock - game.solvedAt) * 0.5f) : 1;
        synth::hum(140 + 210 * std::min(3.0f, len(f.v)), 0.5f * fade, panOf(f.p));
      } else synth::hum(220, 0, 0);
      if (game.solved() && game.clock - game.solvedAt > (demo ? 5.0f : 1.6f)) {
        if (demo) startLevel((levelNo + 7) % kLevels), demo = true;
        else if (nav.select) {
          if (levelNo + 1 >= kLevels) pageNo = 1, go(Screen::Credits);
          else if (open((levelNo + 1) / orbit::kPerWorld)) startLevel(levelNo + 1);
          else go(Screen::Levels);
        }
      }
      break;
    }
  }
  if (!playing) game.settle(hands);
  // the little sky behind the menus: a few comets on lasting orbits
  if (backdrop.bodies.empty() || backdrop.clock > 110) {
    backdrop.startOrrery();
    for (int i = 0; i < 5; i++) {
      play::Comet c;
      const float r = 0.24f + 0.10f * i, a = 1.3f * i, v = std::sqrt(orbit::kGravity / r) * (i % 2 ? 0.92f : 1.0f), tilt = 0.5f * std::sin(i * 2.0f);
      c.f.p = backdrop.bodies[0].pos + V3{r * std::cos(a), r * std::sin(a) * std::cos(tilt), r * std::sin(a) * std::sin(tilt)};
      c.f.v = {-v * std::sin(a), v * std::cos(a) * std::cos(tilt), v * std::cos(a) * std::sin(tilt)};
      c.hue = 0.17f * i;
      backdrop.comets.push_back(c);
    }
  }
  if (screen != Screen::Playing && screen != Screen::Pause) {
    static const play::Hand none[2];
    std::vector<play::Event> unused;
    backdrop.update(dt, none, unused);
  }
}

// ---- what is written in the sky ----
void compose(render::Scene &s) {
  auto text = [&](const std::string &t, float y, float em, const float *c, float x = 0, float z = -2.3f) {
    const float w = render::textWidth(t, em), most = 2.9f, k = w > most ? most / w : 1;
    s.texts.push_back({t, x, y, z, em * k, {c[0], c[1], c[2]}});
  };
  s.clock = clockT, s.sheet = (float)sheet, s.ghosts = ghosts;
  s.world = screen == Screen::Title || screen == Screen::Intro || screen == Screen::Help || screen == Screen::Credits ? 0 : game.orrery && screen != Screen::Levels ? 5 : levelNo / orbit::kPerWorld;
  for (int c = 0; c < 2; c++) s.hands[c] = hands[c], s.poses[c] = poses[c];
  if (screen == Screen::Intro) s.intro = introT;
  const bool inPlay = screen == Screen::Playing, title = screen == Screen::Title || screen == Screen::Intro;
  if (inPlay) s.play = &game;
  else s.play = &backdrop, s.offset = {0, 0.55f, -3.4f};
  if (title) s.offset = {0, 0.60f, -3.0f}, s.sheet = 0;
  else if (!inPlay) s.play = nullptr;

  if (title) {
    // the opening ends on this very picture: first the name, then the rest
    const float name = s.intro < 0 ? 1 : intro::ramp(s.intro, intro::kWhole + 0.1f, intro::kWhole + 0.9f), rest = s.intro < 0 ? 1 : intro::ramp(s.intro, intro::kMenu, intro::kEnd - 0.2f);
    const auto &all = text;
    auto faded = [&](const std::string &t, float y, float em, const float *c) {
      const float k = y > 2.5f ? name : rest, warm = y > 2.5f && s.intro >= 0 ? 1 - intro::ramp(s.intro, intro::kWhole + 0.3f, intro::kWhole + 1.6f) : 0, f[3] = {c[0], c[1] * (1 - 0.14f * warm), c[2] * (1 - 0.5f * warm)};
      if (k > 0.02f) all(t, y, em, f, 0, -2.3f), s.texts.back().a = k;
    };
    faded("PERIHELION", intro::kTitleY, intro::kTitleEm, kWhite);
    faded("THE CLOSEST A COMET COMES TO ITS SUN", 2.36f, 0.075f, kDim);
    int lit = 0;
    for (const Best &b : best) lit += b.throws > 0;
    const std::string rows[7] = {lit ? "CONTINUE" : "BEGIN", "CHOOSE A SKY", "THE ORRERY", "WATCH", "HOW TO PLAY", "OPTIONS", "CREDITS AND QUIT"};
    for (int i = 0; i < 7; i++) faded(rows[i], 1.42f - 0.125f * i, i == sel ? 0.115f : 0.095f, i == sel ? kGold : kSoft);
    static const char *help[7] = {"", "", "FREE PLAY: MAKE SUNS, THROW COMETS, AND LISTEN", "THE SKIES SOLVE THEMSELVES", "", "", ""};
    faded(sel == 0 && lit ? std::to_string(lit) + " OF " + std::to_string(kLevels) + " SKIES LIT" : help[sel], 0.50f, 0.06f, kDim);
  } else if (screen == Screen::Levels) {
    const int w = levelNo / orbit::kPerWorld, i = levelNo % orbit::kPerWorld;
    text("CHOOSE A SKY", 2.42f, 0.17f, kWhite);
    for (int k = 0; k < orbit::kWorlds; k++) {
      const float y = 2.12f - 0.133f * k;
      const bool here = k == w, can = open(k);
      text(std::string(can ? "" : "- ") + orbit::kWorldNames[k] + (can ? "" : " -"), y, here ? 0.105f : 0.085f, here ? (can ? kGold : kDim) : can ? kSoft : kFaint, -0.62f);
      for (int j = 0; j < orbit::kPerWorld; j++) {
        const int b = best[k * orbit::kPerWorld + j].throws;
        const bool on = here && j == i;
        text(std::to_string(j + 1), y, on ? 0.15f : 0.095f, b == 1 ? kGold : b ? kWhite : on ? kSoft : kFaint, 0.35f + 0.17f * j);
        if (on) text("_", y - 0.015f, 0.15f, kGold, 0.35f + 0.17f * j);
      }
    }
    if (open(w)) {
      text(orbit::levels()[levelNo].name, 0.88f, 0.12f, kWhite);
      const int b = best[levelNo].throws;
      text(b ? "LIT WITH " + std::to_string(b) + (b == 1 ? " THROW" : " THROWS") : "NOT LIT YET", 0.72f, 0.065f, kDim);
    } else text("LIGHT THREE SKIES OF THE WORLD BEFORE TO OPEN THIS ONE", 0.80f, 0.065f, kDim);
    text("WHITE: LIT.  GOLD: LIT WITH A SINGLE THROW", 0.60f, 0.052f, kDim);
    text("STICK: CHOOSE    TRIGGER: GO    CIRCLE OR SQUARE: BACK", 0.50f, 0.052f, kDim);
  } else if (screen == Screen::Help) {
    static const char *title[3] = {"THE COMET", "THE SUNS", "THE ORRERY"};
    static const char *lines[3][6] = {
        {"HOLD THE TRIGGER, WHEREVER YOUR HAND IS COMFORTABLE", "PULL BACK, LIKE A SLING. FURTHER IS FASTER", "LET GO, AND GRAVITY DOES THE REST", "", "WAKE EVERY STAR WITH A SINGLE COMET", "SMALLER MOVES, OR NOTHING TO HOLD: SEE OPTIONS"},
        {"EVERY SUN PULLS, AND BIG ONES PULL HARDER", "A SUN IN A BRASS HOOP CAN BE MOVED:", "HOLD THE GRIP, FROM ANYWHERE, AND MOVE IT", "DARK STARS PUSH. PAIRED HOOPS OF LIGHT ARE DOORS", "A PULSAR'S BEAM PUSHES. A BLACK HOLE LETS NOTHING GO", "A RED GIANT BLOWS UP, AND THROWS YOUR COMET OUT"},
        {"FREE PLAY, WITH NOTHING TO SOLVE", "TRIGGER ANYWHERE: A NEW COMET", "GRIP ANYWHERE: A SUN, THEN A PULSAR, THEN A BLACK HOLE", "DROP A SUN THROUGH THE NET TO REMOVE IT", "", "COMETS THAT CROSS THE GREEN RING SING"}};
    text(title[pageNo], 2.36f, 0.17f, kWhite);
    for (int i = 0; i < 6; i++) text(lines[pageNo][i], 2.02f - 0.15f * i, 0.082f, i == 4 && pageNo == 0 ? kGold : kSoft);
    text("R3 OR L3: CENTRE THE VIEW    OPTIONS OR TRIANGLE: PAUSE", 0.92f, 0.052f, kDim);
    text(std::string("LEFT AND RIGHT: PAGE ") + std::to_string(pageNo + 1) + " OF 3", 0.80f, 0.052f, kDim);
  } else if (screen == Screen::Options) {
    text("OPTIONS", 2.36f, 0.17f, kWhite);
    for (int i = 0; i < kOptions; i++) text(optionRow(i), 2.08f - 0.114f * i, i == sel ? 0.100f : 0.082f, i == sel ? kGold : kSoft);
    text(optionHelp(sel), 0.76f, 0.058f, kDim);
  } else if (screen == Screen::Credits) {
    text(pageNo ? "EVERY SKY IS LIT" : "PERIHELION", 2.40f, 0.18f, pageNo ? kGold : kWhite);
    text(pageNo ? "THANK YOU FOR PLAYING" : "A GAME ABOUT FALLING, AND MISSING", 2.20f, 0.07f, kDim);
    text("IDEA, DESIGN, CODE, ART AND SOUND", 1.92f, 0.065f, kDim), text("CLAUDE", 1.80f, 0.12f, kWhite);
    text("TESTING", 1.60f, 0.065f, kDim), text("SHWAN-PS5", 1.48f, 0.12f, kWhite);
    text("HEADSET SUPPORT AFTER PS5VR BY THEGHOSTONLINE1.  OPENGL: PS5-OPENGL AND MESA", 1.24f, 0.05f, kDim);
    text("FREE SOFTWARE, GPL-3.0-OR-LATER", 1.15f, 0.05f, kDim);
    text("TRIGGER: BACK TO THE MENU", 0.94f, 0.07f, kSoft), text("OPTIONS OR TRIANGLE: QUIT THE GAME", 0.82f, 0.07f, kSoft);
  } else if (screen == Screen::Pause) {
    text(game.orrery ? "THE ORRERY" : game.level.name, 2.30f, 0.15f, kWhite);
    const auto rows = pauseRows();
    for (int i = 0; i < (int)rows.size(); i++) text(rows[i], 1.95f - 0.15f * i, i == sel ? 0.115f : 0.095f, i == sel ? kGold : kSoft);
  } else if (game.orrery) {
    if (clockT - shownAt < 14) text("TRIGGER: COMET     GRIP: SUN     CROSS THE RING TO SING", 2.30f, 0.07f, kSoft);
  } else {
    const int w = levelNo / orbit::kPerWorld, i = levelNo % orbit::kPerWorld;
    // the words hang behind the sky: high enough that nothing of the level stands in front of them
    float lift = 0;
    auto clear = [&](V3 p, float r) {
      const float k = 2.3f / std::max(0.3f, -p.z);
      if (std::fabs(p.x) * k < 0.9f) lift = std::max(lift, 1.6f + (p.y + r - 1.6f) * k - 2.10f);
    };
    for (V3 q : game.level.stars) clear(q, 0.08f);
    for (const orbit::Body &b : game.level.bodies) clear(b.pos, b.orbitR + 0.07f);
    lift = std::min(lift, 0.9f);
    auto high = [&](const std::string &t, float y, float em, const float *c, float x = 0, float z = -2.3f) { text(t, y > 1.5f ? y + lift : y, em, c, x, z); };
    if (game.solved()) {
      high(game.level.name, 2.42f, 0.16f, kGold);
      high(game.throws == 1 ? "LIT WITH A SINGLE THROW" : "LIT WITH " + std::to_string(game.throws) + " THROWS", 2.27f, 0.07f, kSoft);
      if (!demo && game.clock - game.solvedAt > 1.6f) high("TRIGGER: THE NEXT SKY", 0.52f, 0.075f, kSoft, 0, -1.9f);
    } else {
      high(game.level.name, 2.42f, 0.11f, kWhite);
      high(std::string(orbit::kWorldNames[w]) + "  " + std::to_string(i + 1) + " OF 6", 2.31f, 0.055f, kDim);
      // a first word about each new thing; the opening sky teaches the sling step by step
      const char *say = nullptr;
      bool big = false;
      if (demo) say = filming ? nullptr : "ANY BUTTON: BACK TO THE MENU";
      else if (levelNo == 0) say = game.holder >= 0 ? (throwing ? "THROW IT!" : tap ? "PULL BACK, AIM WITH THE DOTS, PRESS AGAIN" : "PULL BACK, AIM WITH THE DOTS, LET GO") : game.throws ? "WAKE BOTH STARS WITH ONE COMET. TRY AGAIN!" : tap ? "PRESS THE TRIGGER, WHEREVER YOUR HAND IS COMFORTABLE" : "HOLD THE TRIGGER, WHEREVER YOUR HAND IS COMFORTABLE";
      else if (game.sunIn[0] >= 0 || game.sunIn[1] >= 0) say = game.throws >= play::kPlaceAfter && preview ? "PUT IT IN THE FAINT HOOP" : "MOVE YOUR HAND, AND LET GO WHERE YOU WANT THE SUN";
      else if (game.sunWaits() && game.holder < 0) say = tap ? "FIRST MOVE THE SUN IN THE HOOP: PRESS THE GRIP" : "FIRST MOVE THE SUN IN THE HOOP: HOLD THE GRIP", big = true;
      else if (levelNo == 1 && game.throws < 3) say = "THE NET SHOWS WHERE SPACE IS BENT";
      else if (i == 0 && game.throws < 3) {
        static const char *intro[orbit::kWorlds] = {"", "TWO SUNS, TWO PULLS", "HOLD THE GRIP AND MOVE THE HOOPED SUN. NO NEED TO REACH", "A DARK STAR PUSHES", "THE SUNS START MOVING WHEN YOU LET GO", "WHAT ENTERS ONE HOOP LEAVES BY THE OTHER",
                                                           "THE BEAM PUSHES. LET GO ON THE RIGHT BEAT", "PASS IT CLOSE, BUT NOT TOO CLOSE", "ITS GAS IS SOFT. SOON AFTER YOU LET GO, IT BLOWS UP"};
        say = intro[w];
      } else if (levelNo == 27 && game.throws < 3) say = "TWO SUNS DANCE ROUND ONE EMPTY POINT";
      if (!say && !demo && !throwing && preview && game.throws >= 1 && game.throws < 3) say = "THIN LINES SHOW HOW FAR YOU MISSED. CLOSE THE GAP";
      if (!say && !demo && !throwing && preview && game.throws >= 3 && game.throws < 6) say = "THE DOTS REACH FURTHER WITH EVERY TRY";
      if (!say && !demo && game.throws >= 12) say = "STUCK? PAUSE, AND SKIP TO THE NEXT";
      if (say) high(say, 2.17f, big ? 0.085f : 0.062f, kGold);
      else if (game.throws) high(std::to_string(game.throws) + (game.throws == 1 ? " THROW" : " THROWS"), 2.19f, 0.055f, kDim);
    }
  }
  if (vrOn && !centred && clockT < 40 && !inPlay && screen != Screen::Intro) text("PRESS R3 TO CENTRE THE VIEW", 2.95f, 0.07f, kGold);
}

void drawEyes(const vr::Frame &f, render::Scene &s) {
  const int e = vr_eyes::eye();
  glBindFramebuffer(GL_FRAMEBUFFER, vr_eyes::framebuffer());
  glViewport(0, 0, e * 2, e);
  render::clear();
  for (int i = 0; i < 2; i++) {
    float p[3], q[4];
    toScene(f.eye[i].pos, p), quatToScene(f.eye[i].quat, q);
    glViewport(e * i, 0, e, e);
    glEnable(GL_SCISSOR_TEST), glScissor(e * i, 0, e, e);  // ! the console's GL lets shapes run over the viewport's edge, into the other eye
    render::draw(frustum(f.eye[i].tan, 0.05f, 150) * eyeView(p, q), s);
  }
  glDisable(GL_SCISSOR_TEST);
}
// the TV and desktop camera; the mouse is mapped back through the same numbers
constexpr float kFlatTan = 0.62f, kFlatY = 1.50f, kFlatZ = 0.42f;
void drawFlat(render::Scene &s) {
  if (bare) s.texts.clear();
  if (cover) s.texts = {{"PERIHELION", 0, 0.72f, -1.6f, 0.30f, {1, 1, 1}}};
  const int w = platform::width(), h = platform::height();
  s.hdr = true;
  render::postBegin(w, h);
  render::clear();
  const float a = (float)w / h, k = kFlatTan, tan[4] = {k * a, k * a, k, k}, eye[3] = {0, kFlatY, kFlatZ}, q[4] = {0, 0, 0, 1};
  render::draw(frustum(tan, 0.05f, 150) * eyeView(eye, q), s);
  render::postEnd();
}

#ifndef PLATFORM_PS5
// the launcher icon's scene: one sun, and one comet that has just swung round it, which is what the name means
void iconScene() {
  orbit::Level l{};
  l.name = "", l.cradle = {0, -5, 5};
  orbit::Body b;
  b.pos = b.sol = {0, 1.5f, -0.85f}, b.mass = 1;
  l.bodies = {b};
  game.start(l), sheet = 0, go(Screen::Playing);
  const float near = 0.125f, e = 0.66f, far = near * (1 + e) / (1 - e), v = std::sqrt(orbit::kGravity * (1 - e) / far), a = 3.75f;  // lies out to the lower left
  play::Comet c;
  c.f.p = b.pos + V3{std::cos(a), std::sin(a), 0} * far, c.f.v = V3{-std::sin(a), std::cos(a), 0} * -v;
  game.comets.push_back(c);
}
// a scripted session of free play: nine comets flung round the sun
void orreryHands(float t) {
  const int n = (int)(t / 0.8f);
  const float u = std::fmod(t, 0.8f), a = n * 1.9f;
  const V3 sun = {0, 1.35f, -0.85f}, from = sun + V3{std::cos(a), std::sin(a) * 0.8f, 0.5f * std::sin(a)} * (0.28f + 0.05f * (n % 5)), way = orbit::unit(cross(V3{0.2f, 0.1f, 1}, from - sun));
  hands[1].tracked = hands[0].tracked = true;
  hands[1].pos = n >= 9 ? V3{0.5f, 0.95f, -0.4f} : u < 0.2f ? from : from - way * (std::min(1.0f, (u - 0.2f) / 0.35f) * 0.165f), hands[1].trigger = u > 0.1f && u < 0.7f && n < 9;
  hands[0].pos = {-0.55f, 1.0f, -0.55f}, hands[0].grip = false;
  // then the left hand makes a small sun, a pulsar and a black hole
  const V3 put[3] = {{-0.62f, 1.75f, -0.95f}, {0.66f, 1.62f, -0.95f}, {-0.60f, 1.05f, -1.0f}};
  const float g = (t - 12) / 2.2f;
  if (g >= 0 && g < 3) hands[0].pos = put[(int)g], hands[0].grip = g - (int)g > 0.3f && g - (int)g < 0.7f;
  poseFromTip(0), poseFromTip(1);
}
// a film of the game with its sound, made offline: title, some solved skies, the Orrery
int film(const char *out) {
  const int w = platform::width(), h = platform::height();
  const std::string raw = std::string(out) + ".f32", silent = std::string(out) + ".v.mp4";
  char cmd[1024];
  std::snprintf(cmd, sizeof cmd, "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgb24 -s %dx%d -r 60 -i - -vf vflip -c:v libx264 -preset veryfast -crf 19 -pix_fmt yuv420p '%s'", w, h, silent.c_str());
  FILE *v = popen(cmd, "w"), *a = std::fopen(raw.c_str(), "wb");
  if (!v || !a) return 1;
  std::vector<unsigned char> px((size_t)w * h * 3);
  std::vector<float> snd(1600);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  const int show[] = {-3, -1, 4, 16, 23, 27, 35, 37, 43, 49, 53, -2};
  for (int part : show) {
    float seconds = 2.5f;
    if (part == -3) startIntro(), seconds = intro::kEnd;
    else if (part == -1) go(Screen::Title);
    else if (part == -2) demo = false, game.startOrrery(), apply(), synth::mood(0), go(Screen::Playing), seconds = 24;
    else demo = true, startLevel(part), seconds = play::Bot(game.level).launchTime() + 4.6f;
    for (float t = 0; t < seconds; t += 1 / 60.0f) {
      if (part == -2) orreryHands(t);
      if (part >= 0 && game.solved() && seconds > t + 3.2f && game.clock - game.solvedAt < 0.02f) seconds = t + 3.2f;
      frameLogic(1 / 60.0f, Nav{});
      render::Scene s;
      compose(s), drawFlat(s);
      glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
      std::fwrite(px.data(), 1, px.size(), v);
      synth::fill(snd.data(), 800), std::fwrite(snd.data(), 4, 1600, a);
    }
  }
  std::fclose(a);
  if (pclose(v)) return 1;
  std::snprintf(cmd, sizeof cmd, "ffmpeg -loglevel error -y -i '%s' -f f32le -ar 48000 -ac 2 -i '%s' -c:v copy -c:a aac -b:a 192k -shortest '%s' && rm '%s' '%s'", silent.c_str(), raw.c_str(), out, silent.c_str(), raw.c_str());
  return std::system(cmd);
}
bool writePpm(const char *path, int w, int h) {
  std::vector<unsigned char> px((size_t)w * h * 3);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
  FILE *f = std::fopen(path, "wb");
  if (!f) return false;
  std::fprintf(f, "P6\n%d %d\n255\n", w, h);
  for (int y = h - 1; y >= 0; y--) std::fwrite(&px[(size_t)y * w * 3], 1, (size_t)w * 3, f);
  std::fclose(f);
  return true;
}
#endif
}  // namespace

int main(int argc, char **argv) {
  bool wantVr = false;
  const char *shot = nullptr, *start = nullptr, *video = nullptr;
  float shotAt = 0;
  int w = 1280, h = 720;
#ifdef PLATFORM_PS5
  wantVr = true;
  (void)argc, (void)argv;
#else
  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--vr")) wantVr = true;
    else if (!std::strcmp(argv[i], "--shot") && i + 2 < argc) shotAt = std::atof(argv[i + 1]), shot = argv[i + 2], i += 2;
    else if (!std::strcmp(argv[i], "--start") && i + 1 < argc) start = argv[++i];  // a level number played by the demo, or a screen's name
    else if (!std::strcmp(argv[i], "--video") && i + 1 < argc) video = argv[++i];
    else if (!std::strcmp(argv[i], "--bare")) bare = true;
    else if (!std::strcmp(argv[i], "--cover")) cover = true;
    else if (!std::strcmp(argv[i], "--size") && i + 2 < argc) w = std::atoi(argv[i + 1]), h = std::atoi(argv[i + 2]), i += 2;
  }
#endif
  if (!platform::init("Perihelion", w, h, false)) return 1;
  render::init();
  load(), apply(), synth::mood(0);
  if (wantVr && vr::init(platform::user()) && vr_eyes::init()) {
    static unsigned depth;
    glCreateRenderbuffers(1, &depth);
    glNamedRenderbufferStorage(depth, GL_DEPTH_COMPONENT32F, vr_eyes::eye() * 2, vr_eyes::eye());
    glNamedFramebufferRenderbuffer(vr_eyes::framebuffer(), GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    vrOn = vr::start(vr_eyes::targets());
  }
  platform::log("perihelion: headset %s", vrOn ? "on" : vr::status());
#ifdef PLATFORM_PS5
  platform::notify(vrOn ? "Perihelion: stick to move, trigger to choose" : "Perihelion needs PS VR2: showing the demo");
#endif
  if (!start && !shot && !video && !seen) startIntro();
  if (start) {
    const std::string s = start;
#ifndef PLATFORM_PS5
    if (s == "icon") iconScene();
    else
#endif
    if (s == "intro") startIntro();
    else if (s == "levels") go(Screen::Levels);
    else if (s == "options") go(Screen::Options);
    else if (s == "help") go(Screen::Help);
    else if (s == "credits") go(Screen::Credits);
    else if (s == "pause") startLevel(3), go(Screen::Pause);
    else if (s == "orrery") {
      game.startOrrery(), apply(), go(Screen::Playing);
    } else if (s.rfind("stuck", 0) == 0) startLevel(std::atoi(start + 5)), game.throws = 3;  // a player's view after three misses
    else if (s.rfind("play", 0) == 0) startLevel(std::atoi(start + 4));                       // and at the start
    else if (s != "title") demo = true, startLevel(std::atoi(start));
  }
#ifndef PLATFORM_PS5
  if (video) return filming = true, platform::poll(), film(video);
  if (shot) {
    platform::poll();
    for (float t = 0; t < shotAt; t += 1 / 60.0f) {
      if (start && !std::strcmp(start, "orrery")) orreryHands(t);
      frameLogic(1 / 60.0f, Nav{});
    }
    render::Scene s;
    compose(s);
    vr::Frame f;
    if (vrOn && vr::begin(f)) {
      double fastest = 1e9;
      for (int k = 0; k < 40; k++) { glFinish(); const double a = platform::seconds(); drawEyes(f, s), glFinish(); fastest = std::min(fastest, platform::seconds() - a); }
      platform::log("frame, both eyes: %.1f ms", fastest * 1000);
      return writePpm(shot, vr_eyes::eye() * 2, vr_eyes::eye()) ? 0 : 1;
    }
    drawFlat(s);
    return writePpm(shot, platform::width(), platform::height()) ? 0 : 1;
  }
#endif
  if (!platform::startAudio(synth::fill, synth::kRate)) platform::log("perihelion: no audio");
#ifdef PLATFORM_PS5
  if (!vrOn) startDemo();
#endif
  uint32_t last = 0;
  double before = platform::seconds(), nextLog = 0, busy = 0;
  int frames = 0, over = 0, missed = 0;
  double worst = 0, gap = 0, lastFrame = 0;
  float depthZ = -0.5f;
  while (platform::poll() && !quit) {
    vr::Frame f;
    const bool frame = vrOn && vr::begin(f);
    const double t0 = platform::seconds();
    const float dt = (float)std::min(0.1, t0 - before);
    before = t0;
    sense = 0, senseX = senseY = 0;
    if (frame)
      for (int c = 0; c < 2; c++) {
        vr::Hand h;
        if (!vr::hand(c, h)) continue;
        sense |= h.buttons;
        if (h.trigger > 0.5f) sense |= c ? platform::BTN_R2 : platform::BTN_L2;
        if (std::fabs(h.stick[0]) > std::fabs(senseX)) senseX = h.stick[0];
        if (std::fabs(h.stick[1]) > std::fabs(senseY)) senseY = h.stick[1];
        if (!demo) takeHand(c, h);
      }
    float mx, my;
    int buttons;
    if (!vrOn && !demo && platform::mouse(mx, my, buttons)) {
      depthZ = std::clamp(depthZ - platform::pad().rx * dt * 0.6f, -1.4f, -0.1f);
      const float a = (float)platform::width() / platform::height(), d = kFlatZ - depthZ;
      hands[1].tracked = true, hands[1].pos = {mx * kFlatTan * a * d, kFlatY + my * kFlatTan * d, depthZ};
      hands[1].trigger = buttons & 1, hands[1].grip = buttons & 2;
      poseFromTip(1);
    }
    const uint32_t held = platform::pad().buttons | sense;
    if (held & ~last & (platform::BTN_R3 | platform::BTN_L3)) vr::recenter(), centred = true;
    last = held;
    // in the headset the film waits, in the dark, for the view to be centred (vr_ps5.cpp does it after 3 s of tracking)
    static float held3 = 0;
    if (screen == Screen::Intro && vrOn && held3 < 3.4f && clockT < 12) {
      if (frame && f.tracked) held3 += dt;
      introT = 0;
    }
    frameLogic(dt, readNav());
    render::Scene s;
    compose(s);
    if (vrOn) {
      if (frame) {
        drawEyes(f, s);
        glFinish();
        vr_eyes::fill(f.buffer);
        const double took = platform::seconds() - t0;
        busy += took, frames++, worst = std::max(worst, took), over += took > 1 / 60.0;
        // a gap of more than one and a half slots between two frames: the player was shown an old one
        if (lastFrame > 0 && t0 - lastFrame > 0.025) missed += (int)((t0 - lastFrame) * 60 + 0.5) - 1, gap = std::max(gap, t0 - lastFrame);
        lastFrame = t0;
        vr::submit();
      }
      vr::waitSlot();
      if (t0 > nextLog && frames) {
        const char *where = screen == Screen::Playing ? game.orrery ? "orrery" : game.level.name : screen == Screen::Intro ? "opening" : "menu";
        platform::log("perihelion: %d frames in %.2f s, mean %.1f ms, slowest %.1f ms, over budget %d, missed %d, longest gap %.0f ms | %s, throws %d", frames, t0 - nextLog + 5, busy / frames * 1000, worst * 1000, over, missed, gap * 1000, where, game.throws);
        nextLog = t0 + 5, frames = over = missed = 0, busy = worst = gap = 0;
      }
    } else {
      drawFlat(s);
      platform::swap();
    }
  }
  if (vrOn) vr::stop();
  save();
  platform::shutdown();
  return 0;
}
