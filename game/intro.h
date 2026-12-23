#pragma once
// The opening film, 18 s: darkness and one sleeping sun; a comet comes from behind, past the player's right ear; it swings round the sun and wakes
// it, and the light washes over the whole sky; then it flies through ten constellations, the letters of the title, each with its note.
// Everything is a function of t (s), so main.cpp (sound), render.cpp (picture) and tests/ agree. It ends exactly on the title screen's picture.
// CS: scene. The player's head is at (0, 1.6, 0) facing -z; the TV camera is close to it.
#include <algorithm>
#include <cmath>

#include "../core/orbit.h"

namespace intro {
using orbit::V3;

constexpr V3 kSun = {0, 1.95f, -3.85f};                         // = the title's little sun (main.cpp compose: offset + the Orrery's sun)
constexpr float kTitleY = 2.62f, kTitleZ = -2.3f, kTitleEm = 0.34f;  // = the title's words
constexpr float kFrom = 0.9f, kPass = 3.4f, kIgnite = 6.5f;     // the comet appears far behind; is beside the head; wakes the sun
constexpr float kWord = 9.2f, kPerLetter = 0.46f;              // first letter; one every
constexpr int kLetters = 10;
constexpr float kWhole = kWord + kLetters * kPerLetter + 0.35f; // the whole name flares
constexpr float kReveal = kWhole + 0.9f, kMenu = kWhole + 2.2f, kEnd = kWhole + 3.6f;
constexpr int kTune[kLetters] = {3, 5, 7, 6, 8, 7, 5, 8, 9, 10};  // steps of the first world's scale

inline float ramp(float t, float a, float b) { const float u = std::clamp((t - a) / (b - a), 0.0f, 1.0f); return u * u * (3 - 2 * u); }
inline float letterAt(int i) { return kWord + i * kPerLetter; }
inline float letterX(int i, float width) { return width * ((i + 0.5f) / kLetters - 0.5f); }

// the comet's way: a smooth curve (Hermite) through timed points. width: of the title, m
inline V3 comet(float t, float width) {
  struct Knot { float t; V3 p; };
  const float w = width / 2;
  const Knot k[] = {
      {kFrom - 1, {1.7f, 2.5f, 9.5f}}, {kFrom, {1.35f, 2.3f, 7.0f}}, {2.5f, {0.75f, 1.90f, 2.4f}}, {kPass, {0.46f, 1.66f, 0.0f}}, {4.2f, {0.42f, 1.55f, -1.7f}}, {5.4f, {0.80f, 1.66f, -3.3f}},
      {6.0f, {0.62f, 1.86f, -4.15f}}, {kIgnite, {0.0f, 2.02f, -4.32f}}, {6.9f, {-0.48f, 1.95f, -3.85f}}, {7.7f, {-0.95f, 1.75f, -2.9f}}, {8.5f, {-w - 0.45f, 2.12f, -2.3f}},
      {letterAt(0), {letterX(0, width), kTitleY, kTitleZ}}, {letterAt(2), {letterX(2, width), kTitleY + 0.07f, kTitleZ}}, {letterAt(4), {letterX(4, width), kTitleY - 0.06f, kTitleZ}},
      {letterAt(6), {letterX(6, width), kTitleY + 0.07f, kTitleZ}}, {letterAt(8), {letterX(8, width), kTitleY - 0.05f, kTitleZ}}, {letterAt(10), {w + 0.12f, kTitleY + 0.02f, kTitleZ}},
      {kWhole + 0.4f, {w + 0.30f, 2.25f, -2.8f}}, {kWhole + 1.1f, {0.75f, 1.85f, -3.5f}}, {kWhole + 1.7f, {0.0f, 1.62f, -3.85f}}, {kWhole + 2.3f, {-0.30f, 1.95f, -3.85f}}, {kWhole + 2.9f, {0.0f, 2.25f, -3.85f}}};
  const int n = sizeof k / sizeof *k;
  int i = 1;
  while (i < n - 3 && t > k[i + 1].t) i++;
  t = std::clamp(t, k[1].t, k[n - 2].t);
  auto slope = [&](int j) { return (k[j + 1].p - k[j - 1].p) * (1 / (k[j + 1].t - k[j - 1].t)); };
  const float h = k[i + 1].t - k[i].t, u = (t - k[i].t) / h, u2 = u * u, u3 = u2 * u;
  return k[i].p * (2 * u3 - 3 * u2 + 1) + slope(i) * (h * (u3 - 2 * u2 + u)) + k[i + 1].p * (3 * u2 - 2 * u3) + slope(i + 1) * (h * (u3 - u2));
}
inline float cometLight(float t) { return ramp(t, kFrom, kFrom + 1.0f) * (1 - ramp(t, kReveal + 0.3f, kReveal + 1.8f)); }

// how far (rad from the sun's direction) the light has washed over the sky. 99 = everywhere
inline float front(float t) { return t < kIgnite ? -1 : t > kIgnite + 3.2f ? 99 : (t - kIgnite) * 1.35f; }
// size of the sun, 1 = as on the title: it wakes huge, and settles while the name is written
inline float sunSize(float t) {
  if (t < kIgnite) return 0.35f;
  const float s = t - kIgnite;
  return 1 + (3.4f * ramp(s, 0, 0.25f) + 0.5f * std::sin(s * 9) * std::exp(-s * 2)) * (1 - ramp(t, kWord - 0.5f, kReveal)) - 0.65f * (1 - ramp(s, 0, 0.25f));
}
}  // namespace intro
