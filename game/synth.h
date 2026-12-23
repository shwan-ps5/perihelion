#pragma once
// All of the game's sound, made as it plays: no samples. T: play()/hum()/mood() from the main thread, fill() from the audio thread; they meet
// in a lock-free ring and a few atomics.
#include <atomic>
#include <cstdint>

namespace synth {
constexpr int kRate = 48000;
enum Sound { Bell, Pluck, Whoosh, Thud, Tick, Shimmer, Beat };
// hz: pitch (Whoosh, Thud: centre). pan -1..1. delay s.
void play(Sound s, float hz, float gain, float pan, float delay = 0);
void hum(float hz, float gain, float pan);  // the comet's own note; follows smoothly
void mood(int world);                       // key and chords of the pad
void volume(float music, float effects);    // 0..1
float note(int world, int step);            // Hz of a step of the world's pentatonic scale, 0 = its root
void fill(float *out, int frames);          // interleaved stereo
}  // namespace synth
