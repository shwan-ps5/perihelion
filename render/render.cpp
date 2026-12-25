// Everything on screen. order in draw(): solid things -> the sky at the far plane -> far stars -> the sheet -> light (one additive batch) -> text.
// ! the console's GL does not clip at the eye plane: a triangle with a corner behind the eye vanishes whole. so light is made of short pieces and
//   any piece near that plane is dropped (Glow::quad), and big flat things are cut into small tiles.
// ! additive light writes no depth: draw nothing solid after it.
// the nebula is painted once per world into a map (bakeSky) and only looked up afterwards: a rich sky at the price of one texture read.
#include "../game/intro.h"
#include "render.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../platform/gl.h"
#include "../platform/platform.h"
#include "fontatlas.h"
#include "gfx.h"

namespace render {
using namespace orbit;

unsigned program(const char *vs, const char *fs) {
  const unsigned p = glCreateProgram();
  for (int i = 0; i < 2; i++) {
    const unsigned s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);
    const char *src = i ? fs : vs;
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    int ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
      char msg[600] = "";
      glGetShaderInfoLog(s, sizeof msg, nullptr, msg);
      platform::log("shader error: %s", msg);
    }
    glAttachShader(p, s);
  }
  glLinkProgram(p);
  return p;
}

namespace {
struct Rgb { float r, g, b; };
Rgb operator*(Rgb a, float k) { return {a.r * k, a.g * k, a.b * k}; }
Rgb mix(Rgb a, Rgb b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t}; }
const Rgb kGold = {1.0f, 0.72f, 0.28f}, kIce = {0.45f, 0.75f, 1.0f}, kViolet = {0.65f, 0.30f, 1.0f}, kWhite = {1, 1, 1}, kTeal = {0.25f, 1.0f, 0.80f};
struct SkyTint { Rgb a, b, c; };  // the deep, the cloud, the bright edge
const SkyTint kSky[kWorlds] = {
    {{0.004f, 0.008f, 0.022f}, {0.030f, 0.085f, 0.200f}, {0.32f, 0.20f, 0.10f}},  {{0.008f, 0.005f, 0.020f}, {0.150f, 0.035f, 0.120f}, {0.10f, 0.22f, 0.40f}},
    {{0.003f, 0.010f, 0.014f}, {0.015f, 0.120f, 0.110f}, {0.34f, 0.28f, 0.08f}},  {{0.007f, 0.003f, 0.018f}, {0.085f, 0.030f, 0.200f}, {0.36f, 0.08f, 0.20f}},
    {{0.010f, 0.006f, 0.004f}, {0.170f, 0.070f, 0.025f}, {0.08f, 0.22f, 0.30f}},  {{0.002f, 0.006f, 0.016f}, {0.020f, 0.060f, 0.190f}, {0.16f, 0.36f, 0.32f}},
    {{0.003f, 0.009f, 0.020f}, {0.020f, 0.110f, 0.160f}, {0.30f, 0.34f, 0.40f}},  {{0.012f, 0.004f, 0.006f}, {0.190f, 0.045f, 0.030f}, {0.42f, 0.26f, 0.10f}},
    {{0.010f, 0.004f, 0.016f}, {0.130f, 0.035f, 0.090f}, {0.12f, 0.30f, 0.40f}}};

const char *kMeshVs = R"(#version 460 core
layout(location = 0) in vec3 pos;
layout(location = 1) in vec3 nrm;
uniform mat4 vp, model;
out vec3 n, q, w;
void main() { n = mat3(model) * nrm; q = pos; vec4 p = model * vec4(pos, 1.0); w = p.xyz; gl_Position = vp * p; })";
const char *kMeshFs = R"(#version 460 core
in vec3 n, q, w;
uniform vec3 color, eye, lamp, lampColor;
uniform float t, glow;
uniform int mode;  // 0 brass and stone, 1 sun, 2 dark star, 3 crystal, 4 the deck, 5 plain light, 6 gas
out vec4 o;
float hash(vec3 p) { p = fract(p * 0.3183 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float noise(vec3 p) {
  vec3 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  vec2 e = vec2(0.0, 1.0);
  return mix(mix(mix(hash(i), hash(i + e.yxx), f.x), mix(hash(i + e.xyx), hash(i + e.yyx), f.x), f.y),
             mix(mix(hash(i + e.xxy), hash(i + e.yxy), f.x), mix(hash(i + e.xyy), hash(i + e.yyy), f.x), f.y), f.z);
}
void main() {
  vec3 N = normalize(n), V = normalize(eye - w);
  float face = max(dot(N, V), 0.0), rim = pow(1.0 - face, 3.0);
  vec3 c = color;
  if (mode == 1) {
    // white-hot in the middle and deep in colour at the limb, with slow soft cells and a few brighter veins
    float a = noise(q * 2.6 + vec3(0.0, t * 0.12, t * 0.05)), b = noise(q * 6.5 + vec3(a * 2.5, -t * 0.16, 0.0)), v = 1.0 - abs(2.0 * noise(q * 4.0 + b + t * 0.07) - 1.0);
    float heat = 0.30 + 0.62 * face + 0.38 * (a - 0.5) + 0.22 * (b - 0.5) + 0.22 * pow(v, 6.0);
    vec3 deep = color * color * vec3(0.85, 0.60, 0.55);
    c = mix(mix(deep, color, smoothstep(0.15, 0.62, heat)), vec3(1.0, 0.98, 0.92), smoothstep(0.60, 1.05, heat)) * (0.80 + 0.35 * heat) * glow;
  } else if (mode == 2) {
    float a = noise(q * 6.0 + vec3(t * 0.4, 0.0, -t * 0.2));
    c = vec3(0.004, 0.002, 0.008) + color * (1.5 * pow(1.0 - face, 2.2) * (0.6 + 0.8 * a)) * glow;
  } else if (mode == 3) {
    vec3 L = normalize(lamp - w);
    float spark = pow(max(dot(reflect(-L, N), V), 0.0), 24.0);
    c = color * (0.16 + 0.35 * max(dot(N, L), 0.0) + 0.5 * rim + glow) + lampColor * spark * 0.8 + vec3(1.0, 0.95, 0.85) * glow * 0.35 * face;
  } else if (mode == 6) {  // a giant's gas, added on: thick in the middle, slow great cells, a thin bright limb
    float a = noise(q * 2.2 + vec3(0.0, t * 0.10, t * 0.06)), b = noise(q * 5.0 + vec3(a * 3.0, -t * 0.13, 0.0));
    c = color * (0.75 * face * (0.25 + 1.1 * a * a + 0.5 * b * a) + 0.22 * pow(1.0 - face, 2.0) * smoothstep(0.0, 0.25, face)) * glow;
  } else if (mode == 5) {
    c = color * glow;
  } else {
    vec3 L = lamp - w;
    float d2 = dot(L, L);
    L = normalize(L);
    vec3 H = normalize(L + V);
    vec3 light = lampColor * min(1.6, 0.55 / (0.25 + d2));
    float engraved = 1.0;
    if (mode == 4) {
      // an astrolabe: rings, and the marks of a dial
      float r = length(q.xz), a = atan(q.x, -q.z) / 6.2831853;
      float line = 0.0;
      for (int i = 0; i < 4; i++) { float at = i == 0 ? 0.20 : i == 1 ? 0.36 : i == 2 ? 0.475 : 0.53; line = max(line, 1.0 - smoothstep(0.0015, 0.004, abs(r - at))); }
      float m = abs(fract(a * 72.0) - 0.5) * 2.0, five = abs(fract(a * 12.0) - 0.5) * 2.0;
      if (r > 0.475 && r < 0.53) line = max(line, smoothstep(0.90, 0.95, m));
      if (r > 0.36 && r < 0.475) line = max(line, smoothstep(0.985, 0.992, five));
      engraved = 0.35;
      c = color * 0.30;
      light *= 0.8;
      c += vec3(0.9, 0.62, 0.28) * line * 0.10;
      engraved += line * 2.0;
    }
    c = c * (0.05 + light * (max(dot(N, L), 0.0) + 0.12)) * (mode == 4 ? 1.0 : 1.4) + lampColor * color * pow(max(dot(N, H), 0.0), 40.0) * min(1.0, 0.5 / (0.2 + d2)) * engraved + color * rim * 0.12;
    if (mode == 4) c += vec3(0.9, 0.62, 0.28) * (engraved - 0.35) * 0.05;
  }
  o = vec4(c, 1.0);
})";

// far plane; the map is an octahedron unfolded about -z, so its seam lies behind the player
const char *kSkyVs = R"(#version 460 core
uniform mat4 vp;
out vec3 dir;
void main() {
  vec2 ndc = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0;
  mat4 inv = inverse(vp);
  vec4 a = inv * vec4(ndc, -1.0, 1.0), b = inv * vec4(ndc, 1.0, 1.0);
  dir = b.xyz / b.w - a.xyz / a.w;
  gl_Position = vec4(ndc, 1.0, 1.0);
})";
const char *kSkyFs = R"(#version 460 core
in vec3 dir;
uniform sampler2D map;
uniform vec4 front;  // direction of the light's source, rad it has reached (99: all)
out vec4 o;
void main() {
  vec3 d = normalize(dir);
  float off = front.w - acos(clamp(dot(d, front.xyz), -1.0, 1.0)), lit = smoothstep(0.0, 0.7, off), edge = front.w < 9.0 ? smoothstep(-0.25, 0.0, off) * (1.0 - smoothstep(0.0, 0.55, off)) : 0.0;
  d /= abs(d.x) + abs(d.y) + abs(d.z);
  vec2 u = d.z <= 0.0 ? d.xy : (1.0 - abs(d.yx)) * vec2(d.x < 0.0 ? -1.0 : 1.0, d.y < 0.0 ? -1.0 : 1.0);
  vec3 c = texture(map, u * 0.4995 + 0.5).rgb;
  c = c * (lit + 2.2 * edge) + vec3(1.0, 0.62, 0.26) * 0.045 * edge;
  // a grain of noise: the dark steps of 8 bits would show as bands
  float g = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453);
  o = vec4(c + (g - 0.5) / 255.0, 1.0);
})";
const char *kBakeVs = R"(#version 460 core
out vec2 uv;
void main() { uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0; gl_Position = vec4(uv, 0.0, 1.0); })";
const char *kBakeFs = R"(#version 460 core
in vec2 uv;
uniform vec3 deep, cloud, edge;
uniform float seed;
out vec4 o;
float hash(vec3 p) { p = fract(p * 0.3183 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float noise(vec3 p) {
  vec3 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  vec2 e = vec2(0.0, 1.0);
  return mix(mix(mix(hash(i), hash(i + e.yxx), f.x), mix(hash(i + e.xyx), hash(i + e.yyx), f.x), f.y),
             mix(mix(hash(i + e.xxy), hash(i + e.yxy), f.x), mix(hash(i + e.xyy), hash(i + e.yyy), f.x), f.y), f.z);
}
float fbm(vec3 p) { float s = 0.0, a = 0.5; for (int i = 0; i < 6; i++) { s += a * noise(p); p = p * 2.03 + 7.1; a *= 0.5; } return s; }
void main() {
  vec3 d = vec3(uv, 1.0 - abs(uv.x) - abs(uv.y));
  if (d.z < 0.0) d.xy = (1.0 - abs(d.yx)) * vec2(d.x < 0.0 ? -1.0 : 1.0, d.y < 0.0 ? -1.0 : 1.0);
  d.z = -d.z;
  d = normalize(d);
  vec3 p = d * 2.2 + seed * 11.0;
  vec3 warp = vec3(fbm(p + 3.0), fbm(p + 17.0), fbm(p + 31.0));
  float a = fbm(p + warp * 1.9), b = fbm(p * 1.7 - warp * 2.4 + 5.0);
  // a river of cloud across the view, thin elsewhere
  float band = exp(-pow((d.y - 0.22 - 0.35 * d.x + 0.25 * (warp.x - 0.5)) * 2.1, 2.0));
  float dens = smoothstep(0.36, 0.78, a) * (0.25 + 1.1 * band);
  float lanes = smoothstep(0.30, 0.62, b);
  vec3 c = deep * (0.7 + 0.8 * a) + cloud * dens * lanes * 1.5 + edge * pow(dens * lanes, 2.6) * 1.1;
  c += edge * 0.10 * band * pow(max(b, 0.0), 3.0);
  o = vec4(c, 1.0);
})";

// a black hole: light's own path is followed step by step through its pull, so the nebula and the stars bend round it and the far side of the
// disc of fire shows over its top. drawn on a ball round the hole, at the far plane: it only ever covers sky, never a comet or a star to wake.
const char *kHoleVs = R"(#version 460 core
layout(location = 0) in vec3 pos;
uniform mat4 vp;
uniform vec4 hole;  // xyz, radius of the ball
out vec3 w;
void main() { w = hole.xyz + pos * hole.w; vec4 p = vp * vec4(w, 1.0); gl_Position = p.w > 0.0 ? p.xyww : p; })";
const char *kHoleFs = R"(#version 460 core
in vec3 w;
uniform vec4 hole;
uniform vec3 eye;
uniform float t, rs;
uniform sampler2D map;
out vec4 o;
float hash(vec3 p) { p = fract(p * 0.3183 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
vec3 sky(vec3 d) {
  vec3 g = d * 70.0, cell = floor(g);
  float h = hash(cell), k = h > 0.965 ? max(0.0, 1.0 - 3.2 * length(fract(g) - 0.5)) : 0.0;
  d /= abs(d.x) + abs(d.y) + abs(d.z);
  vec2 u = d.z <= 0.0 ? d.xy : (1.0 - abs(d.yx)) * vec2(d.x < 0.0 ? -1.0 : 1.0, d.y < 0.0 ? -1.0 : 1.0);
  return texture(map, u * 0.4995 + 0.5).rgb + vec3(0.8, 0.9, 1.0) * k * k;
}
void main() {
  vec3 dir = normalize(w - eye), c = eye - hole.xyz;
  float b = dot(c, dir), d2 = dot(c, c) - b * b, R = hole.w;
  float half_ = sqrt(max(R * R - d2, 0.0)), start = max(-b - half_, 0.0);
  vec3 p = (c + dir * start) / rs, v = dir;  // in radii of the hole
  float h2 = dot(cross(p, v), cross(p, v)), edge = smoothstep(0.62, 1.0, sqrt(d2) / R), far = R / rs;
  vec3 up = normalize(vec3(0.25, 1.0, 0.32));  // the disc's axis
  vec3 fire = vec3(0.0);
  float through = 1.0;
  bool gone = false;
  float side = dot(p, up);
  for (int i = 0; i < 64; i++) {
    float r = length(p);
    if (r < 1.0) { gone = true; break; }
    if (r > far * 1.02 && dot(p, v) > 0.0) break;
    float ds = clamp(0.16 * r, 0.06, 0.6);
    v += -1.5 * h2 * p / (r * r * r * r * r) * ds * (1.0 - edge);
    vec3 q = p + v * ds;
    float s = dot(q, up);
    if (s * side < 0.0) {
      vec3 x = mix(p, q, side / (side - s));
      float a = length(x);
      if (a > 1.5 && a < 4.2) {
        vec3 e1 = normalize(cross(up, vec3(0.0, 0.0, 1.0))), e2 = cross(up, e1);
        float ang = atan(dot(x, e2), dot(x, e1)), turn = ang + t * 2.2 / (a * sqrt(a)) * 2.0;
        float band = 0.55 + 0.25 * sin(a * 9.0 + 1.3 * sin(turn * 3.0)) + 0.20 * sin(turn * 5.0 + a * 4.0);
        float dens = smoothstep(1.5, 1.8, a) * (1.0 - smoothstep(2.4, 4.2, a)) * band;
        float toward = 1.0 + 0.55 * dot(normalize(cross(up, x)), -dir);  // the side that comes at us is brighter
        fire += through * mix(vec3(1.0, 0.36, 0.08), vec3(1.0, 0.86, 0.62), smoothstep(3.4, 1.6, a)) * dens * 2.0 * toward * toward * toward;
        through *= 1.0 - 0.75 * dens;
      }
    }
    side = s, p = q;
  }
  vec3 back = gone ? vec3(0.0) : sky(normalize(mix(normalize(v), dir, edge)));
  o = vec4(back * through + fire, 1.0);
})";

// far stars: a small quad for each, always as far as the sky
const char *kStarVs = R"(#version 460 core
layout(location = 0) in vec3 pos;
layout(location = 1) in vec3 col;
uniform mat4 vp;
uniform vec3 eye;
uniform float t;
uniform vec4 front;
uniform vec4 lens;  // direction of a black hole and the cosine of its ball's edge: the hole draws the stars there itself
out vec2 uv;
out vec3 c;
void main() {
  int k = gl_VertexID % 6;
  uv = vec2(k == 1 || k == 2 || k == 4 ? 1.0 : -1.0, k == 2 || k == 4 || k == 5 ? 1.0 : -1.0);
  vec3 r = normalize(cross(vec3(0.03, 1.0, 0.02), pos)), u = cross(pos, r);
  float size = 0.0017 + 0.0024 * max(col.r, col.b), tw = 0.82 + 0.18 * sin(t * (1.0 + 2.0 * fract(col.g * 37.0)) + pos.x * 90.0);
  c = dot(pos, lens.xyz) > lens.w ? vec3(0.0) : col * tw;
  float off = front.w - acos(clamp(dot(pos, front.xyz), -1.0, 1.0));
  c *= smoothstep(0.0, 0.3, off) * (front.w < 9.0 ? 1.0 + 3.0 * (1.0 - smoothstep(0.0, 0.8, off)) : 1.0);
  gl_Position = vp * vec4(eye + (pos + (r * uv.x + u * uv.y) * size) * 90.0, 1.0);
})";
const char *kStarFs = R"(#version 460 core
in vec2 uv;
in vec3 c;
out vec4 o;
void main() { float k = max(0.0, 1.0 - dot(uv, uv)); o = vec4(c * k * k, 1.0); })";

// the sheet of space: a net that sinks under every sun and rises over every dark star
const char *kNetVs = R"(#version 460 core
layout(location = 0) in vec3 pos;
uniform mat4 vp;
uniform vec4 body[4];  // xyz, mass
uniform int bodies;
uniform vec3 tint, offset, pulse;  // pulse: x, z, age of the last thing that struck the sheet
out vec3 c;
void main() {
  vec3 p = pos;
  vec3 light = vec3(0.0);
  for (int i = 0; i < bodies; i++) {
    float d2 = dot(p.xz - body[i].xz, p.xz - body[i].xz);
    p.y -= body[i].w * 0.052 / sqrt(d2 + 0.022);
    light += (body[i].w > 0.0 ? vec3(1.0, 0.62, 0.25) : vec3(0.6, 0.25, 1.0)) * exp(-d2 * 9.0) * 0.55 * abs(body[i].w);
  }
  float r = length(p.xz - pulse.xy), front = r - pulse.z * 0.9;
  float ring = exp(-front * front * 90.0) * exp(-pulse.z * 1.3);
  p.y += 0.035 * ring;
  float fade = (1.0 - smoothstep(0.7, 1.55, length(pos.xz - vec2(0.0, -1.0)))) * smoothstep(-0.05, -0.45, pos.z);
  c = (tint * 0.42 + light + vec3(0.9, 0.8, 0.6) * ring) * fade;
  gl_Position = vp * vec4(p + offset, 1.0);
})";
const char *kNetFs = R"(#version 460 core
in vec3 c;
out vec4 o;
void main() { o = vec4(c, 1.0); })";

const char *kGlowVs = R"(#version 460 core
layout(location = 0) in vec3 pos;
layout(location = 1) in vec2 uvIn;
layout(location = 2) in vec3 col;
uniform mat4 vp;
out vec2 uv;
out vec3 c;
void main() { uv = uvIn; c = col; gl_Position = vp * vec4(pos, 1.0); })";
const char *kGlowFs = R"(#version 460 core
in vec2 uv;
in vec3 c;
out vec4 o;
void main() { float k = max(0.0, 1.0 - dot(uv, uv)); o = vec4(c * k * k * k, 1.0); })";
const char *kTextFs = R"(#version 460 core
in vec2 uv;
in vec3 c;
uniform sampler2D atlas;
out vec4 o;
void main() { float n = floor(uv.x * 0.5); o = vec4(c, texture(atlas, vec2(uv.x - 2.0 * n, uv.y)).r * n * 0.01); }  // addText hides the opacity in u: 2 for every 1/100
)";

struct Mesh { unsigned vao = 0; int verts = 0; };
unsigned holeProg, meshProg, skyProg, bakeProg, starProg, netProg, glowProg, textProg, skyTex, skyFbo, atlas, emptyVao, glowVao, glowVbo;
constexpr size_t kGlowBytes = 6 << 20;
constexpr int kSkySize = 1536;
Mesh ball, ring, thinRing, crystal, deck, rod, stars, net;
int bakedWorld = -1;

int loc(unsigned p, const char *n) { return glGetUniformLocation(p, n); }

Mesh upload(const std::vector<float> &v, int stride, const std::vector<int> &sizes) {
  Mesh m;
  unsigned vbo;
  glCreateBuffers(1, &vbo);
  glNamedBufferStorage(vbo, v.size() * 4, v.data(), 0);
  glCreateVertexArrays(1, &m.vao);
  glVertexArrayVertexBuffer(m.vao, 0, vbo, 0, stride * 4);
  int at = 0;
  for (size_t i = 0; i < sizes.size(); i++) {
    glEnableVertexArrayAttrib(m.vao, i);
    glVertexArrayAttribFormat(m.vao, i, sizes[i], GL_FLOAT, GL_FALSE, at * 4);
    glVertexArrayAttribBinding(m.vao, i, 0);
    at += sizes[i];
  }
  m.verts = (int)v.size() / stride;
  return m;
}
void put(std::vector<float> &v, V3 p, V3 n) { v.insert(v.end(), {p.x, p.y, p.z, n.x, n.y, n.z}); }

void makeMeshes() {
  std::vector<float> v;
  // sphere: an octahedron split 5 times
  struct Tri { V3 a, b, c; };
  std::vector<Tri> t;
  const V3 X{1, 0, 0}, Y{0, 1, 0}, Z{0, 0, 1};
  for (float sx : {-1.f, 1.f}) for (float sy : {-1.f, 1.f}) for (float sz : {-1.f, 1.f}) t.push_back({X * sx, Y * sy, Z * sz});
  const std::vector<Tri> octa = t;
  for (int k = 0; k < 4; k++) {
    std::vector<Tri> n;
    for (const Tri &q : t) {
      const V3 ab = unit(q.a + q.b), bc = unit(q.b + q.c), ca = unit(q.c + q.a);
      for (const Tri &s : {Tri{q.a, ab, ca}, Tri{ab, q.b, bc}, Tri{ca, bc, q.c}, Tri{ab, bc, ca}}) n.push_back(s);
    }
    t = n;
  }
  for (Tri q : t) {
    if (dot(cross(q.b - q.a, q.c - q.a), q.a) < 0) std::swap(q.b, q.c);  // all wound outward: drawHoles culls
    put(v, q.a, q.a), put(v, q.b, q.b), put(v, q.c, q.c);
  }
  ball = upload(v, 6, {3, 3}), v.clear();
  // crystal: a tall octahedron, flat faces
  for (Tri q : octa) {
    for (V3 *p : {&q.a, &q.b, &q.c}) p->x *= 0.55f, p->z *= 0.55f;
    V3 n = unit(cross(q.b - q.a, q.c - q.a));
    if (dot(n, q.a + q.b + q.c) < 0) n = n * -1;
    put(v, q.a, n), put(v, q.b, n), put(v, q.c, n);
  }
  crystal = upload(v, 6, {3, 3}), v.clear();
  // rings of radius 1 in the xy plane
  auto torus = [&](float tube, int around, int sides) {
    auto at = [&](int i, int k, V3 &p, V3 &n) {
      const float a = 6.2831853f * i / around, b = 6.2831853f * k / sides;
      n = {std::cos(a) * std::cos(b), std::sin(a) * std::cos(b), std::sin(b)}, p = V3{std::cos(a), std::sin(a), 0} + n * tube;
    };
    for (int i = 0; i < around; i++)
      for (int k = 0; k < sides; k++)
        for (auto c : {std::pair<int, int>{i, k}, {i + 1, k}, {i + 1, k + 1}, {i, k}, {i + 1, k + 1}, {i, k + 1}}) {
          V3 p, n;
          at(c.first, c.second, p, n), put(v, p, n);
        }
    const Mesh m = upload(v, 6, {3, 3});
    v.clear();
    return m;
  };
  ring = torus(0.055f, 56, 10), thinRing = torus(0.018f, 72, 6);
  // rod: along z, 0..1, radius 1
  for (int i = 0; i < 14; i++) {
    const float a = 6.2831853f * i / 14, b = 6.2831853f * (i + 1) / 14;
    const V3 p{std::cos(a), std::sin(a), 0}, q{std::cos(b), std::sin(b), 0}, z{0, 0, 1};
    put(v, p, p), put(v, q, q), put(v, q + z, q), put(v, p, p), put(v, q + z, q), put(v, p + z, p);
    put(v, z, z), put(v, p + z, z), put(v, q + z, z), put(v, {0, 0, 0}, z * -1), put(v, q, z * -1), put(v, p, z * -1);
  }
  rod = upload(v, 6, {3, 3}), v.clear();
  // the deck underfoot, in small tiles
  for (int i = 0; i < 60; i++)
    for (int k = 0; k < 6; k++) {
      const float a = 6.2831853f * i / 60, b = 6.2831853f * (i + 1) / 60, r0 = 0.55f * k / 6, r1 = 0.55f * (k + 1) / 6;
      auto at = [](float ang, float r) { return V3{std::sin(ang) * r, 0, -std::cos(ang) * r}; };
      for (V3 p : {at(a, r0), at(a, r1), at(b, r1), at(a, r0), at(b, r1), at(b, r0)}) put(v, p, Y);
    }
  deck = upload(v, 6, {3, 3}), v.clear();
  // far stars, thicker along the river of the nebula
  uint32_t s = 77;
  auto rnd = [&] { s ^= s << 13, s ^= s >> 17, s ^= s << 5; return (s & 0xffffff) / 16777216.0f; };
  for (int n = 0; n < 2600;) {
    const float z = rnd() * 2 - 1, a = rnd() * 6.2831853f, r = std::sqrt(1 - z * z);
    const V3 d{r * std::cos(a), z, r * std::sin(a)};
    const float off = (d.y - 0.22f - 0.35f * d.x) * 2.1f;
    if (rnd() > 0.35f + 0.65f * std::exp(-off * off)) continue;
    n++;
    const float m = 0.26f + 1.3f * std::pow(rnd(), 6.0f), h = rnd();
    const Rgb c = mix(Rgb{1.0f, 0.80f, 0.62f}, Rgb{0.66f, 0.80f, 1.0f}, h) * m;
    for (int k = 0; k < 6; k++) v.insert(v.end(), {d.x, d.y, d.z, c.r, c.g, c.b});
  }
  stars = upload(v, 6, {3, 3}), v.clear();
  // the net, in 5 cm pieces
  auto line = [&](V3 a, V3 b) {
    const int n = (int)(len(b - a) / 0.05f);
    for (int i = 0; i < n; i++)
      for (int e = 0; e < 2; e++) { const V3 p = a + (b - a) * ((float)(i + e) / n); v.insert(v.end(), {p.x, p.y, p.z}); }
  };
  for (int i = 0; i <= 30; i++) line({-1.5f + 0.1f * i, 0.66f, -0.05f}, {-1.5f + 0.1f * i, 0.66f, -2.55f});
  for (int i = 0; i <= 25; i++) line({-1.5f, 0.66f, -0.05f - 0.1f * i}, {1.5f, 0.66f, -0.05f - 0.1f * i});
  net = upload(v, 3, {3});
}

// paints the nebula of world w. leaves the framebuffer binding and viewport as they were.
void bakeSky(int w) {
  int fbo, view[4];
  glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fbo);
  glGetIntegerv(GL_VIEWPORT, view);
  glBindFramebuffer(GL_FRAMEBUFFER, skyFbo);
  glViewport(0, 0, kSkySize, kSkySize);
  const bool cut = glIsEnabled(GL_SCISSOR_TEST);
  glDisable(GL_SCISSOR_TEST);
  glDisable(GL_DEPTH_TEST);
  glUseProgram(bakeProg);
  const SkyTint &k = kSky[w];
  glUniform3f(loc(bakeProg, "deep"), k.a.r, k.a.g, k.a.b), glUniform3f(loc(bakeProg, "cloud"), k.b.r, k.b.g, k.b.b), glUniform3f(loc(bakeProg, "edge"), k.c.r, k.c.g, k.c.b);
  glUniform1f(loc(bakeProg, "seed"), 1.0f + w);
  glBindVertexArray(emptyVao);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glEnable(GL_DEPTH_TEST);
  glBindFramebuffer(GL_FRAMEBUFFER, fbo);
  glViewport(view[0], view[1], view[2], view[3]);
  if (cut) glEnable(GL_SCISSOR_TEST);
  bakedWorld = w;
}

float eyeDist(const Mat4 &vp, V3 p) { return vp.m[3] * p.x + vp.m[7] * p.y + vp.m[11] * p.z + vp.m[15]; }
// the eye, back out of the view-projection: the point both clip x, y and w of which are 0
V3 eyeOf(const Mat4 &vp) {
  const V3 a{vp.m[0], vp.m[4], vp.m[8]}, b{vp.m[1], vp.m[5], vp.m[9]}, c{vp.m[3], vp.m[7], vp.m[11]};
  const float d = dot(a, cross(b, c));
  return (cross(b, c) * -vp.m[12] + cross(c, a) * -vp.m[13] + cross(a, b) * -vp.m[15]) * (1 / d);
}

// one batch of additive light: soft streaks and round glows. 8 floats a vertex: pos, uv, colour.
struct Glow {
  const Mat4 &vp;
  V3 eye;
  std::vector<float> v;
  void quad(const V3 p[4], const float uv[4][2], const Rgb c[4]) {
    for (int i = 0; i < 4; i++)
      if (eyeDist(vp, p[i]) < 0.1f) return;
    for (int i : {0, 1, 2, 0, 2, 3}) v.insert(v.end(), {p[i].x, p[i].y, p[i].z, uv[i][0], uv[i][1], c[i].r, c[i].g, c[i].b});
  }
  // facing the eye, soft across, r = half width at each end
  void beam(V3 a, V3 b, float ra, float rb, Rgb ca, Rgb cb) {
    V3 n = cross(b - a, eye - a);
    const float l = len(n);
    if (l < 1e-7f) return;
    n = n * (1 / l);
    const V3 p[4] = {a - n * ra, b - n * rb, b + n * rb, a + n * ra};
    const float uv[4][2] = {{-1, 0}, {-1, 0}, {1, 0}, {1, 0}};
    const Rgb c[4] = {ca, cb, cb, ca};
    quad(p, uv, c);
  }
  void spot(V3 at, float r, Rgb c) {
    const V3 f = unit(eye - at), x = unit(cross({0, 1, 0.001f}, f)), y = cross(f, x);
    const V3 p[4] = {at - x * r - y * r, at + x * r - y * r, at + x * r + y * r, at - x * r + y * r};
    const float uv[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
    const Rgb k[4] = {c, c, c, c};
    quad(p, uv, k);
  }
  // a glint: long thin rays
  void rays(V3 at, float r, Rgb c, int n, float turn) {
    const V3 f = unit(eye - at), x = unit(cross({0, 1, 0.001f}, f)), y = cross(f, x);
    for (int i = 0; i < n; i++) {
      const float a = turn + 6.2831853f * i / n;
      beam(at, at + (x * std::cos(a) + y * std::sin(a)) * r, r * 0.045f, r * 0.004f, c, c * 0.0f);
    }
  }
  void circle(V3 at, V3 x, V3 y, float r, float width, Rgb c, int n = 64) {
    for (int i = 0; i < n; i++) {
      const float a = 6.2831853f * i / n, b = 6.2831853f * (i + 1) / n;
      beam(at + (x * std::cos(a) + y * std::sin(a)) * r, at + (x * std::cos(b) + y * std::sin(b)) * r, width, width, c, c);
    }
  }
};

void glowState(bool on) {
  if (on) glEnable(GL_BLEND), glBlendFunc(GL_ONE, GL_ONE), glDepthMask(GL_FALSE);
  else glDepthMask(GL_TRUE), glDisable(GL_BLEND);
}
void drawBatch(const Mat4 &vp, unsigned prog, const std::vector<float> &v) {
  if (v.empty()) return;
  const size_t verts = std::min(v.size() / 8, kGlowBytes / 32) / 3 * 3;
  glNamedBufferSubData(glowVbo, 0, verts * 32, v.data());
  glUseProgram(prog);
  glUniformMatrix4fv(loc(prog, "vp"), 1, GL_FALSE, vp.m);
  glBindVertexArray(glowVao);
  glDrawArrays(GL_TRIANGLES, 0, (int)verts);
}

struct Painter {
  const Mat4 &vp;
  V3 eye, lamp;
  Rgb lampColor;
  float t;
  void begin() {
    glUseProgram(meshProg);
    glUniformMatrix4fv(loc(meshProg, "vp"), 1, GL_FALSE, vp.m);
    glUniform3f(loc(meshProg, "eye"), eye.x, eye.y, eye.z), glUniform3f(loc(meshProg, "lamp"), lamp.x, lamp.y, lamp.z);
    glUniform3f(loc(meshProg, "lampColor"), lampColor.r, lampColor.g, lampColor.b);
  }
  void mesh(const Mesh &m, const Mat4 &model, int mode, Rgb c, float glow = 1, float time = 0) {
    glUniformMatrix4fv(loc(meshProg, "model"), 1, GL_FALSE, model.m);
    glUniform3f(loc(meshProg, "color"), c.r, c.g, c.b);
    glUniform1i(loc(meshProg, "mode"), mode), glUniform1f(loc(meshProg, "glow"), glow), glUniform1f(loc(meshProg, "t"), t + time);
    glBindVertexArray(m.vao);
    glDrawArrays(GL_TRIANGLES, 0, m.verts);
  }
};
Mat4 scaled(float x, float y, float z) { Mat4 m; m.m[0] = x, m.m[5] = y, m.m[10] = z; return m; }
Mat4 turn(V3 axis, float a) { const V3 n = unit(axis) * std::sin(a / 2); const float q[4] = {n.x, n.y, n.z, std::cos(a / 2)}; return rotation(q); }
Mat4 move(V3 p) { return translation(p.x, p.y, p.z); }

Rgb sunColour(float mass) { return mass < 0 ? kViolet : mass < 0.75f ? Rgb{1.0f, 0.50f, 0.22f} : mass < 1.1f ? kGold : Rgb{0.42f, 0.62f, 1.0f}; }
Rgb cometColour(float hue) {
  auto k = [&](float o) { return 0.55f + 0.45f * std::cos(6.2831853f * (hue + o)); };
  return {k(0.55f), k(0.85f), k(0.1f)};
}
float pulse(float t, float rate) { return 0.5f + 0.5f * std::sin(t * rate); }

void trail(Glow &g, const std::deque<V3> &p, Rgb c, float bright) {
  const int n = (int)p.size();
  for (int i = 1; i < n; i++) {
    if (p[i].y < -50 || p[i - 1].y < -50) continue;
    const float u = (float)i / n, w = (float)(i - 1) / n;
    const Rgb a = c * (bright * w * w), b = c * (bright * u * u);
    g.beam(p[i - 1], p[i], 0.003f + 0.011f * w, 0.003f + 0.011f * u, a, b);
    if (u > 0.5f) g.beam(p[i - 1], p[i], 0.004f * w, 0.004f * u, kWhite * (bright * (w - 0.5f)), kWhite * (bright * (u - 0.5f)));
  }
}
// a whole path as a thin thread, up to `upto` of it. every `gap`-th piece only (dots).
void thread(Glow &g, const std::vector<V3> &p, float width, Rgb c, float upto = 1, int gap = 1) {
  const int n = (int)(p.size() * upto);
  for (int i = 2; i < n; i += 2)
    if (len(p[i] - p[i - 2]) < 0.25f && (i / 2) % gap == 0) g.beam(p[i - 2], p[i], width, width, c, c);
}

// a giant's size, 1 = whole: breathing, falling in just before the blast, grown back after a try
float giantSize(const play::Play &p, const Body &b, float t) {
  const float when = p.flightTime(), back = std::clamp((p.clock - p.quietAt) / 0.7f, 0.0f, 1.0f);
  if (blown(b, when)) return 0;
  const float fall = when > 0 ? std::clamp((b.fuse - when) / 0.18f, 0.35f, 1.0f) : back * back * (3 - 2 * back);
  return fall * (1 + 0.02f * std::sin(t * 1.3f));
}
// pre: additive, no depth write. the front half only, so every pixel is paid once
void drawGas(Painter &m, const Scene &s) {
  if (!s.play) return;
  const float when = s.play->flightTime();
  glEnable(GL_CULL_FACE), glCullFace(GL_BACK);
  for (const Body &b : s.play->bodies) {
    if (b.kind != Body::Giant || blown(b, when)) continue;
    const float r = bodyRadius(b) * giantSize(*s.play, b, s.clock), fear = when > 0 ? std::exp((when - b.fuse) * 3) : 0;
    m.begin();
    m.mesh(ball, move(b.pos) * turn({0.2f, 1, 0.1f}, s.clock * 0.05f) * scaled(r, r, r), 6, mix({1.0f, 0.26f, 0.08f}, {1.0f, 0.7f, 0.45f}, fear), 1.3f + 1.2f * fear);
  }
  glDisable(GL_CULL_FACE);
}

void drawPlay(Painter &m, Glow &g, const Scene &s) {
  const play::Play &p = *s.play;
  const float t = s.clock, bright = s.hdr ? 1.25f : 1.0f;
  const float when = p.flightTime();
  for (size_t i = 0; i < p.bodies.size(); i++) {
    const Body &b = p.bodies[i];
    const V3 at = bodyAt(b, when);
    const float r = bodyRadius(b);
    const Rgb c = b.kind == Body::Giant ? Rgb{1.0f, 0.30f, 0.10f} : b.kind == Body::Pulsar ? Rgb{0.55f, 0.85f, 1.0f} : b.kind == Body::Hole ? Rgb{1.0f, 0.5f, 0.2f} : sunColour(b.mass);
    const Mat4 spin = move(at) * turn({0.2f, 1, 0.1f}, t * 0.15f + i);
    if (b.kind == Body::Giant) {
      const float since = when - b.fuse;
      if (since < 0) {  // its heart; the gas is drawGas. it grows restless as the end comes
        const float k = giantSize(p, b, t), fear = when > 0 ? std::exp(since * 3) : 0;
        m.mesh(ball, spin * scaled(kGiantHeart * k, kGiantHeart * k, kGiantHeart * k), 1, mix({1.0f, 0.45f, 0.15f}, kWhite, 0.6f * fear), 1 + fear);
        g.spot(at, r * 2.1f * k, c * (0.20f + 0.35f * fear)), g.spot(at, r * 0.9f, kGold * (0.25f + 0.5f * fear));
      } else {
        const Rgb cold = {0.55f, 0.85f, 1.0f};
        m.mesh(ball, spin * scaled(0.02f, 0.02f, 0.02f), 1, cold, 1.5f);
        const float flash = std::exp(-since * 5), shell = since * kShellSpeed, left = std::max(0.0f, 1 - shell / kShellReach);
        g.spot(at, 0.10f + 0.42f * flash, mix(cold, {1.0f, 0.75f, 0.5f}, flash) * (0.45f + 0.30f * flash)), g.spot(at, 0.04f, kWhite * 0.6f), g.rays(at, 0.13f + 0.5f * flash, cold * (0.5f + 0.5f * flash), 6, t * 0.3f);
        // the shell: where these are is where the push is
        for (int k = 0; k < 130 && left > 0; k++) {
          const float z = 1 - 2 * (k + 0.5f) / 130, a = k * 2.399963f, h = std::sqrt(1 - z * z), rough = 1 + 0.10f * std::sin(k * 7.7f);
          const V3 d = {h * std::cos(a), z, h * std::sin(a)};
          const Rgb hot = mix({1.0f, 0.35f, 0.15f}, k % 3 ? kGold : Rgb{0.4f, 0.75f, 1.0f}, 0.6f);
          g.beam(at + d * (shell * rough * 0.86f), at + d * (shell * rough), 0.002f, 0.007f, hot * 0.0f, hot * (0.9f * left));
          if (k % 2 == 0) g.spot(at + d * (shell * rough), 0.05f + 0.10f * shell, hot * (0.16f * left));
        }
        // and the cloud that stays
        const float cloud = std::min(1.0f, since * 2) * std::exp(-since * 0.35f);
        for (int k = 0; k < 14; k++) {
          const V3 d = unit({std::sin(k * 2.1f), std::cos(k * 3.7f), std::sin(k * 5.3f + 1)});
          g.spot(at + d * (0.10f + 0.10f * std::sqrt(since)), 0.13f, mix({0.9f, 0.25f, 0.2f}, {0.2f, 0.5f, 0.9f}, (k % 5) / 4.0f) * (0.10f * cloud));
        }
      }
    } else if (b.kind == Body::Hole) {
      m.mesh(ball, spin * scaled(r * 0.98f, r * 0.98f, r * 0.98f), 5, {0, 0, 0});  // the rest is drawHoles
    } else m.mesh(ball, spin * scaled(r, r, r), b.mass > 0 ? 1 : 2, c, b.kind == Body::Pulsar ? 1.5f : 1.0f, 9.0f * i);
    if (b.kind == Body::Pulsar) {
      // two beams, a lighthouse's: bright at the root, and motes that ride outward show which way it pushes
      const V3 beam = beamDir(b, p.sky), x = {-beam.y, beam.x, 0};
      for (float side : {-1.0f, 1.0f}) {
        const V3 d = beam * side;
        for (int k = 0; k < 8; k++) {
          const float u = k / 8.0f, w = (k + 1) / 8.0f, wide = kBeamWidth * 0.95f;
          const auto lit = [&](float q) { return 0.42f * (1 - q) * (1 - q) + 0.02f; };
          g.beam(at + d * (kBeamLength * u), at + d * (kBeamLength * w), r + (wide - r) * std::min(1.0f, u * 3), r + (wide - r) * std::min(1.0f, w * 3), c * lit(u), c * lit(w));
          g.beam(at + d * (kBeamLength * u), at + d * (kBeamLength * w), 0.010f, 0.010f, kWhite * lit(u), kWhite * lit(w));
        }
        for (int k = 0; k < 9; k++) {
          const float u = std::fmod(k / 9.0f + t * 0.9f, 1.0f), off = std::sin(k * 2.4f) * 0.6f * kBeamWidth;
          g.spot(at + d * (kBeamLength * u) + x * off + V3{0, 0, std::cos(k * 5.1f) * 0.5f * kBeamWidth}, 0.008f, c * (1.1f * (1 - u)));
        }
      }
      // it beats: a flash each half turn
      const float beat = 3.14159265f / std::max(0.1f, std::fabs(b.orbitW)), since = std::fmod(p.sky, beat) / play::kSlow, flash = std::exp(-since * 6);
      g.spot(at, r * (5 + 5 * flash), c * (0.6f + 0.5f * flash)), g.spot(at, r * 2, kWhite * 0.6f), g.rays(at, r * (6 + 5 * flash), c * 0.5f, 6, t * 0.3f);
    } else if (b.kind == Body::Hole || b.kind == Body::Giant) {
    } else if (b.mass > 0) {
      g.spot(at, r * 5.5f, c * (s.hdr ? 0.24f : 0.34f)), g.spot(at, r * 2.0f, c * (s.hdr ? 0.22f : 0.45f));
      g.rays(at, r * 4.2f, c * (0.16f + 0.05f * pulse(t, 0.9f)), 10, t * 0.05f + i);
    } else {
      // light falling away from it: rings that widen and fade
      for (int k = 0; k < 3; k++) {
        const float u = std::fmod(t * 0.35f + k / 3.0f, 1.0f);
        const V3 f = unit(g.eye - at), x = unit(cross({0, 1, 0.001f}, f));
        g.circle(at, x, cross(f, x), r * (1.1f + 2.4f * u), 0.004f, c * (0.55f * (1 - u) * u * 3 * bright), 40);
      }
      g.spot(at, r * 3, c * 0.22f);
    }
    if (b.orbitR > 0) g.circle(b.pos, {1, 0, 0}, {0, 1, 0}, b.orbitR, 0.0025f, c * 0.35f, 56);
    // the empty point a pair turns round
    if (b.orbitR > 0 && i && len(b.pos - p.bodies[i - 1].pos) < 1e-4f) g.spot(b.pos, 0.012f, kWhite * 0.5f), g.beam(at, bodyAt(p.bodies[i - 1], when), 0.0015f, 0.0015f, c * 0.18f, c * 0.18f);
    if (p.showsPlace((int)i)) {  // where it belongs: an empty hoop, breathing, and a thread to it
      const V3 f = unit(g.eye - b.sol), x = unit(cross({0, 1, 0.001f}, f));
      const float k = 0.55f + 0.25f * std::sin(t * 2.2f);
      g.circle(b.sol, x, cross(f, x), r * 1.75f, 0.004f, kGold * k, 48), g.circle(b.sol, x, cross(f, x), r * 0.5f, 0.0025f, kGold * (k * 0.6f), 32);
      g.beam(at, b.sol, 0.0015f, 0.0015f, kGold * 0.30f, kGold * 0.30f);
    }
    if (b.movable) {
      // a brass hoop says: you can hold this. it warms as a hand comes near.
      float near = 0;
      for (int k = 0; k < 2; k++) near = std::max(near, p.sunIn[k] == (int)i ? 1.0f : std::clamp(1.6f - len(s.hands[k].pos - at) / play::kGrabSun, 0.0f, 0.6f)), near = std::max(near, !p.orrery && s.hands[k].tracked && p.sunIn[k] < 0 && p.sunFor(k, s.hands[k].pos) == (int)i ? 0.3f : 0.0f);
      const float R = b.kind == Body::Pulsar ? 0.055f : b.kind == Body::Hole ? r * 2.6f : r * 1.75f;
      m.mesh(ring, move(at) * turn({1, 0.3f, 0}, 1.2f + 0.3f * std::sin(t * 0.5f)) * turn({0, 0, 1}, t * 0.4f) * scaled(R, R, R), 0, mix({0.9f, 0.62f, 0.30f}, {1.6f, 1.2f, 0.7f}, near));
      if (near > 0) g.spot(at, r * 3.2f, kGold * (0.35f * near));
    }
  }
  // gates: two hoops with the same swirl
  for (size_t i = 0; i < p.level.gates.size(); i++)
    for (int e = 0; e < 2; e++) {
      const V3 at = e ? p.level.gates[i].b : p.level.gates[i].a;
      const Rgb c = e ? Rgb{1.0f, 0.45f, 0.75f} : kTeal;
      const V3 f = unit(g.eye - at), x = unit(cross({0, 1, 0.001f}, f)), y = cross(f, x);
      g.circle(at, x, y, kGateReach, 0.006f, c * (0.9f * bright));
      for (int k = 0; k < 20; k++) {
        const float u = std::fmod(k / 20.0f + t * 0.22f, 1.0f), rr = kGateReach * (e ? u : 1 - u), a = k * 2.4f + t * (e ? 1.0f : -1.0f) + 5 * u;
        g.spot(at + (x * std::cos(a) + y * std::sin(a)) * rr, 0.009f, c * (1.2f * u * (1 - u) * 3));
      }
      g.spot(at, kGateReach * 1.5f, c * 0.13f);
    }
  // the stars to wake
  for (size_t i = 0; i < p.level.stars.size(); i++) {
    const V3 at = p.level.stars[i];
    const float lit = p.litAt[i] >= 0 ? 1.0f : 0.0f, age = p.clock - p.litAt[i], flash = lit * std::exp(-age * 3);
    const float size = 0.030f * (1 + 0.5f * flash);
    const Rgb c = lit ? kGold : kIce;
    m.mesh(crystal, move(at) * turn({0, 1, 0}, t * (0.5f + lit * 1.4f) + i) * scaled(size, size, size), 3, c, lit * (0.9f + flash) + 0.10f * pulse(t + i, 1.6f));
    const V3 f = unit(g.eye - at), x = unit(cross({0, 1, 0.001f}, f)), y = cross(f, x);
    if (!lit && (p.aimLit >> i & 1)) g.circle(at, x, y, kStarReach, 0.005f, kGold * 0.9f, 36), g.spot(at, 0.10f, kGold * 0.45f);  // the path being aimed goes through it
    else if (!lit) g.circle(at, x, y, kStarReach, 0.0022f, kIce * (0.20f + 0.10f * pulse(t + i, 1.6f)), 36), g.spot(at, 0.075f, kIce * 0.16f);
    else {
      g.spot(at, 0.13f, kGold * (0.5f * bright)), g.rays(at, 0.10f + 0.22f * flash, kGold * (0.7f + flash), 4, 0.785f + 0.2f * std::sin(t));
      if (age < 1.2f) g.circle(at, x, y, kStarReach + age * 0.32f, 0.006f, kGold * (1.1f * std::exp(-age * 3)), 40);
    }
  }
  // the constellation, once whole
  if (p.solved()) {
    const float grow = (p.clock - p.solvedAt) * 1.6f - 0.4f;
    for (size_t i = 0; i + 1 < p.level.stars.size(); i++) {
      const float u = std::clamp(grow - i, 0.0f, 1.0f);
      const V3 a = p.level.stars[i], b = a + (p.level.stars[i + 1] - a) * u;
      if (u > 0) g.beam(a, b, 0.0035f, 0.0035f, kGold * 0.8f, kGold * 0.8f), g.beam(a, b, 0.018f, 0.018f, kGold * 0.16f, kGold * 0.16f);
    }
  }
  if (s.ghosts)
    for (size_t i = 0; i < p.ghosts.size(); i++) thread(g, p.ghosts[i], 0.0028f, kIce * (0.10f + 0.07f * (i + 3 - p.ghosts.size())));
  if (p.solved()) thread(g, p.path, 0.004f, kGold * 0.5f);

  // near misses: from the way to the star it passes, so the eye sees on which side, and how deep. warmer the closer
  if (p.preview && !p.solved() && !p.orrery && (p.holder >= 0 || p.comets.empty()))
    for (const play::Play::Gap &q : p.holder >= 0 ? p.aimGaps : p.missGaps) {
      const float k = std::clamp(1 - (q.d - kStarReach) / (0.35f - kStarReach), 0.0f, 1.0f), live = p.holder >= 0 ? 1.0f : 0.6f;
      const Rgb c = mix(kIce, kGold, k) * ((0.15f + 0.75f * k) * live);
      g.beam(q.way, q.star, 0.0022f, 0.0022f, c, c), g.spot(q.way, 0.014f, c * 1.4f);
    }

  // the cradle, and the sling drawn from it
  if (!p.orrery && !p.solved()) {
    const V3 at = p.level.cradle;
    const bool ready = p.comets.empty() && p.holder < 0;
    float near = 0;
    for (int k = 0; k < 2; k++) near = std::max(near, std::clamp(1.7f - len(s.hands[k].pos - at) / play::kGrabCradle, 0.0f, 1.0f));
    for (int k = 0; k < 2; k++) {
      const float R = 0.062f - 0.012f * k;
      m.mesh(thinRing, move(at) * turn({k ? 1.0f : 0.2f, 1, 0}, t * (k ? 0.7f : -0.5f)) * scaled(R, R, R), 0, {1.5f, 1.05f, 0.55f});
    }
    if (ready) g.spot(at, 0.018f + 0.004f * pulse(t, 3), kWhite * 0.9f), g.spot(at, 0.09f, kTeal * (0.20f + 0.15f * pulse(t, 3) + 0.4f * near));
  }
  if (p.holder >= 0) {
    const V3 real = s.hands[p.holder].pos, hand = p.held(real);
    if (len(real - hand) > 0.03f) g.beam(real, hand, 0.0015f, 0.0015f, kTeal * 0.35f, kTeal * 0.10f), g.spot(real, 0.03f, kTeal * 0.5f);  // held from afar
    const Rgb c = cometColour(0.13f * p.throws);
    const V3 from = p.throwing ? hand : p.anchor;
    const float pull = std::min(1.0f, len(p.launchVelocity(p.holder, real)) / kMaxSpeed);
    if (!p.throwing) {
      g.beam(p.anchor, hand, 0.003f, 0.007f, c * 0.9f, c * 0.4f), g.beam(p.anchor, hand, 0.016f, 0.030f, c * (0.25f + 0.4f * pull), c * 0.08f);
      for (size_t i = 3; i < p.aim.size(); i += 3) {
        const float u = 1 - (float)i / p.aim.size();
        g.spot(p.aim[i], 0.007f + 0.004f * u, mix(c, kWhite, 0.5f) * (0.25f + 0.85f * u));
      }
    }
    g.spot(from, 0.030f + 0.012f * pull, kWhite), g.spot(from, 0.11f + 0.05f * pull, c * 0.7f);
  }
  for (const play::Comet &k : p.comets) {
    const Rgb c = cometColour(k.hue);
    trail(g, k.trail, c, bright);
    if (k.f.state == Flight::Flying) {
      m.mesh(ball, move(k.f.p) * scaled(0.011f, 0.011f, 0.011f), 5, kWhite, 1.5f);
      g.spot(k.f.p, 0.032f, mix(c, kWhite, 0.5f) * bright), g.spot(k.f.p, 0.10f, c * (0.45f * bright));
    } else if (!k.trail.empty()) {
      const float u = (float)k.trail.size() / play::kTrail;  // burnt or lost: a last flare as the tail runs in
      g.spot(k.f.p, 0.05f + 0.25f * (1 - u), (k.f.state == Flight::Burnt ? kGold : c) * (0.8f * u * u));
    }
  }
  if (p.orrery) g.circle(kCentre, {0, 1, 0}, {0, 0, 1}, 0.62f, 0.004f, kTeal * 0.5f, 90), g.circle(kCentre, {0, 1, 0}, {0, 0, 1}, 0.31f, 0.002f, kTeal * 0.25f, 60);
}

// a brass pointer in each hand, its hoop where things are taken
void drawHands(Painter &m, Glow &g, const Scene &s) {
  for (int k = 0; k < 2; k++) {
    if (!s.poses[k].shown) continue;
    const HandPose &h = s.poses[k];
    if (eyeDist(m.vp, {h.pos[0], h.pos[1], h.pos[2]}) < 0.16f) continue;
    const V3 tip = s.hands[k].pos;
    const Mat4 at = translation(h.pos[0], h.pos[1], h.pos[2]) * rotation(h.quat);
    const Rgb brass = {1.0f, 0.70f, 0.36f};
    m.mesh(rod, at * translation(0, 0, -0.055f) * scaled(0.0045f, 0.0045f, 0.075f), 0, brass);
    m.mesh(rod, at * translation(0, 0, 0.005f) * scaled(0.011f, 0.011f, 0.075f), 0, {0.30f, 0.20f, 0.14f});
    m.mesh(ball, at * translation(0, 0, 0.085f) * scaled(0.013f, 0.013f, 0.013f), 0, brass);
    const bool holds = s.hands[k].trigger || s.hands[k].grip;
    const float R = holds ? 0.018f : 0.025f;
    m.mesh(ring, move(tip) * rotation(h.quat) * scaled(R, R, R), 0, brass);
    g.spot(tip, 0.035f, (holds ? kGold : kTeal) * (holds ? 0.55f : 0.25f));
  }
}

int glyph(unsigned char c) { return c >= 32 && c < 127 ? c - 32 : '?' - 32; }

// ---- the opening film (game/intro.h) ----
// a letter as a constellation: strokes between stars, x and y 0..1 in the letter's box
struct Stroke { int n; float p[9][2]; };
const std::vector<Stroke> &letterOf(char c) {
  static const std::vector<Stroke> P = {{6, {{0, 0}, {0, 1}, {0.65f, 1}, {1, 0.74f}, {0.65f, 0.45f}, {0, 0.45f}}}}, E = {{4, {{1, 1}, {0, 1}, {0, 0}, {1, 0}}}, {2, {{0, 0.52f}, {0.85f, 0.52f}}}},
                                   R = {{6, {{0, 0}, {0, 1}, {0.62f, 1}, {0.92f, 0.74f}, {0.62f, 0.48f}, {0, 0.48f}}}, {2, {{0.62f, 0.48f}, {1, 0}}}}, I = {{2, {{0.5f, 0}, {0.5f, 1}}}},
                                   H = {{2, {{0, 0}, {0, 1}}}, {2, {{1, 0}, {1, 1}}}, {2, {{0, 0.52f}, {1, 0.52f}}}}, L = {{3, {{0, 1}, {0, 0}, {1, 0}}}},
                                   O = {{9, {{0.5f, 0}, {0.13f, 0.17f}, {0, 0.5f}, {0.13f, 0.83f}, {0.5f, 1}, {0.87f, 0.83f}, {1, 0.5f}, {0.87f, 0.17f}, {0.5f, 0}}}}, N = {{4, {{0, 0}, {0, 1}, {1, 0}, {1, 1}}}};
  return c == 'P' ? P : c == 'E' ? E : c == 'R' ? R : c == 'I' ? I : c == 'H' ? H : c == 'L' ? L : c == 'O' ? O : N;
}
void drawIntro(Painter &m, Glow &g, float t, float clock) {
  using namespace intro;
  const V3 eye0 = m.eye;
  const float width = textWidth("PERIHELION", kTitleEm);
  const V3 at = comet(t, width);
  const float shine = cometLight(t), reveal = ramp(t, kReveal, kReveal + 1.4f);
  // the sun: a dim ember that wakes. the title's own sun has the same place, size and spin, and takes over at the reveal
  const float r = bodyRadius(Body()) * sunSize(t), s = t - kIgnite;
  if (reveal <= 0) m.mesh(ball, move(kSun) * turn({0.2f, 1, 0.1f}, clock * 0.15f) * scaled(r, r, r), 1, s < 0 ? Rgb{0.5f, 0.16f, 0.06f} : kGold, s < 0 ? 0.25f * ramp(t, 0.3f, 1.8f) * (0.8f + 0.2f * std::sin(t * 2)) : 1.0f + 0.8f * std::exp(-s * 2));
  if (s < 0) g.spot(kSun, 0.10f, Rgb{0.7f, 0.25f, 0.08f} * (0.35f * ramp(t, 0.3f, 1.8f) * (0.8f + 0.2f * std::sin(t * 2))));
  else {
    const float flash = std::exp(-s * 1.6f), on = 1 - reveal;
    g.spot(kSun, r * 5.5f, kGold * (0.34f * on)), g.spot(kSun, r * 2, kGold * (0.45f * on)), g.rays(kSun, r * 4.2f, kGold * (0.2f * on), 10, clock * 0.05f);
    g.spot(kSun, 0.6f + 1.8f * ramp(s, 0, 0.5f), Rgb{1.0f, 0.66f, 0.30f} * (0.55f * flash)), g.rays(kSun, 0.5f + 2.6f * ramp(s, 0, 0.6f), kGold * (0.6f * flash), 12, 0.2f + 0.1f * s);
    // rings of light that race out past the player
    for (int k = 0; k < 3; k++) {
      const float q = s - 0.22f * k;
      if (q > 0 && q < 2.2f) g.circle(kSun, {1, 0, 0}, {0, 1, 0.25f}, 0.2f + q * 3.2f, 0.010f + 0.02f * q, kGold * (0.55f * std::exp(-q * 2.2f)), 96);
    }
  }
  // dust hanging in the dark, seen only in the comet's light: it gives the space its depth
  if (shine > 0 && t < kWord + 2)
    for (int k = 0; k < 520; k++) {
      auto rnd = [&](float q) { const float v = std::sin(k * q) * 43758.5453f; return v - std::floor(v); };
      const V3 p = {(rnd(12.9898f) - 0.5f) * 4.4f, 0.2f + rnd(78.233f) * 3.0f, 3.5f - rnd(37.719f) * 9.0f};
      if (len(p - eye0) < 0.7f) continue;  // none in the eye
      const V3 d = p - at;
      const float k2 = std::min(1.0f, 0.45f / (0.05f + dot(d, d))) * shine;
      if (k2 > 0.02f) g.spot(p, 0.007f + 0.007f * rnd(3.3f), mix(kIce, kWhite, 0.4f) * k2);
    }
  // the name: ten sleeping constellations that the comet wakes one by one
  const float asleep = ramp(t, kIgnite + 0.6f, kIgnite + 2.2f), gone = 1 - ramp(t, kWhole + 0.25f, kWhole + 1.5f), flare = t > kWhole ? std::exp(-(t - kWhole) * 2.2f) : 0;
  float pen = -width / 2;
  for (int i = 0; i < kLetters && asleep > 0 && gone > 0; i++) {
    const char ch = "PERIHELION"[i];
    const float adv = textWidth(std::string(1, ch), kTitleEm), age = t - letterAt(i), x0 = pen + 0.17f * adv, wide = 0.66f * adv, y0 = kTitleY - 0.31f * kTitleEm, tall = 0.64f * kTitleEm;
    pen += adv;
    const float wake = std::exp(-std::max(0.0f, age) * 2.5f);
    for (const Stroke &q : letterOf(ch))
      for (int j = 0; j < q.n; j++) {
        const V3 p = {x0 + wide * q.p[j][0], y0 + tall * q.p[j][1], kTitleZ};
        const float tw = 0.75f + 0.25f * std::sin(clock * 3 + i * 5.1f + j * 2.3f);
        if (age < 0) g.spot(p, 0.019f, kIce * (0.8f * asleep * tw));
        else g.spot(p, 0.017f + 0.03f * wake + 0.02f * flare, mix(kGold, kWhite, 0.35f + 0.5f * wake) * (0.95f * gone)), g.spot(p, 0.06f + 0.05f * wake, kGold * ((0.16f + 0.35f * wake + 0.3f * flare) * gone));
        if (j + 1 < q.n && age > 0) {  // the lines run from star to star
          const V3 to = {x0 + wide * q.p[j + 1][0], y0 + tall * q.p[j + 1][1], kTitleZ};
          const float u = std::clamp(age * 9 - j, 0.0f, 1.0f);
          const V3 e = p + (to - p) * u;
          const Rgb c = mix(kGold, kWhite, 0.6f * wake + 0.5f * flare) * ((0.75f + 0.6f * flare) * gone);
          if (u > 0) g.beam(p, e, 0.008f + 0.008f * flare, 0.008f + 0.008f * flare, c, c), g.beam(p, e, 0.034f + 0.05f * flare, 0.034f + 0.05f * flare, c * (0.26f + 0.2f * flare), c * (0.26f + 0.2f * flare));
        }
      }
    if (age > 0 && age < 1.2f) {  // sparks thrown on by the comet
      const V3 mid = {x0 + wide / 2, kTitleY, kTitleZ};
      g.circle(mid, {1, 0, 0}, {0, 1, 0}, 0.07f + age * 0.32f, 0.004f, kGold * (0.6f * std::exp(-age * 4)), 36);
      for (int k = 0; k < 12; k++) {
        const float a = k * 2.4f + i, v = 0.25f + 0.2f * std::sin(k * 7.0f);
        g.spot(mid + V3{0.25f + v * std::cos(a), v * std::sin(a) - 0.25f * age, 0.3f * std::sin(k * 3.0f)} * age, 0.008f, kGold * (0.9f * (1 - age / 1.2f)));
      }
    }
  }
  if (flare > 0.01f) g.circle({0, kTitleY, kTitleZ}, {1, 0, 0}, {0, 0.4f, 0}, 1.0f + (t - kWhole) * 2.2f, 0.012f, kGold * (0.6f * flare), 90);
  // the comet and its tail
  if (shine > 0) {
    const Rgb c = cometColour(0);
    const int n = 150;
    V3 from = at;
    for (int k = 1; k <= n; k++) {
      const float back = t - k * 0.014f;
      if (back < kFrom - 0.2f) break;
      const V3 to = comet(back, width);
      const float u = 1 - (float)k / n, w = 1 - (float)(k - 1) / n;
      g.beam(to, from, 0.005f + 0.019f * u, 0.005f + 0.019f * w, c * (shine * u * u), c * (shine * w * w));
      if (u > 0.6f) g.beam(to, from, 0.006f * u, 0.006f * w, kWhite * (shine * (u - 0.6f) * 2), kWhite * (shine * (w - 0.6f) * 2));
      from = to;
    }
    g.spot(at, 0.055f, mix(c, kWhite, 0.6f) * shine), g.spot(at, 0.21f, c * (0.6f * shine)), g.rays(at, 0.26f, mix(c, kWhite, 0.4f) * (0.5f * shine), 4, 0.6f);
  }
}

constexpr float kHoleBall = 5.6f;  // radii of the hole
// pre: depth func LEQUAL, no depth write, after the sky. returns the lens for the star shader (one hole: the nearest wins nothing, first is enough)
void drawHoles(const Mat4 &vp, V3 eye, const Scene &s, float lens[4]) {
  if (!s.play) return;
  for (const Body &b : s.play->bodies) {
    if (b.kind != Body::Hole) continue;
    const V3 at = bodyAt(b, s.play->flightTime()), to = at - eye;
    const float R = bodyRadius(b) * kHoleBall, d = len(to);
    if (d < R * 1.05f) continue;  // the eye inside the ball: only the black disc is left
    const V3 n = unit(to);
    lens[0] = n.x, lens[1] = n.y, lens[2] = n.z, lens[3] = std::sqrt(1 - R * R / (d * d));
    glUseProgram(holeProg);
    glUniformMatrix4fv(loc(holeProg, "vp"), 1, GL_FALSE, vp.m);
    glUniform4f(loc(holeProg, "hole"), at.x, at.y, at.z, R), glUniform3f(loc(holeProg, "eye"), eye.x, eye.y, eye.z);
    glUniform1f(loc(holeProg, "t"), s.clock), glUniform1f(loc(holeProg, "rs"), bodyRadius(b));
    glEnable(GL_CULL_FACE), glCullFace(GL_FRONT);  // each pixel once: the far half of the ball, which stays before the eye the longest
    glBindVertexArray(ball.vao);
    glDrawArrays(GL_TRIANGLES, 0, ball.verts);
    glDisable(GL_CULL_FACE);
  }
}

void addText(std::vector<float> &v, const Text &t) {
  using namespace fontatlas;
  const float k = t.em / kEm, base = t.y - 0.36f * t.em;
  float x = t.x - textWidth(t.s, t.em) / 2;
  for (unsigned char ch : t.s) {
    const int g = glyph(ch);
    const float x0 = x - kPad * k, x1 = x0 + kCellW * k, y1 = base + kBase * k, y0 = y1 - kCellH * k;
    const float u0 = (float)(g % kCols * kCellW) / kW, u1 = u0 + (float)kCellW / kW, v0 = (float)(g / kCols * kCellH) / kH, v1 = v0 + (float)kCellH / kH;
    const float q[6][4] = {{x0, y0, u0, v1}, {x1, y0, u1, v1}, {x1, y1, u1, v0}, {x0, y0, u0, v1}, {x1, y1, u1, v0}, {x0, y1, u0, v0}};
    const float solid = 2 * std::round(std::clamp(t.a, 0.0f, 1.0f) * 100);
    for (const auto &p : q) v.insert(v.end(), {p[0], p[1], t.z, p[2] + solid, p[3], t.c[0], t.c[1], t.c[2]});
    x += kAdvance[g] * k;
  }
}
}  // namespace

float textWidth(const std::string &s, float em) {
  float w = 0;
  for (unsigned char c : s) w += fontatlas::kAdvance[glyph(c)];
  return w * em / fontatlas::kEm;
}

bool init() {
  meshProg = program(kMeshVs, kMeshFs), skyProg = program(kSkyVs, kSkyFs), bakeProg = program(kBakeVs, kBakeFs), starProg = program(kStarVs, kStarFs);
  holeProg = program(kHoleVs, kHoleFs), netProg = program(kNetVs, kNetFs), glowProg = program(kGlowVs, kGlowFs), textProg = program(kGlowVs, kTextFs);
  glCreateVertexArrays(1, &emptyVao);
  makeMeshes();
  glCreateBuffers(1, &glowVbo);
  glNamedBufferStorage(glowVbo, kGlowBytes, nullptr, GL_DYNAMIC_STORAGE_BIT);
  glCreateVertexArrays(1, &glowVao);
  glVertexArrayVertexBuffer(glowVao, 0, glowVbo, 0, 32);
  const int size[3] = {3, 2, 3}, at[3] = {0, 12, 20};
  for (int i = 0; i < 3; i++) glEnableVertexArrayAttrib(glowVao, i), glVertexArrayAttribFormat(glowVao, i, size[i], GL_FLOAT, GL_FALSE, at[i]), glVertexArrayAttribBinding(glowVao, i, 0);
  auto linear = [](unsigned t) {
    for (int p : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTextureParameteri(t, p, GL_LINEAR);
    for (int p : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T}) glTextureParameteri(t, p, GL_CLAMP_TO_EDGE);
  };
  glCreateTextures(GL_TEXTURE_2D, 1, &skyTex);
  glTextureStorage2D(skyTex, 1, GL_RGBA16F, kSkySize, kSkySize);
  linear(skyTex);
  glCreateFramebuffers(1, &skyFbo);
  glNamedFramebufferTexture(skyFbo, GL_COLOR_ATTACHMENT0, skyTex, 0);
  glCreateTextures(GL_TEXTURE_2D, 1, &atlas);
  glTextureStorage2D(atlas, 1, GL_R8, fontatlas::kW, fontatlas::kH);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTextureSubImage2D(atlas, 0, 0, 0, fontatlas::kW, fontatlas::kH, GL_RED, GL_UNSIGNED_BYTE, fontatlas::kPixels);
  linear(atlas);
  initPost();
  return true;
}

void clear() {
  glDepthMask(GL_TRUE);
  glClearColor(0, 0, 0, 1);
  glClearDepth(1);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void draw(const Mat4 &vp, const Scene &s) {
  if (bakedWorld != s.world) bakeSky(s.world);
  const V3 eye = eyeOf(vp);
  const Mat4 far = vp * move(s.offset);  // the playing volume, wherever the scene puts it
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_LESS);
  glDisable(GL_BLEND);
  // what lights the brass: the first sun
  Painter m{far, eye - s.offset, kCentre, kGold, s.clock};
  if (s.play && !s.play->bodies.empty()) {
    const Body &b = s.play->bodies[0];
    m.lamp = bodyAt(b, s.play->flightTime()), m.lampColor = mix(sunColour(b.mass), kWhite, 0.3f);
  }
  Glow g{far, m.eye, {}}, near{vp, eye, {}};
  m.begin();
  float light[4] = {0, 0, -1, 99}, day = 1;  // the opening: nothing is seen until the sun wakes
  if (s.intro >= 0) {
    const V3 d = unit(intro::kSun - eye);
    light[0] = d.x, light[1] = d.y, light[2] = d.z, light[3] = intro::front(s.intro);
    day = intro::ramp(s.intro, intro::kIgnite, intro::kIgnite + 1.2f);
  }
  const float reveal = s.intro < 0 ? 1 : intro::ramp(s.intro, intro::kReveal, intro::kReveal + 1.4f);
  if (s.play && reveal > 0) drawPlay(m, g, s);
  if (reveal < 1) for (size_t i = 0; i + 7 < g.v.size(); i += 8) g.v[i + 5] *= reveal, g.v[i + 6] *= reveal, g.v[i + 7] *= reveal;
  Painter own{vp, eye, m.lamp + s.offset, m.lampColor, s.clock};
  if (s.intro >= 0) {
    Painter film{vp, eye, m.lamp + s.offset, m.lampColor, s.clock};
    film.begin(), drawIntro(film, near, s.intro, s.clock);
    if (day < 1) {  // by the comet's light alone, then by the sun's
      const float width = textWidth("PERIHELION", intro::kTitleEm);
      own.lamp = intro::comet(s.intro, width) * (1 - day) + own.lamp * day, own.lampColor = mix(cometColour(0) * (0.9f * intro::cometLight(s.intro)), own.lampColor, day);
    }
  }
  own.begin();
  own.mesh(deck, translation(0, 0, 0), 4, Rgb{0.55f, 0.50f, 0.52f} * (0.45f + 0.55f * day));
  own.mesh(ring, translation(0, 0, 0) * turn({1, 0, 0}, 1.5707963f) * scaled(0.56f, 0.56f, 0.30f), 0, {0.9f, 0.62f, 0.30f});
  drawHands(own, near, s);

  // the sky, only where nothing solid is
  glDepthFunc(GL_LEQUAL);
  glDepthMask(GL_FALSE);
  glUseProgram(skyProg);
  glUniformMatrix4fv(loc(skyProg, "vp"), 1, GL_FALSE, vp.m);
  glUniform4fv(loc(skyProg, "front"), 1, light);
  glBindTextureUnit(0, skyTex);
  glBindVertexArray(emptyVao);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  float lens[4] = {0, 0, 0, 2};
  drawHoles(far, m.eye, s, lens);
  glDepthFunc(GL_LESS);

  glowState(true);
  glUseProgram(starProg);
  glUniformMatrix4fv(loc(starProg, "vp"), 1, GL_FALSE, vp.m);
  glUniform3f(loc(starProg, "eye"), eye.x, eye.y, eye.z), glUniform1f(loc(starProg, "t"), s.clock), glUniform4fv(loc(starProg, "lens"), 1, lens), glUniform4fv(loc(starProg, "front"), 1, light);
  glBindVertexArray(stars.vao);
  glDrawArrays(GL_TRIANGLES, 0, stars.verts);
  if (s.play && s.sheet > 0) {
    glUseProgram(netProg);
    glUniformMatrix4fv(loc(netProg, "vp"), 1, GL_FALSE, vp.m);
    float b[16] = {};
    const int n = std::min<int>(4, s.play->bodies.size());
    for (int i = 0; i < n; i++) {
      const V3 p = bodyAt(s.play->bodies[i], s.play->flightTime());
      b[i * 4] = p.x, b[i * 4 + 1] = p.y, b[i * 4 + 2] = p.z, b[i * 4 + 3] = massAt(s.play->bodies[i], s.play->flightTime());
    }
    glUniform4fv(loc(netProg, "body"), 4, b), glUniform1i(loc(netProg, "bodies"), n);
    const Rgb c = mix(kSky[s.world].b * 3.0f, {0.25f, 0.35f, 0.5f}, 0.5f) * s.sheet;
    glUniform3f(loc(netProg, "tint"), c.r, c.g, c.b), glUniform3f(loc(netProg, "offset"), s.offset.x, s.offset.y, s.offset.z);
    V3 hit{0, 0, 99};  // the last star woken sends a wave through the net
    for (size_t i = 0; i < s.play->litAt.size(); i++)
      if (s.play->litAt[i] >= 0 && s.play->clock - s.play->litAt[i] < hit.z) hit = {s.play->level.stars[i].x, s.play->level.stars[i].z, s.play->clock - s.play->litAt[i]};
    glUniform3f(loc(netProg, "pulse"), hit.x, hit.y, hit.z);
    glBindVertexArray(net.vao);
    glDrawArrays(GL_LINES, 0, net.verts);
  }
  drawGas(m, s);
  drawBatch(far, glowProg, g.v);
  drawBatch(vp, glowProg, near.v);
  // text over everything but what is in front of it
  std::vector<float> v;
  for (const Text &t : s.texts) addText(v, t);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glBindTextureUnit(0, atlas);
  drawBatch(vp, textProg, v);
  glowState(false);
}

}  // namespace render
