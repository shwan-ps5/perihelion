#pragma once
// What the hands do to the sky: launch comets, move suns, wake stars. platform-free: main.cpp feeds it hand states and turns its events into
// sound, buzz and light; tests/ and the demo feed it scripted hands. T: main thread only.
#include <deque>
#include <vector>

#include "../core/orbit.h"

namespace play {
using orbit::V3;

struct Hand {
  V3 pos;                               // the pinch point, scene space
  bool trigger = false, grip = false, tracked = false;
};
struct Event {
  enum Kind { Take, Tick, Launch, Cancel, Star, Burnt, Lost, Solved, SunTaken, SunDropped, SunGone, Gate, Note, Beat, Swallowed, Nova, Aimed } kind;  // Aimed: the shown path has come to touch one more star (index = how many)
  int side = -1;    // hand, or -1
  int index = 0;    // Star: how many are lit now (1..). Note: step of the scale. Tick: 0..10 how far the pull is
  V3 pos;
  float power = 1;  // 0..1
};
struct Comet {
  orbit::Flight f;
  std::deque<V3> trail;  // newest last, a point every 1/60 s; {0,-99,0} marks a jump through a gate
  float hue = 0;
};
constexpr int kTrail = 150, kMaxComets = 12, kMaxSuns = 4;
constexpr float kSlow = 0.6f;                      // game seconds per real one: comets glide, and a tune has time to be heard
using orbit::kPullGain;
constexpr int kPlaceAfter = 3;
constexpr float kPlaceSnap = 0.07f;                 // a sun let go this near its marked place settles into it
constexpr float kGrabCradle = 0.17f, kGrabSun = 0.16f;

class Play {
 public:
  void start(const orbit::Level &l);  // a puzzle
  void startOrrery();                 // free play: launch anywhere, make suns, comets that cross the ring sing
  void update(float dt, const Hand hands[2], std::vector<Event> &out);
  void clearComets() { comets.clear(); }

  bool throwing = false;  // Options LAUNCH: false = pull back like a sling, true = a real throw
  // reach: nobody has to. trigger or grip works wherever the hand is, and only its movement from there counts (lend, grabHand).
  float pull = 1;         // Options MOVEMENT: how much further than the hand the sling and a carried sun move (1, 1.5, 2)
  bool tap = false;       // Options BUTTONS: press once to take, once more to let go, for hands that cannot keep a trigger squeezed
  bool preview = true;    // the first part of the path is shown while a sling is held

  // for drawing
  orbit::Level level;
  std::vector<orbit::Body> bodies;
  std::vector<Comet> comets;
  std::vector<std::vector<V3>> ghosts;  // the paths of the last few tries
  std::vector<V3> path;                 // the whole path of the present try, then of the solution
  std::vector<V3> aim;                  // the preview
  // depth is hard to judge, even with two eyes: where a way passes close by a star it misses, and how far off. drawn as a line between the two
  struct Gap { V3 star, way; float d; };
  std::vector<Gap> aimGaps, missGaps;   // of the path being aimed; of the last try
  uint32_t aimLit = 0;                  // stars the shown path touches, a bit each
  // s of path shown. it grows with every miss, so nobody is stuck: in the end the whole way is seen before letting go
  float previewTime() const { return orrery ? 0.75f : std::fmin(4.0f, 1.0f + 0.4f * throws); }
  std::vector<float> litAt;             // per star: s (clock) when it woke, < 0 asleep
  float clock = 0, solvedAt = -1;
  float sky = 0;                        // the sky's time, in physics steps: what the pulsars turn by
  float quietAt = -9;                   // clock when the last comet of a try went: a blown giant grows back from then
  int throws = 0;
  bool orrery = false;
  int holder = -1;                      // hand holding a comet
  V3 anchor;                            // where the sling is fixed
  int sunIn[2] = {-1, -1};              // body held by each hand
  bool solved() const { return solvedAt >= 0; }
  float flightTime() const { return !orrery && !comets.empty() ? comets[0].f.t : 0; }  // of the moving suns
  V3 launchVelocity(int side, V3 hand) const;
  V3 held(V3 hand) const { return throwing ? hand + lend : anchor + (hand + lend - anchor) * pull; }  // where the sling's end is for a hand at `hand`
  // a sky with a hooped sun cannot be won with the sun where it starts: a player who missed that threw 15 times at three of them.
  bool sunWaits() const;                // true until every hooped sun has been moved
  bool showsPlace(int body) const;      // after kPlaceAfter misses: a faint hoop marks where the known solution has this sun
  int sunFor(int side, V3 hand) const;  // the sun a grip would take, or -1
  void settle(const Hand hands[2]);     // call while in a menu: a button already down when play goes on is not a press

 private:
  Hand was[2], raw[2];  // raw: as they came, before tap
  V3 lend, grabHand[2];  // cradle - hand when the comet was taken; hand when the sun was
  std::deque<std::pair<float, V3>> track[2];  // hand positions of the last 0.1 s
  V3 grabOffset[2];
  float acc = 0, trailAcc = 0;
  int tick = 0, hue = 0;
  bool busy = false;
  void endTry();
  void findGaps(const std::vector<V3> &way, uint32_t lit, bool whole, std::vector<Gap> &out) const;
};

// step of a pentatonic scale for a comet crossing the Orrery's ring at p: low near the middle, high outside.
int noteAt(V3 p);

// Scripted hands that solve a level the way a player would: moves the suns, then slings the comet. For tests, pictures and the demo.
class Bot {
 public:
  explicit Bot(const orbit::Level &l) : level(l) {}
  void hands(float t, Hand out[2]) const;  // t: s since the level started
  float launchTime() const;
 private:
  orbit::Level level;
};

}  // namespace play
