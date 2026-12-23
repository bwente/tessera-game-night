#pragma once
// What is drawn on the screen itself, in the size it needs: a die in the shape of its kind, and the coin. Each is a few
// masks that take a color each, as the pictures in art.h, worked out once when they are first shown and kept in PSRAM.
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::game_night {

struct Spot {
  float x, y;
};

// A closed outline of straight sides.
struct Outline {
  Spot p[10]{};
  int n = 0;
  Outline() = default;
  Outline(std::initializer_list<Spot> spots) { for (const Spot &s : spots) p[n++] = s; }
  // `sides` corners around a middle, the first at `turn` degrees from the top; every second one may lie further in.
  static Outline around(Spot mid, float r, int sides, float turn = 0, float inner = 1) {
    Outline o;
    for (o.n = 0; o.n < sides; ++o.n) {
      const float a = (turn + 360.0f * o.n / sides) * static_cast<float>(M_PI) / 180, far = o.n % 2 ? r * inner : r;
      o.p[o.n] = {mid.x + far * sinf(a), mid.y - far * cosf(a)};
    }
    return o;
  }
  Outline scaled(float by, Spot mid = {0.5f, 0.5f}, Spot to = {0.5f, 0.5f}) const {
    Outline o = *this;
    for (int i = 0; i < n; ++i) o.p[i] = {to.x + (p[i].x - mid.x) * by, to.y + (p[i].y - mid.y) * by};
    return o;
  }
  // How far a spot is from the nearest side: below 0 inside, above 0 outside.
  float off(Spot s) const {
    float near = 1e9f;
    bool in = false;
    for (int i = 0, j = n - 1; i < n; j = i++) {
      const float ex = p[j].x - p[i].x, ey = p[j].y - p[i].y, wx = s.x - p[i].x, wy = s.y - p[i].y;
      const float t = std::clamp((wx * ex + wy * ey) / (ex * ex + ey * ey), 0.0f, 1.0f);
      const float dx = wx - ex * t, dy = wy - ey * t;
      near = std::min(near, dx * dx + dy * dy);
      if ((p[i].y > s.y) != (p[j].y > s.y) && s.x < p[i].x + ex * (s.y - p[i].y) / ey) in = !in;
    }
    return in ? -sqrtf(near) : sqrtf(near);
  }
};

// Layers of one size over each other. The LVGL images that show them must go before this does.
template<int N> struct Sheet {
  tessera::List<uint8_t> dots[N];
  lv_image_dsc_t image[N]{};
  int w = 0, h = 0;
  void size(int w_, int h_) {
    w = w_, h = h_;
    for (int i = 0; i < N; ++i) {
      dots[i].assign(w * h, 0);
      auto &head = image[i].header;
      head.magic = LV_IMAGE_HEADER_MAGIC;
      head.cf = LV_COLOR_FORMAT_A8;
      head.w = head.stride = w;
      head.h = h;
      image[i].data = dots[i].data();
      image[i].data_size = dots[i].size();
    }
  }
  void put(int layer, int x, int y, float much) { dots[layer][y * w + x] = std::clamp(much, 0.0f, 1.0f) * 255; }
};

// How much of a dot lies inside, for a distance in dots.
inline float covered(float off) { return std::clamp(0.5f - off, 0.0f, 1.0f); }

// ---- The dice ----

// A die of `faces` seen from above: its outline, and the faces of it that show. The first is the one on top, which has
// the number.
struct DieShape {
  struct Side {
    Outline shape;
    float tone;  // below 0 in the shade, above 0 in the light
  };
  Outline outline;
  Side side[10];
  int sides = 0;
  float middle = 0.5f, room = 0.5f;  // of the number: where it is from the top, and how wide

  explicit DieShape(int faces) {
    const auto add = [this](const Outline &o, float tone) { side[sides++] = {o, tone}; };
    const Spot mid{0.5f, 0.5f};
    if (faces == 4) {
      // A triangle, with a thin edge of the two faces behind.
      outline = {{0.5f, 0.03f}, {1.0f, 0.92f}, {0.0f, 0.92f}};
      const Spot heart{0.5f, 0.623f};
      const Outline top = outline.scaled(0.78f, heart, heart);
      add(top, 0.10f);
      add({outline.p[0], outline.p[1], top.p[1], top.p[0]}, -0.22f);
      add({outline.p[1], outline.p[2], top.p[2], top.p[1]}, -0.38f);
      add({outline.p[2], outline.p[0], top.p[0], top.p[2]}, 0.24f);
      middle = 0.66f, room = 0.40f;
    } else if (faces == 8) {
      outline = Outline::around(mid, 0.5f, 6);
      const auto &o = outline.p;
      add({o[0], o[2], o[4]}, 0.08f);
      add({o[0], o[1], o[2]}, -0.24f);
      add({o[2], o[3], o[4]}, -0.40f);
      add({o[4], o[5], o[0]}, 0.26f);
      middle = 0.53f, room = 0.46f;
    } else if (faces == 10) {
      // A kite on top, and the faces beside and below it.
      outline = {{0.5f, 0.0f}, {0.98f, 0.40f}, {0.98f, 0.60f}, {0.5f, 1.0f}, {0.02f, 0.60f}, {0.02f, 0.40f}};
      const auto &o = outline.p;
      const Spot right{0.82f, 0.60f}, low{0.5f, 0.78f}, left{0.18f, 0.60f};
      add({o[0], right, low, left}, 0.08f);
      add({o[0], o[1], o[2], right}, -0.20f);
      add({right, o[2], o[3], low}, -0.40f);
      add({low, o[3], o[4], left}, -0.30f);
      add({left, o[4], o[5], o[0]}, 0.26f);
      middle = 0.50f, room = 0.46f;
    } else if (faces == 12) {
      // Five corners on top, ten around.
      outline = Outline::around(mid, 0.5f, 10);
      const Outline top = Outline::around(mid, 0.32f, 5);
      add(top, 0.10f);
      static constexpr float TONE[5] = {-0.14f, -0.32f, -0.42f, -0.10f, 0.28f};
      for (int i = 0; i < 5; ++i) {
        const auto &o = outline.p;
        add({o[2 * i], o[2 * i + 1], o[(2 * i + 2) % 10], top.p[(i + 1) % 5], top.p[i]}, TONE[i]);
      }
      middle = 0.50f, room = 0.44f;
    } else {
      // Three corners on top, six around.
      outline = Outline::around(mid, 0.5f, 6);
      const Outline top = Outline::around(mid, 0.36f, 3);
      const auto &o = outline.p, &t = top.p;
      add(top, 0.10f);
      add({o[0], o[1], t[0]}, -0.08f);
      add({o[1], t[1], t[0]}, -0.20f);
      add({o[1], o[2], t[1]}, -0.32f);
      add({o[2], o[3], t[1]}, -0.46f);
      add({o[3], t[2], t[1]}, -0.36f);
      add({o[3], o[4], t[2]}, -0.24f);
      add({o[4], o[5], t[2]}, 0.04f);
      add({o[5], t[0], t[2]}, 0.26f);
      add({o[5], o[0], t[0]}, 0.16f);
      middle = 0.53f, room = 0.42f;
    }
  }
};

enum DieLayer : uint8_t { DIE_RED, DIE_DARK, DIE_LIGHT, DIE_RING, DIE_LAYERS };

// `rim` dots around the die are for the ring of a kept one, which starts `gap` from it and is `ring` wide.
inline void draw_die(Sheet<DIE_LAYERS> &sheet, int faces, int size, int rim, int gap, int ring) {
  const DieShape die(faces);
  const float round = 0.05f, line = std::max(0.9f, size / 80.0f);  // rounded corners, and light lines between the faces
  const Outline heart = die.outline.scaled(1 - 2.3f * round, {0.5f, faces == 4 ? 0.623f : 0.5f}, {0.5f, faces == 4 ? 0.623f : 0.5f});
  sheet.size(size + 2 * rim, size + 2 * rim);
  for (int y = 0; y < sheet.h; ++y)
    for (int x = 0; x < sheet.w; ++x) {
      const Spot s{(x - rim + 0.5f) / size, (y - rim + 0.5f) / size};
      const float off = (heart.off(s) - round) * size, body = covered(off);
      sheet.put(DIE_RING, x, y, covered(std::max(gap - off, off - gap - ring)));
      if (body <= 0) continue;
      float tone = 0, edge = 0;
      for (int i = 0; i < die.sides; ++i) {
        const float d = die.side[i].shape.off(s) * size;
        tone += covered(d) * die.side[i].tone;
        edge = std::max(edge, covered(fabsf(d) - line / 2));
      }
      sheet.put(DIE_RED, x, y, body);
      sheet.put(DIE_DARK, x, y, body * std::max(0.0f, -tone));
      sheet.put(DIE_LIGHT, x, y, body * std::max({0.0f, tone, 0.34f * edge}));
    }
}

// ---- The coin ----

enum CoinLayer : uint8_t { COIN_METAL, COIN_SIGN, COIN_DARK, COIN_LIGHT, COIN_LAYERS };

// The coin `size` wide, turned so far over its flat axis that `open` of its height is left: 1 seen from above, near 0
// from its edge. Heads has a star, tails a crown.
inline void draw_coin(Sheet<COIN_LAYERS> &sheet, int size, float open, bool tails) {
  static constexpr float BEAD = static_cast<float>(M_PI) / 20;  // 40 of them go round
  const float r = size / 2.0f, thick = size * (0.045f + 0.06f * (1 - open));
  const Outline star = Outline::around({0, -0.01f}, 0.50f, 10, 0, 0.42f);
  const Outline crown{{-0.42f, 0.20f}, {-0.50f, -0.26f}, {-0.23f, -0.05f}, {0, -0.40f}, {0.23f, -0.05f}, {0.50f, -0.26f}, {0.42f, 0.20f}};
  const Outline band{{-0.42f, 0.27f}, {0.42f, 0.27f}, {0.42f, 0.37f}, {-0.42f, 0.37f}};
  sheet.size(size, static_cast<int>(ceilf(size * open + thick)) + 1);
  // How far a spot is from a circle of this part of the coin, in dots, as far as it is turned.
  const auto circle = [&](float x, float y, float part) {
    const float v = y / open, far = std::max(0.001f, sqrtf(x * x + v * v)), slope = sqrtf(x * x + v * v / (open * open)) / far;
    return (far - part * r) / std::max(1.0f, slope);
  };
  for (int y = 0; y < sheet.h; ++y)
    for (int x = 0; x < size; ++x) {
      const float dx = x + 0.5f - r, dy = y + 0.5f - r * open, down = std::clamp(dy, 0.0f, thick);
      const float face = covered(circle(dx, dy, 1)), all = std::max(face, covered(circle(dx, dy - down, 1)));
      if (all <= 0) continue;
      sheet.put(COIN_METAL, x, y, all);
      // The edge is in the shade, with the grooves a coin has: closer together where it bends away.
      const float around = asinf(std::clamp(dx / r, -1.0f, 1.0f)) / static_cast<float>(M_PI);
      const bool groove = static_cast<int>((around + 1) * 40) % 2;
      float dark = (1 - face) * (groove ? 0.85f : 0.45f), light = 0, sign = 0;
      if (face > 0) {
        const Spot s{dx / r, dy / open / r};
        const float far = sqrtf(s.x * s.x + s.y * s.y), lit = far > 0 ? -(s.x + s.y) / far / 1.4142f : 0;  // the light: top left
        // A raised rim, lit on one side and dark on the other, and the other way round where it goes down to the face.
        const float rim = covered(std::max(-circle(dx, dy, 0.90f), circle(dx, dy, 1))) * lit;
        const float groove_in = covered(std::max(-circle(dx, dy, 0.86f), circle(dx, dy, 0.90f))), step = groove_in * -lit;
        light += 0.55f * std::max(0.0f, rim) + 0.35f * std::max(0.0f, step);
        dark += 0.30f * std::max(0.0f, -rim) + 0.60f * std::max(0.0f, -step) + 0.25f * groove_in;
        // Beads inside the rim.
        const float at = (floorf(atan2f(s.y, s.x) / BEAD) + 0.5f) * BEAD;
        const float bx = s.x - 0.76f * cosf(at), by = s.y - 0.76f * sinf(at), bead = covered((sqrtf(bx * bx + by * by) - 0.032f) * r);
        light += 0.65f * bead;
        // The sign, with its shadow. A star has a light and a dark half to each point, a crown stones in its band.
        if (far < 0.70f) {
          const auto in = [&](Spot q) { return tails ? std::min(crown.off(q), band.off(q)) : star.off(q); };
          sign = covered(in(s) * r);
          dark += 0.45f * covered(in({s.x - 0.035f, s.y - 0.045f}) * r) * (1 - sign);
          if (tails) {
            float stone = 0;
            for (int i = -1; i < 2; ++i) stone = std::max(stone, covered((hypotf(s.x - i * 0.20f, s.y - (i ? 0.08f : 0.02f)) - 0.055f) * r));
            dark += 0.55f * stone;
          } else {
            const float point = (atan2f(s.x, -(s.y + 0.01f)) / static_cast<float>(M_PI) + 1) * 5;  // tenths of the way round
            if (static_cast<int>(point) % 2) dark += 0.30f * sign;
          }
        }
        // A shine across it.
        const float across = (s.x + s.y) * 0.7071f;
        if (far < 0.86f && ((across > -0.42f && across < -0.16f) || (across > -0.08f && across < 0.0f))) light += 0.20f * (1 - sign);
      }
      sheet.put(COIN_SIGN, x, y, sign);
      sheet.put(COIN_DARK, x, y, all * dark);
      sheet.put(COIN_LIGHT, x, y, all * light);
    }
}

}  // namespace esphome::game_night
