// The TV view's bloom, tone map and edge smoothing (from Pulse). ! never used in the headset: presenting this path in VR mode crashed the console.
#include <algorithm>

#include "../platform/gl.h"
#include "gfx.h"
#include "render.h"

namespace render {
namespace {
constexpr float kBloom = 0.55f;
unsigned downProg, upProg, compProg, emptyVao;
const char *kPostVs = R"(#version 460 core
out vec2 uv;
void main() {
  uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
  gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0);
})";
// Dual-filter downsample; the first pass keeps only what is brighter than the threshold.
const char *kDownFs = R"(#version 460 core
in vec2 uv;
out vec4 o;
uniform sampler2D src;
uniform vec2 texel;
uniform float threshold;
vec3 bright(vec3 c) {
  float m = max(c.r, max(c.g, c.b));
  float w = clamp((m - threshold) / max(m, 1e-4), 0.0, 1.0);
  return c * w;
}
vec3 tap(vec2 p) { vec3 c = texture(src, p).rgb; return threshold > 0.0 ? bright(c) : c; }
void main() {
  vec3 c = tap(uv) * 4.0;
  c += tap(uv + texel * vec2(-1, -1)) + tap(uv + texel * vec2(1, -1)) + tap(uv + texel * vec2(-1, 1)) + tap(uv + texel * vec2(1, 1));
  o = vec4(c / 8.0, 1.0);
})";
const char *kUpFs = R"(#version 460 core
in vec2 uv;
out vec4 o;
uniform sampler2D src;
uniform vec2 texel;
void main() {
  vec3 c = texture(src, uv + texel * vec2(-1, 0)).rgb + texture(src, uv + texel * vec2(1, 0)).rgb + texture(src, uv + texel * vec2(0, -1)).rgb + texture(src, uv + texel * vec2(0, 1)).rgb;
  c += 2.0 * (texture(src, uv + texel * vec2(-0.5, -0.5)).rgb + texture(src, uv + texel * vec2(0.5, -0.5)).rgb + texture(src, uv + texel * vec2(-0.5, 0.5)).rgb + texture(src, uv + texel * vec2(0.5, 0.5)).rgb);
  o = vec4(c / 12.0, 1.0);
})";
const char *kCompFs = R"(#version 460 core
in vec2 uv;
out vec4 o;
uniform sampler2D scene, bloom;
uniform float strength;
vec3 shoulder(vec3 x) { return mix(x, 0.8 + 0.2 * tanh((x - 0.8) / 0.2), step(0.8, x)); }
float luma(vec3 c) { return dot(c, vec3(0.3, 0.59, 0.11)); }
// tone map, with FXAA in the same pass: neighbours are compared and averaged AFTER the shoulder, or a bright blade would still have hard steps
void main() {
  vec3 glow = texture(bloom, uv).rgb * strength;
  vec2 px = 1.0 / vec2(textureSize(scene, 0));
  #define AT(d) shoulder(texture(scene, uv + (d) * px).rgb + glow)
  vec3 m = AT(vec2(0.0));
  float a = luma(AT(vec2(-1, -1))), b = luma(AT(vec2(1, -1))), c = luma(AT(vec2(-1, 1))), d = luma(AT(vec2(1, 1))), l = luma(m);
  float lo = min(l, min(min(a, b), min(c, d))), hi = max(l, max(max(a, b), max(c, d)));
  if (hi - lo > max(0.04, hi * 0.125)) {
    vec2 dir = vec2(c + d - a - b, a + c - b - d);  // along the edge
    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + max((a + b + c + d) * 0.03125, 0.0078)), -4.0, 4.0);  // longer runs smear small text
    vec3 near = 0.5 * (AT(dir * -0.1667) + AT(dir * 0.1667)), wide = 0.5 * near + 0.25 * (AT(dir * -0.5) + AT(dir * 0.5));
    float w = luma(wide);
    m = w < lo || w > hi ? near : wide;
  }
  o = vec4(m, 1.0);
})";


struct Post {
  unsigned fbo = 0, scene = 0, depth = 0, mip[5] = {}, mipFbo[5] = {};
  int w = 0, h = 0;
} post;

// RGBA16F colour target + framebuffer, linear filtered, clamped. returns the texture.
unsigned makeTarget(int w, int h, unsigned &fbo) {
  unsigned tex;
  glCreateTextures(GL_TEXTURE_2D, 1, &tex);
  glTextureStorage2D(tex, 1, GL_RGBA16F, w, h);
  glTextureParameteri(tex, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTextureParameteri(tex, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTextureParameteri(tex, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTextureParameteri(tex, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glCreateFramebuffers(1, &fbo);
  glNamedFramebufferTexture(fbo, GL_COLOR_ATTACHMENT0, tex, 0);
  return tex;
}

// deletes all bloom targets (on resize).
void freePost() {
  if (!post.fbo) return;
  glDeleteFramebuffers(1, &post.fbo);
  glDeleteTextures(1, &post.scene);
  glDeleteRenderbuffers(1, &post.depth);
  for (int i = 0; i < 5; i++) glDeleteFramebuffers(1, &post.mipFbo[i]), glDeleteTextures(1, &post.mip[i]);
  post = Post();
}

}  // namespace

void initPost() {
  downProg = program(kPostVs, kDownFs), upProg = program(kPostVs, kUpFs), compProg = program(kPostVs, kCompFs);
  glCreateVertexArrays(1, &emptyVao);
}

// binds the HDR scene target (recreated if the size changed) for drawing; pair with postEnd().
bool postBegin(int w, int h) {
  if (post.w != w || post.h != h) {
    freePost();
    post.w = w, post.h = h;
    post.scene = makeTarget(w, h, post.fbo);
    glCreateRenderbuffers(1, &post.depth);
    glNamedRenderbufferStorage(post.depth, GL_DEPTH_COMPONENT32F, w, h);
    glNamedFramebufferRenderbuffer(post.fbo, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, post.depth);
    for (int i = 0; i < 5; i++) post.mip[i] = makeTarget(std::max(1, w >> (i + 1)), std::max(1, h >> (i + 1)), post.mipFbo[i]);
  }
  glBindFramebuffer(GL_FRAMEBUFFER, post.fbo);
  glViewport(0, 0, w, h);
  return true;
}

// bloom: bright-pass+downsample chain (5 levels), upsample-add back up, then composite scene + bloom*kBloom with a shoulder
// tone map to the default framebuffer. no-op if postBegin was never called.
void postEnd() {
  if (!post.fbo) return;
  glDisable(GL_DEPTH_TEST);
  glBindVertexArray(emptyVao);
  auto size = [&](int i, int &w, int &h) { w = std::max(1, post.w >> (i + 1)), h = std::max(1, post.h >> (i + 1)); };
  glUseProgram(downProg);
  glUniform1i(glGetUniformLocation(downProg, "src"), 0);
  for (int i = 0; i < 5; i++) {
    int w, h, sw = post.w, sh = post.h;
    size(i, w, h);
    if (i) size(i - 1, sw, sh);
    glBindFramebuffer(GL_FRAMEBUFFER, post.mipFbo[i]);
    glViewport(0, 0, w, h);
    glBindTextureUnit(0, i ? post.mip[i - 1] : post.scene);
    glUniform2f(glGetUniformLocation(downProg, "texel"), 1.0f / sw, 1.0f / sh);
    glUniform1f(glGetUniformLocation(downProg, "threshold"), i ? 0.0f : 0.9f);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
  glUseProgram(upProg);
  glUniform1i(glGetUniformLocation(upProg, "src"), 0);
  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE);
  for (int i = 4; i >= 1; i--) {
    int w, h, sw, sh;
    size(i - 1, w, h);
    size(i, sw, sh);
    glBindFramebuffer(GL_FRAMEBUFFER, post.mipFbo[i - 1]);
    glViewport(0, 0, w, h);
    glBindTextureUnit(0, post.mip[i]);
    glUniform2f(glGetUniformLocation(upProg, "texel"), 1.0f / sw, 1.0f / sh);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
  glDisable(GL_BLEND);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
  glViewport(0, 0, post.w, post.h);
  glUseProgram(compProg);
  glUniform1i(glGetUniformLocation(compProg, "scene"), 0);
  glUniform1i(glGetUniformLocation(compProg, "bloom"), 1);
  glUniform1f(glGetUniformLocation(compProg, "strength"), kBloom);
  glBindTextureUnit(0, post.scene);
  glBindTextureUnit(1, post.mip[0]);
  glDrawArrays(GL_TRIANGLES, 0, 3);
  glEnable(GL_DEPTH_TEST);
}

}  // namespace render
