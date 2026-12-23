#include "synth.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace synth {
namespace {
constexpr float kTau = 6.2831853f;
struct Cmd {
  int sound;
  float hz, gain, pan, delay;
};
constexpr unsigned kRing = 256;
Cmd ring[kRing];
std::atomic<unsigned> head{0}, tail{0};
std::atomic<float> humHz{220}, humGain{0}, humPan{0}, musicVol{0.8f}, fxVol{1};
std::atomic<int> world{0};

struct Voice {
  bool on = false;
  int sound = 0;
  float hz = 0, gain = 0, l = 0, r = 0, t = 0, p = 0, q = 0, lp = 0, bp = 0;
};
Voice voices[40];
uint32_t seed = 1;
float noise() { seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5; return (int32_t)seed / 2147483648.0f; }

// roots a fourth or a fifth apart, one for each world; chords as steps above the root in semitones
const float kRoot[9] = {146.83f, 130.81f, 174.61f, 123.47f, 164.81f, 146.83f, 110.00f, 98.00f, 116.54f};
const int kPenta[2][5] = {{0, 2, 4, 7, 9}, {0, 3, 5, 7, 10}};
const bool kMinor[9] = {false, false, false, true, true, false, true, true, false};
const int kChords[2][4][4] = {{{0, 7, 16, 23}, {-3, 9, 12, 19}, {5, 9, 12, 21}, {-5, 7, 14, 21}}, {{0, 7, 15, 22}, {-4, 8, 12, 19}, {3, 10, 15, 19}, {-2, 10, 14, 17}}};

// Schroeder reverb, long and soft: eight combs a side in parallel, two all-passes after
struct Comb {
  float buf[2400] = {}, low = 0;
  int n = 1000, i = 0;
  float run(float x) { const float y = buf[i]; low += (y - low) * 0.45f; buf[i] = x + low * 0.90f; if (++i >= n) i = 0; return y; }
};
struct Pass {
  float buf[800] = {};
  int n = 300, i = 0;
  float run(float x) { const float y = buf[i], z = x + y * 0.5f; buf[i] = z; if (++i >= n) i = 0; return y - z * 0.5f; }
};
Comb combs[2][8];
Pass passes[2][2];
bool ready = false;
void prepare() {
  static const int len[8] = {1687, 1601, 2053, 2251, 1777, 1913, 2131, 1483};
  for (int c = 0; c < 2; c++) {
    for (int k = 0; k < 8; k++) combs[c][k].n = len[k] + c * 37;
    passes[c][0].n = 605 + c * 23, passes[c][1].n = 480 + c * 23;
  }
  ready = true;
}

float padPhase[4][3], padHz[4] = {146, 220, 293, 440}, padLow[2], padTime = 0;
float humP = 0, humF = 220, humG = 0, humX = 0, humLfo = 0;
}  // namespace

float note(int w, int step) {
  const int o = step / 5, s = step % 5;
  return kRoot[w % 9] * 2 * std::pow(2.0f, o + kPenta[kMinor[w % 9]][s] / 12.0f);
}
void play(Sound s, float hz, float gain, float pan, float delay) {
  const unsigned h = head.load(std::memory_order_relaxed);
  if (h - tail.load(std::memory_order_acquire) >= kRing) return;  // full: a lost chime beats a stall
  ring[h % kRing] = {s, hz, gain, std::clamp(pan, -1.0f, 1.0f), delay};
  head.store(h + 1, std::memory_order_release);
}
void hum(float hz, float gain, float pan) { humHz = hz, humGain = gain, humPan = std::clamp(pan, -1.0f, 1.0f); }
void mood(int w) { world = w; }
void volume(float m, float f) { musicVol = m, fxVol = f; }

void fill(float *out, int frames) {
  if (!ready) prepare();
  for (unsigned t = tail.load(std::memory_order_relaxed); t != head.load(std::memory_order_acquire); t++, tail.store(t, std::memory_order_release)) {
    const Cmd &c = ring[t % kRing];
    Voice *v = nullptr;
    for (Voice &x : voices)
      if (!x.on) { v = &x; break; }
    if (!v) for (Voice &x : voices) if (!v || x.t > v->t) v = &x;  // all busy: the oldest makes way
    *v = Voice();
    v->on = true, v->sound = c.sound, v->hz = c.hz, v->gain = c.gain, v->t = -c.delay;
    const float a = (c.pan * 0.8f + 1) * kTau / 8;
    v->l = std::cos(a), v->r = std::sin(a);
  }
  const float dt = 1.0f / kRate, music = musicVol, fx = fxVol;
  const int w = world % 9;
  const float hz = humHz, hg = humGain * fx, hp = humPan;
  for (int i = 0; i < frames; i++) {
    float dl = 0, dr = 0, wl = 0, wr = 0;  // dry, and sent to the reverb
    for (Voice &v : voices) {
      if (!v.on) continue;
      v.t += dt;
      if (v.t < 0) continue;
      float y = 0, wet = 0.5f;
      const float t = v.t;
      switch (v.sound) {
        case Bell: {
          v.p += v.hz * dt, v.q += v.hz * 2.76f * dt;
          y = std::sin(kTau * v.p + 1.6f * std::exp(-5 * t) * std::sin(kTau * v.q)) * std::exp(-1.7f * t) + 0.3f * std::sin(2 * kTau * v.p) * std::exp(-4 * t);
          y *= std::min(1.0f, t * 400) * 0.32f, wet = 0.7f;
          if (t > 4) v.on = false;
          break;
        }
        case Pluck: {
          v.p += v.hz * dt;
          y = (std::sin(kTau * v.p) + 0.35f * std::sin(2 * kTau * v.p) * std::exp(-9 * t) + 0.15f * std::sin(3 * kTau * v.p) * std::exp(-14 * t)) * std::exp(-4.5f * t) * std::min(1.0f, t * 500) * 0.25f;
          if (t > 1.6f) v.on = false;
          break;
        }
        case Whoosh: {
          const float e = std::exp(-3.2f * t) * std::min(1.0f, t * 30), f = std::min(0.4f, kTau * v.hz * (0.5f + 1.5f * std::exp(-4 * t)) * dt);
          v.lp += f * v.bp, v.bp += f * (noise() - v.lp - 0.35f * v.bp);
          y = v.bp * e * 0.35f;
          if (t > 1.8f) v.on = false;
          break;
        }
        case Thud: {
          v.p += v.hz * (1 + 2 * std::exp(-18 * t)) * dt;
          y = (std::sin(kTau * v.p) * 0.6f + noise() * 0.12f * std::exp(-12 * t)) * std::exp(-4 * t);
          if (t > 1.4f) v.on = false;
          break;
        }
        case Tick:
          v.p += v.hz * dt;
          y = std::sin(kTau * v.p) * std::exp(-60 * t) * 0.2f, wet = 0.2f;
          if (t > 0.12f) v.on = false;
          break;
        case Beat:  // a pulsar's: a soft drum with a click on top
          v.p += v.hz * (1 + 1.4f * std::exp(-30 * t)) * dt;
          y = std::sin(kTau * v.p) * std::exp(-9 * t) * 0.8f + std::sin(kTau * 1900 * t) * std::exp(-120 * t) * 0.10f, wet = 0.35f;
          if (t > 0.6f) v.on = false;
          break;
        case Shimmer:
          v.p += v.hz * dt, v.q += v.hz * 1.004f * dt;
          y = (std::sin(kTau * v.p) + std::sin(kTau * v.q)) * std::min(1.0f, t * 2.5f) * std::exp(-0.9f * t) * 0.13f, wet = 0.9f;
          if (t > 5) v.on = false;
          break;
      }
      y *= v.gain * fx;
      dl += y * v.l * (1 - wet * 0.5f), dr += y * v.r * (1 - wet * 0.5f), wl += y * v.l * wet, wr += y * v.r * wet;
    }
    // the comet's note
    humF += (hz - humF) * 0.0006f, humG += (hg - humG) * 0.0005f, humX += (hp - humX) * 0.001f;
    if (humG > 1e-4f) {
      humLfo += 5.1f * dt, humP += humF * (1 + 0.006f * std::sin(kTau * humLfo)) * dt;
      const float y = (std::sin(kTau * humP) + 0.25f * std::sin(2 * kTau * humP)) * humG * 0.16f, a = (humX * 0.8f + 1) * kTau / 8;
      dl += y * std::cos(a), dr += y * std::sin(a), wl += y * 0.4f, wr += y * 0.4f;
    }
    // the pad: four slow voices that slide from chord to chord
    padTime += dt;
    const int bar = (int)(padTime / 9) % 4;
    float pl = 0, pr = 0;
    for (int k = 0; k < 4; k++) {
      if (i == 0) {
        const float want = kRoot[w] * std::pow(2.0f, kChords[kMinor[w]][bar][k] / 12.0f);
        padHz[k] += (want - padHz[k]) * std::min(1.0f, frames * dt * 1.6f);
      }
      const float swell = 0.6f + 0.4f * std::sin(kTau * (padTime * (0.031f + 0.013f * k) + 0.25f * k));
      for (int d = 0; d < 3; d++) {
        padPhase[k][d] += padHz[k] * (1 + 0.0035f * (d - 1)) * dt;
        const float ph = kTau * padPhase[k][d], y = (std::sin(ph) + 0.22f * std::sin(2 * ph) + 0.08f * std::sin(3 * ph)) * swell;
        (d == 0 ? pl : d == 2 ? pr : (k & 1 ? pl : pr)) += y;
      }
    }
    padLow[0] += (pl - padLow[0]) * 0.12f, padLow[1] += (pr - padLow[1]) * 0.12f;
    dl += padLow[0] * 0.018f * music, dr += padLow[1] * 0.018f * music, wl += padLow[0] * 0.02f * music, wr += padLow[1] * 0.02f * music;

    float r[2] = {0, 0};
    for (int c = 0; c < 2; c++) {
      const float in = c ? wr : wl;
      for (Comb &k : combs[c]) r[c] += k.run(in);
      for (Pass &p : passes[c]) r[c] = p.run(r[c]);
    }
    out[i * 2] = std::tanh((dl + r[0] * 0.11f) * 1.3f), out[i * 2 + 1] = std::tanh((dr + r[1] * 0.11f) * 1.3f);
  }
  for (auto &k : padPhase)
    for (float &p : k) p -= std::floor(p);  // or the phase runs out of precision in an hour
  humP -= std::floor(humP), humLfo -= std::floor(humLfo);
  if (padTime > 36000) padTime = 0;
}

}  // namespace synth
