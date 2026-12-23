#pragma once
// The drawn parts the cards, popups and tiles share. They hold LVGL objects their owner made, and the places it gave
// them: LVGL reads a position as 0 until it lays out.
#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <memory>
#include <string>
#include "esphome/components/smart_display/plugin_api.h"
#include "art.h"
#include "shapes.h"

namespace esphome::game_night {

using tessera::CardColor;
using tessera::Font;
namespace ui = tessera::ui;

inline void place(lv_obj_t *o, int x, int y, int w, int h) {
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
}

inline lv_obj_t *centered(lv_obj_t *parent, Font font, theme::Role role = theme::INK) {
  lv_obj_t *l = ui::label(parent, font, role);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  return l;
}

inline void show(lv_obj_t *o, bool on) {
  if (on == lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN))
    on ? lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN) : lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

// The largest of these fonts that has the letters and fits the width and height; gives that font.
inline Font fit(lv_obj_t *l, const std::string &text, int w, int h, std::initializer_list<Font> fonts) {
  Font took = *fonts.begin();
  for (Font f : fonts) {
    took = f;
    if (ui::covers(text, f) && ui::text_width(text, f) <= w && ui::line_height(f) <= h) break;
  }
  ui::set_font(l, took);
  ui::set_text(l, text);
  return took;
}

inline std::string clock_text(uint32_t ms) {
  const unsigned s = (ms + 999) / 1000;  // 0:00 only when the time is really up
  char out[16];
  snprintf(out, sizeof(out), "%u:%02u", s / 60, s % 60);
  return out;
}

// A thin edge, so a side whose color is close to the page's still shows where it ends.
inline void edge(lv_obj_t *o) {
  lv_obj_set_style_border_width(o, std::max(1, ui::px(2)), 0);
  lv_obj_set_style_border_color(o, ui::color(theme::INK), 0);
  lv_obj_set_style_border_opa(o, LV_OPA_20, 0);
}

// An icon and a word, together in the middle (or at the left) of a width. The icon goes when there is none.
struct Named {
  lv_obj_t *icon{}, *word{};
  void make(lv_obj_t *parent, Font font) {
    icon = centered(parent, Font::ICON_SMALL);
    word = ui::label(parent, font);
  }
  void set(uint32_t code, const std::string &text, Font font, int x, int y, int w, int h, bool middle = true) {
    const int g = ui::px(6), iw = code ? ui::line_height(Font::ICON_SMALL) : 0, room = w - (iw ? iw + g : 0);
    ui::set_font(word, font);
    ui::set_text(word, text);
    const int tw = std::min(room, ui::text_width(text, font) + 2), lh = ui::line_height(font);
    int left = middle ? x + (w - tw - (iw ? iw + g : 0)) / 2 : x;
    show(icon, code != 0);
    if (code) {
      ui::set_text(icon, ui::icon(code));
      place(icon, left, y + (h - iw) / 2, iw, iw);
      left += iw + g;
    }
    place(word, left, y + (h - lh) / 2, tw, lh);
  }
  void color(lv_color_t c) {
    lv_obj_set_style_text_color(icon, c, 0);
    lv_obj_set_style_text_color(word, c, 0);
  }
};

// A key with a word on it.
struct Key {
  lv_obj_t *box{}, *word{};
  int x = 0, y = 0, w = 0, h = 0;
  bool shown = true;
  bool raised = false;  // on a popup, whose ground is a key's own color in the dark
  void make(lv_obj_t *parent, Font font = Font::BODY_LARGE) {
    box = ui::block(parent, theme::KEY);
    ui::takes_taps(box);
    word = centered(box, font);
    font_ = font;
  }
  void at(int x_, int y_, int w_, int h_) {
    x = x_, y = y_, w = w_, h = h_;
    place(box, x, y, w, h);
    const int lh = ui::line_height(font_);
    place(word, 0, (h - lh) / 2, w, lh);
  }
  void visible(bool on) { show(box, shown = on); }
  void color(bool on) {
    const lv_color_t off = raised ? lv_color_mix(ui::color(theme::INK), ui::color(theme::KEY), 26) : ui::color(theme::KEY);
    lv_obj_set_style_bg_color(box, on ? ui::color(theme::ACCENT) : off, 0);
    ui::set_color(word, on ? theme::ON_ACCENT : theme::INK);
  }
  // Other letters, for a word that would not fit. Before at().
  void font(Font font) {
    if (font != font_) ui::set_font(word, font_ = font);
  }
  bool hit(tessera::Point p) const { return shown && p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
 private:
  Font font_ = Font::BODY_LARGE;
};

// Keys side by side over a width, the visible ones as wide as each other.
template<size_t N> void lay_keys(Key (&keys)[N], int x, int y, int w, int h, int gap) {
  int n = 0;
  for (auto &k : keys) n += k.shown;
  if (!n) return;
  const int kw = (w - (n - 1) * gap) / n;
  for (auto &k : keys)
    if (k.shown) {
      k.at(x, y, kw, h);
      x += kw + gap;
    }
}

// A time in large digits. That font has no colon, so two dots make one.
struct BigTime {
  lv_obj_t *left{}, *right{}, *dot[2]{};
  void make(lv_obj_t *parent) {
    left = centered(parent, Font::DIGITS);
    right = centered(parent, Font::DIGITS);
    for (auto &d : dot) {
      d = ui::block(parent, theme::INK);
      lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
    }
  }
  // In the middle of x..x+w, from y; gives the height it took. Under a minute the seconds stand alone.
  int set(uint32_t ms, int x, int y, int w, bool always_minutes = false) {
    const unsigned total = (ms + 999) / 1000, m = total / 60, sec = total % 60;
    const bool both = always_minutes || m;
    char a[8], b[8];
    snprintf(a, sizeof(a), "%u", m);
    snprintf(b, sizeof(b), both ? "%02u" : "%u", sec);
    Font f = Font::DIGITS;
    int d = ui::px(9), aw = 0, bw = 0;
    for (Font t : {Font::DIGITS, Font::VALUE}) {
      f = t;
      d = ui::px(t == Font::DIGITS ? 9 : 6);
      aw = both ? ui::text_width(a, t) : 0;
      bw = ui::text_width(b, t);
      if (aw + bw + (both ? 3 * d : 0) <= w) break;
    }
    const int h = ui::line_height(f), room = ui::line_height(Font::DIGITS);
    y += (room - h) / 2;
    int at = x + (w - aw - bw - (both ? 3 * d : 0)) / 2;
    ui::set_font(left, f);
    ui::set_font(right, f);
    ui::set_text(left, a);
    ui::set_text(right, b);
    show(left, both);
    for (auto *o : dot) show(o, both);
    if (both) {
      place(left, at, y, aw, h);
      place(dot[0], at + aw + d, y + h * 2 / 5 - d / 2, d, d);
      place(dot[1], at + aw + d, y + h * 13 / 20 - d / 2, d, d);
      at += aw + 3 * d;
    }
    place(right, at, y, bw, h);
    return room;
  }
  void color(lv_color_t c) {
    for (auto *l : {left, right}) lv_obj_set_style_text_color(l, c, 0);
    for (auto *o : dot) lv_obj_set_style_bg_color(o, c, 0);
  }
};

// One layer of a drawn picture (art.h): LVGL paints its color through the mask.
inline const lv_image_dsc_t *art(Art which) {
  // Unpacked the first time it shows and kept, in PSRAM, so opening a screen again costs nothing.
  static tessera::List<uint8_t> pixels[ART_COUNT];
  static lv_image_dsc_t picture[ART_COUNT];
  const Mask &m = MASKS[which];
  auto &p = pixels[which];
  if (p.empty()) {
    p.reserve(m.w * m.h);
    for (size_t i = 0; i < m.size; ++i) p.insert(p.end(), (m.runs[i] & 15) + 1, (m.runs[i] >> 4) * 17);
    p.resize(m.w * m.h);
    auto &h = picture[which].header;
    h.magic = LV_IMAGE_HEADER_MAGIC;
    h.cf = LV_COLOR_FORMAT_A8;
    h.w = h.stride = m.w;
    h.h = m.h;
    picture[which].data = p.data();
    picture[which].data_size = p.size();
  }
  return &picture[which];
}

// A picture of N layers, the first at the bottom.
template<int N> struct Picture {
  lv_obj_t *layer[N]{};
  int w = 0, h = 0;
  void make(lv_obj_t *parent, Art first) {
    w = MASKS[first].w, h = MASKS[first].h;
    for (int i = 0; i < N; ++i) {
      auto *o = layer[i] = lv_image_create(parent);
      lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
      lv_image_set_src(o, art(static_cast<Art>(first + i)));
      lv_obj_set_size(o, w, h);
      lv_obj_set_style_image_recolor_opa(o, LV_OPA_COVER, 0);
    }
  }
  void at(int x, int y) { for (auto *o : layer) lv_obj_set_pos(o, x, y); }
  void visible(bool on) { for (auto *o : layer) show(o, on); }
  void color(std::initializer_list<lv_color_t> colors) {
    int i = 0;
    for (lv_color_t c : colors) lv_obj_set_style_image_recolor(layer[i++], c, 0);
  }
};

inline lv_color_t darker(lv_color_t c) { return lv_color_mix(ui::color(theme::PRIDE_BLACK), c, 64); }

// The same colors day and night, as the dice have.
inline void color_cup(Picture<4> &cup) {
  cup.color({ui::color(theme::MARK_AMBER), ui::color(theme::PRIDE_ORANGE), ui::color(theme::PRIDE_BROWN),
             ui::color(theme::PRIDE_WHITE)});
}
inline void color_die(Picture<3> &die) {
  const lv_color_t red = ui::color(theme::PRIDE_RED);
  die.color({red, darker(red), ui::color(theme::PRIDE_WHITE)});
}
inline void color_coin(Picture<3> &coin, bool tails) {
  const lv_color_t body = ui::color(tails ? theme::MARK_BLUE : theme::MARK_AMBER);
  coin.color({body, tails ? darker(body) : ui::color(theme::PRIDE_ORANGE), ui::color(theme::PRIDE_WHITE)});
}
// A pawn in the strong color of a side, in the order of the six colors: the color of its card is too soft for a piece.
inline void color_pawn(Picture<3> &pawn, int color) {
  const lv_color_t white = ui::color(theme::PRIDE_WHITE);
  const lv_color_t body = color == 0   ? ui::color(theme::MARK_AMBER)
                          : color == 1 ? ui::color(theme::MARK_BLUE)
                          : color == 2 ? ui::color(theme::MARK_GREEN)
                          : color == 3 ? lv_color_mix(ui::color(theme::PRIDE_PINK), ui::color(theme::PRIDE_RED), 96)
                          : color == 4 ? ui::color(theme::MARK_PURPLE)
                                       : lv_color_mix(ui::color(theme::PRIDE_BLACK), white, 40);  // seen on white too
  pawn.color({body, darker(body), color == 5 ? white : lv_color_mix(white, body, 150)});
}

// Tessera's icon set has no trophy: a cup, its two handles, a stem and a foot.
struct Trophy {
  lv_obj_t *box{}, *part[5]{};
  void make(lv_obj_t *parent, int s) {
    box = ui::block(parent, theme::CARD);
    lv_obj_set_size(box, s, s);
    lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
    for (auto &p : part) p = ui::block(box, theme::INK);
    const int line = std::max(2, s / 12);
    for (int i = 0; i < 2; ++i) {
      place(part[i], i ? s * 5 / 8 : s / 16, s / 8, s * 5 / 16, s * 3 / 8);
      lv_obj_set_style_bg_opa(part[i], LV_OPA_TRANSP, 0);
      lv_obj_set_style_border_width(part[i], line, 0);
      lv_obj_set_style_radius(part[i], s / 6, 0);
    }
    place(part[2], s / 4, s / 16, s / 2, s * 9 / 16);
    lv_obj_set_style_radius(part[2], s / 6, 0);
    place(part[3], s * 7 / 16, s * 9 / 16, s / 8, s / 4);
    lv_obj_set_style_radius(part[3], 0, 0);
    place(part[4], s / 4, s * 13 / 16, s / 2, std::max(2, s / 8));
    lv_obj_set_style_radius(part[4], line / 2, 0);
  }
  void color(lv_color_t c) {
    for (int i = 0; i < 5; ++i) {
      if (i < 2) lv_obj_set_style_border_color(part[i], c, 0);
      else lv_obj_set_style_bg_color(part[i], c, 0);
    }
  }
};

// The drawing of a die that is no cube. Dice of one kind and size share it.
struct DieLook {
  Sheet<DIE_LAYERS> sheet;
  int faces = 0, size = 0;
  float middle = 0, room = 0;  // where its number stands, and how wide that may be
};
inline std::shared_ptr<DieLook> die_look(int faces, int size, int rim, int ring) {
  static std::weak_ptr<DieLook> last;
  auto look = last.lock();
  if (look && look->faces == faces && look->size == size) return look;
  look = std::make_shared<DieLook>();
  const DieShape shape(faces);
  look->faces = faces, look->size = size, look->middle = shape.middle, look->room = shape.room;
  draw_die(look->sheet, faces, size, rim, ring - 1, ring);
  last = look;
  return look;
}

// One die: red with white pips for a d6, and for the others their own shape with a white number. The red and the white
// are the same day and night, so a die looks like a die and never like a key. It must outlive its LVGL objects.
struct Die {
  static constexpr int RING = 4;  // pixels
  static constexpr int RIM = 2 * RING;  // around the die, for the ring of a kept one
  lv_obj_t *box{}, *cube{}, *layer[DIE_LAYERS]{}, *pip[7]{}, *number{};
  int size = 0, faces = 0;
  std::shared_ptr<DieLook> look;
  void make(lv_obj_t *parent) {
    size = faces = 0;
    box = ui::block(parent, theme::KEY);
    lv_obj_set_style_bg_opa(box, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(box, 0, 0);
    cube = ui::block(box, theme::KEY);
    lv_obj_set_pos(cube, RIM, RIM);
    for (auto &l : layer) {
      l = lv_image_create(box);
      lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_set_pos(l, 0, 0);
      lv_obj_set_style_image_recolor_opa(l, LV_OPA_COVER, 0);
    }
    for (auto &p : pip) {
      p = ui::block(cube, theme::INK);
      lv_obj_set_style_radius(p, LV_RADIUS_CIRCLE, 0);
    }
    number = centered(box, Font::HEADLINE);
  }
  // Where the die itself starts.
  void at(int x, int y) { lv_obj_set_pos(box, x - RIM, y - RIM); }
  void resize(int s) {
    if (s == size) return;
    size = s, faces = 0;
    lv_obj_set_size(box, s + 2 * RIM, s + 2 * RIM);
    lv_obj_set_size(cube, s, s);
    lv_obj_set_style_radius(cube, s / 5, 0);
    static constexpr uint8_t COL[7] = {0, 2, 0, 2, 0, 2, 1}, ROW[7] = {0, 2, 2, 0, 1, 1, 1};
    const int d = std::max(4, s / 5), edge = s / 7, step = (s - 2 * edge - d) / 2;
    for (int i = 0; i < 7; ++i) place(pip[i], edge + COL[i] * step, edge + ROW[i] * step, d, d);
    lv_obj_set_width(number, s + 2 * RIM);
  }
  void set(int kind, int value) {
    // Pairs of pips come in the order a real die has them; the seventh is the middle.
    const bool pips = kind == 6;
    for (int i = 0; i < 7; ++i) show(pip[i], pips && (i == 6 ? value % 2 == 1 : i < value / 2 * 2));
    if (kind != faces) {
      faces = kind;
      show(cube, pips);
      show(number, !pips);
      for (auto *l : layer) show(l, !pips);
      if (!pips) {
        const auto now = die_look(kind, size, RIM, RING);
        for (int i = 0; i < DIE_LAYERS; ++i) {
          lv_image_set_src(layer[i], &now->sheet.image[i]);
          lv_obj_set_size(layer[i], now->sheet.w, now->sheet.h);
        }
        look = now;  // the one before goes only now, when nothing shows it
        // The size the highest number of this die takes, so the dice of a throw match.
        const Font f = fit(number, kind >= 10 ? "20" : "8", look->room * size, size * 3 / 5, {Font::DIGITS, Font::VALUE, Font::HEADLINE, Font::TITLE, Font::BODY});
        lv_obj_set_y(number, RIM + look->middle * size - ui::line_height(f) / 2);
      }
    }
    if (!pips) ui::set_text(number, std::to_string(value));
  }
  // A kept die has a ring around it.
  void color(bool kept) {
    const lv_color_t red = ui::color(theme::PRIDE_RED), white = ui::color(theme::PRIDE_WHITE);
    lv_obj_set_style_bg_color(cube, red, 0);
    lv_obj_set_style_outline_width(cube, kept ? RING : 0, 0);
    lv_obj_set_style_outline_pad(cube, RING - 1, 0);
    lv_obj_set_style_outline_color(cube, ui::color(theme::ACCENT), 0);
    const lv_color_t colors[DIE_LAYERS] = {red, ui::color(theme::PRIDE_BLACK), white, ui::color(theme::ACCENT)};
    for (int i = 0; i < DIE_LAYERS; ++i) lv_obj_set_style_image_recolor(layer[i], colors[i], 0);
    show(layer[DIE_RING], kept && faces != 6);
    for (auto *p : pip) lv_obj_set_style_bg_color(p, white, 0);
    ui::set_color(number, theme::PRIDE_WHITE);
  }
};

}  // namespace esphome::game_night
