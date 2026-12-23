// PNG-to-launcher helper: reads a binary PPM (P6) and writes a BC7 (mode 6) DDS as the console's pic0/pic1 want. usage: dds in.ppm out.dds
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
int main(int argc, char **argv) {
  if (argc < 3) return 2;
  FILE *f = std::fopen(argv[1], "rb");
  int w, h, m;
  if (!f || std::fscanf(f, "P6 %d %d %d", &w, &h, &m) != 3 || w % 4 || h % 4) return 1;
  std::fgetc(f);
  std::vector<uint8_t> px((size_t)w * h * 3);
  if (std::fread(px.data(), 1, px.size(), f) != px.size()) return 1;
  std::fclose(f);
  uint32_t head[37] = {0x20534444, 124, 0x000A1007, (uint32_t)h, (uint32_t)w, (uint32_t)(w * h), 0, 1};
  head[19] = 32, head[20] = 4, head[21] = 0x30315844, head[27] = 0x1000, head[32] = 98, head[33] = 3, head[35] = 1;
  std::FILE *o = std::fopen(argv[2], "wb");
  if (!o) return 1;
  std::fwrite(head, 1, 148, o);
  for (int by = 0; by < h; by += 4)
    for (int bx = 0; bx < w; bx += 4) {
      float p[16][3], mean[3] = {0, 0, 0}, axis[3] = {1, 1, 1};
      for (int i = 0; i < 16; i++)
        for (int c = 0; c < 3; c++) p[i][c] = px[((size_t)(by + i / 4) * w + bx + i % 4) * 3 + c], mean[c] += p[i][c] / 16;
      for (int n = 0; n < 6; n++) {
        float next[3] = {0, 0, 0};
        for (auto &q : p) {
          float d = 0;
          for (int c = 0; c < 3; c++) d += (q[c] - mean[c]) * axis[c];
          for (int c = 0; c < 3; c++) next[c] += d * (q[c] - mean[c]);
        }
        const float l = std::sqrt(next[0] * next[0] + next[1] * next[1] + next[2] * next[2]);
        if (l < 1e-6f) break;
        for (int c = 0; c < 3; c++) axis[c] = next[c] / l;
      }
      float lo = 1e9f, hi = -1e9f;
      for (auto &q : p) {
        float d = 0;
        for (int c = 0; c < 3; c++) d += (q[c] - mean[c]) * axis[c];
        lo = std::min(lo, d), hi = std::max(hi, d);
      }
      const float al = axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2];
      int e[2][4];  // 7 bits a channel; the shared low bit is 1, so alpha reaches 255
      for (int k = 0; k < 2; k++) {
        for (int c = 0; c < 3; c++) e[k][c] = std::clamp((int)std::lround((mean[c] + axis[c] * (k ? hi : lo) / al - 1) / 2), 0, 127);
        e[k][3] = 127;
      }
      static const int wt[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
      int idx[16];
      for (int i = 0; i < 16; i++) {
        float best = 1e18f;
        for (int k = 0; k < 16; k++) {
          float err = 0;
          for (int c = 0; c < 3; c++) { const float v = ((e[0][c] * 2 + 1) * (64 - wt[k]) + (e[1][c] * 2 + 1) * wt[k] + 32) / 64 - p[i][c]; err += v * v; }
          if (err < best) best = err, idx[i] = k;
        }
      }
      if (idx[0] >= 8) {
        for (int c = 0; c < 4; c++) std::swap(e[0][c], e[1][c]);
        for (int &k : idx) k = 15 - k;
      }
      uint8_t out[16] = {};
      int bit = 0;
      auto put = [&](int v, int n) { for (int k = 0; k < n; k++, bit++) out[bit / 8] |= (v >> k & 1) << (bit % 8); };
      put(64, 7);
      for (int c = 0; c < 4; c++) put(e[0][c], 7), put(e[1][c], 7);
      put(1, 1), put(1, 1);
      for (int i = 0; i < 16; i++) put(idx[i], i ? 4 : 3);
      std::fwrite(out, 1, 16, o);
    }
  return std::fclose(o);
}
