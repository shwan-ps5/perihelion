#pragma once
// Rules and physics of Perihelion. platform-free, deterministic: same level + same throw => same flight, on any machine.
// CS: scene metres, y up, player at the origin facing -z, head at 1.6. U: s, m, m/s.
#include <cmath>
#include <cstdint>
#include <vector>

namespace orbit {

struct V3 {
  float x = 0, y = 0, z = 0;
};
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline float len(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline V3 unit(V3 a) { const float l = len(a); return l > 1e-6f ? a * (1 / l) : V3{0, 0, -1}; }

constexpr float kDt = 1.0f / 480;        // physics step
constexpr float kGravity = 0.35f;        // m^3/s^2 for mass 1: a circle of 0.35 m takes about 2.2 s
constexpr float kStarReach = 0.075f;     // a comet this close to a star wakes it
constexpr float kLife = 12;              // s a comet flies in a puzzle
constexpr float kMaxSpeed = 2.2f;        // of a launch
constexpr V3 kCentre = {0, 1.35f, -0.95f};  // of the playing volume
constexpr float kLost = 1.9f;            // m from kCentre: gone

struct Body {
  V3 pos;            // where it starts (or the centre of its circle)
  float mass = 1;    // > 0 a sun, pulls. < 0 a dark star, pushes
  bool movable = false;
  V3 sol;            // where the known solution has it (= pos unless movable)
  float orbitR = 0, orbitW = 0, phase = 0;  // circles in the xy plane once a comet flies; still until then
  enum Kind { Plain, Pulsar, Hole, Giant } kind = Plain;
  // Pulsar: a marble with a sun's pull. two opposite beams turn in the xy plane at orbitW rad/s (orbitR 0) from `phase`, by the sky's own time:
  // they never wait, so WHEN a comet is let go matters. a beam pushes what it touches outward. Hole: swallows; its pull is the strongest.
  // Giant: a red supergiant, all soft: a comet flies through its gas (slowed) and burns only in its heart. `fuse` s after the launch it blows up:
  // a shell of gas races outward and shoves the comet, and a neutron star with kRemnant of the mass is left. each new comet finds it whole again.
  // A binary: two bodies with the same pos and orbitW, half a turn apart, orbitR from their masses (pairUp): a true Kepler pair.
  float fuse = 0;
};
struct Gate {
  V3 a, b;  // fly into one, leave the other with the same velocity
};
constexpr float kGateReach = 0.085f;
struct Level {
  const char *name;
  V3 cradle;               // comets are born here
  V3 throwV;               // the known solution's launch velocity
  std::vector<Body> bodies;
  std::vector<V3> stars;   // in the order the known solution wakes them (= melody order)
  std::vector<Gate> gates;
};
constexpr float kPullGain = 6.0f;  // launch speed per metre the sling is pulled back
constexpr float kLap = 1.10f;       // the sling hand never has to go below this (m; the head is at 1.6): a player in a chair has a lap
constexpr int kWorlds = 9, kPerWorld = 6;
const std::vector<Level> &levels();  // kWorlds * kPerWorld, from levels.inc (tools/forge.cpp)
extern const char *const kWorldNames[kWorlds];

inline float bodyRadius(const Body &b) { return b.kind == Body::Pulsar ? 0.020f : b.kind == Body::Hole ? 0.048f : b.kind == Body::Giant ? 0.15f : 0.052f * std::cbrt(std::fabs(b.mass)); }
constexpr float kBeamLength = 0.75f, kBeamWidth = 0.085f, kBeamPush = 7.0f;  // m, m, m/s^2
inline V3 beamDir(const Body &b, float sky) { return {std::cos(b.phase + b.orbitW * sky), std::sin(b.phase + b.orbitW * sky), 0}; }
constexpr float kRemnant = 0.55f, kGiantHeart = 0.05f, kGiantSoft = 0.10f, kGas = 0.9f;  // share of the mass, m, m, 1/s of drag
constexpr float kShellSpeed = 1.3f, kShellWidth = 0.07f, kShellPush = 9.0f, kShellReach = 1.1f;  // m/s, m, m/s^2, m
inline bool blown(const Body &b, float t) { return b.kind == Body::Giant && t >= b.fuse; }
inline float massAt(const Body &b, float t) { return blown(b, t) ? b.mass * kRemnant : b.mass; }
inline float burnRadius(const Body &b, float t) { return b.kind != Body::Giant ? bodyRadius(b) : blown(b, t) ? 0.020f : kGiantHeart; }
// pre: a, b at rest at the same pos. sets the circles of a real pair `apart` metres from each other. way: +1 or -1
inline void pairUp(Body &a, Body &b, float apart, float phase, int way) {
  const float m = a.mass + b.mass;
  a.orbitR = apart * b.mass / m, b.orbitR = apart * a.mass / m, a.phase = phase, b.phase = phase + 3.14159265f;
  a.orbitW = b.orbitW = way * std::sqrt(kGravity * m / (apart * apart * apart));
}
V3 bodyAt(const Body &b, float t);  // t = s since launch

struct Flight {
  enum State { Flying, Burnt, Lost, Spent } state = Flying;
  V3 p, v;
  float t = 0;
  float sky = 0;       // the sky's time at the launch (pulsars). the known solutions leave at 0, or any whole number of beats after
  uint32_t lit = 0;    // bit per star
  int lastStar = -1;   // set by the step that woke one, else -1
  bool jumped = false; // set by the step that went through a gate
  float gateRest = 0;  // s until gates work again
};
// one kDt step. pre: state Flying. post: state, lit, lastStar, jumped updated.
void step(const Level &l, const std::vector<Body> &bodies, Flight &f, float life = kLife);
// flies to the end (or until all stars are lit); returns true if all were lit. path: a point every `every` steps.
bool fly(const Level &l, const std::vector<Body> &bodies, Flight &f, std::vector<V3> *path = nullptr, int every = 8, float maxT = kLife);
std::vector<Body> solvedBodies(const Level &l);  // every movable one at its `sol`

}  // namespace orbit
