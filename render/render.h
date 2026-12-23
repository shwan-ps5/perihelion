#pragma once
// Draws Perihelion. main.cpp fills a Scene, then draw() once per eye (headset) or once between postBegin/postEnd (TV, with bloom).
#include <string>
#include <vector>

#include "../game/play.h"
#include "../platform/vmath.h"

namespace render {
using orbit::V3;

struct Text {
  std::string s;
  float x, y, z, em;      // centre; em = height of the letters' square, m
  float c[3];
  float a = 1;            // 0 unseen .. 1 solid
};
struct HandPose {
  bool shown = false;
  float pos[3], quat[4];  // the controller, scene space
};
struct Scene {
  const play::Play *play = nullptr;
  V3 offset;              // where the playing volume is moved to (the title shows it far off)
  play::Hand hands[2];
  HandPose poses[2];
  std::vector<Text> texts;
  int world = 0;
  float clock = 0;
  float sheet = 1;        // 0 hides the sheet of space
  bool hdr = false;       // bloom follows (TV)
  bool ghosts = true;
  float intro = -1;       // >= 0: s into the opening film (game/intro.h), drawn over the title's own scene
};

bool init();
void draw(const Mat4 &vp, const Scene &s);
void clear();             // clears the bound framebuffer's viewport area
bool postBegin(int w, int h);
void postEnd();
float textWidth(const std::string &s, float em);

}  // namespace render
