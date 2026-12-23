// The screens of a game: who plays, the rules, the timer, the turn, and the scores.
#include "game_night.h"
#include "parts.h"

namespace esphome::game_night {

static constexpr uint32_t HURRY_MS = 10000;

// In a tile there is less height than on a card.
static int key_height(const GameNight *g) { return g->host ? std::max(ui::mm(7), ui::px(47)) : std::max(ui::mm(8), ui::px(54)); }

static constexpr uint32_t BACK = 0xF004D, LEFT = 0xF0141, RIGHT = 0xF0142;  // Tessera's arrow and chevrons

// The room of a card. In full screen the card's own room grows over the top bar to the edges of the glass, so the card
// brings a back key of its own. The plugin API has no call for this (0.32): it hides the bar beside the room it was given
// and stretches that room. Both go with the card, and with the setting off neither is touched.
struct Room {
  int w, h;
  bool full;
};
static Room room_of(GameNight *g, const tessera::CardContext &c) {
  if (g->host || !g->full_screen()) return {c.width, c.height, false};
  lv_obj_t *root = lv_obj_get_parent(c.parent);
  for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i)
    if (lv_obj_get_child(root, i) != c.parent) show(lv_obj_get_child(root, i), false);
  lv_obj_set_pos(c.parent, 0, 0);
  lv_obj_update_layout(root);
  lv_area_t outer, inner;
  lv_obj_get_coords(root, &outer);
  lv_obj_get_coords(c.parent, &inner);
  const int w = lv_area_get_width(&outer), h = lv_area_get_height(&outer);
  place(c.parent, outer.x1 - inner.x1, outer.y1 - inner.y1, w, h);
  return {w, h, true};
}

// The keys at the foot of a setup screen: on, and in a tile, which has no top bar with a back key, back beside it.
struct Foot {
  Key back, go;
  void make(const GameNight *g, lv_obj_t *parent, int w, int height) {
    const int h = key_height(g), y = height - h - (g->host ? 0 : ui::px(4)), aside = g->host ? h + ui::px(22) : 0;
    go.make(parent, Font::HEADLINE);
    go.at(aside, y, w - aside, h);
    back.make(parent, Font::ICON_SMALL);
    ui::set_text(back.word, ui::icon(BACK));
    back.at(0, y, h + ui::px(12), h);
    back.visible(aside);
  }
  void set(const char *word, bool on = true) {
    ui::set_text(go.word, word);
    go.color(on);
    if (!on) ui::set_color(go.word, theme::INK_SOFT);
    back.color(false);
  }
};

// ---- What a whole-page tile shows without a game ----

class FrontCard : public GameCard {
 public:
  using GameCard::GameCard;

  void open(const tessera::CardContext &c) override {
    g_->card = this;
    const int lv = ui::line_height(Font::VALUE), lb = ui::line_height(Font::BODY_LARGE), gap = ui::px(14);
    cup_.make(c.parent, TROPHY_GOLD);
    die_.make(c.parent, DIE_BODY);
    three_.make(c.parent, DIE_THREE_BODY);
    for (auto &p : pawn_) p.make(c.parent, PAWN_BODY);
    for (auto &k : key_) k.make(c.parent);
    const int kh = key_height(g_), lines = std::max(lb, kh);  // the hint, or after a game two keys in its place
    int y = std::max(0, (c.height - cup_.h - lv - lines - 2 * gap) / 2);
    const int foot = y + cup_.h, mid = c.width / 2, half = cup_.w / 2;
    cup_.at(mid - half, y);
    for (int i = 0; i < 2; ++i) pawn_[i].at(i ? mid + half + gap : mid - half - gap - pawn_[i].w, foot - pawn_[i].h);
    die_.at(std::max(0, mid - half - 2 * gap - pawn_[0].w - die_.w), foot - die_.h);
    three_.at(std::min(c.width - three_.w, mid + half + 2 * gap + pawn_[0].w), foot - three_.h);
    y = foot + gap;
    name_ = centered(c.parent, Font::VALUE);
    place(name_, 0, y, c.width, lv);
    hint_ = centered(c.parent, Font::BODY_LARGE, theme::INK_SOFT);
    place(hint_, 0, y + lv + gap / 2, c.width, lb);
    fit(name_, g_->text("game_tile"), c.width, lv, {Font::VALUE, Font::HEADLINE});
    ui::set_text(hint_, g_->text("tap_start"));
    lay_keys(key_, 0, y + lv + gap, c.width, kh, ui::px(10));
    paint();
  }
  void on_tap() override {
    if (key_[0].hit(tessera::tap_point())) return g_->open_standings();
    g_->open_setup();
  }
  void paint() override {
    color_cup(cup_);
    color_die(die_);
    color_die(three_);
    for (int i = 0; i < 2; ++i) color_pawn(pawn_[i], i + 1);
    ui::set_color(name_, theme::INK);
    ui::set_color(hint_, theme::INK_SOFT);
    const bool after = g_->last.game.sides;
    show(hint_, !after);
    for (int i = 0; i < 2; ++i) {
      key_[i].visible(after);
      ui::set_text(key_[i].word, g_->text(i ? "next_game" : "standings"));
      key_[i].color(i);
    }
  }

 private:
  Picture<4> cup_;
  Picture<3> die_, three_, pawn_[2];
  lv_obj_t *name_{}, *hint_{};
  Key key_[2];
};

// ---- Who is playing ----

class SetupCard : public GameCard {
 public:
  using GameCard::GameCard;

  void open(const tessera::CardContext &c) override {
    g_->card = this;
    const int gap = ui::px(10), h = key_height(g_), lh = ui::line_height(Font::BODY_LARGE);
    int y = 0;
    for (auto &k : side_) k.make(c.parent);
    lay_keys(side_, 0, y, c.width, h, gap);
    y += h + gap;
    hint_ = ui::label(c.parent, Font::BODY_LARGE, theme::INK_SOFT);
    place(hint_, 0, y, c.width, lh);
    y += lh + ui::px(6);
    for (int i = 0; i < COLORS; ++i) {
      chip_[i].make(c.parent);
      name_[i].make(chip_[i].box, Font::BODY_LARGE);
    }
    chips_y_ = y, w_ = c.width;
    y += 2 * (h + gap);
    // Between the names and Next: a die, a pawn for everyone who plays, and the cup.
    die_.make(c.parent, DIE_BODY);
    cup_.make(c.parent, CUP_GOLD);
    for (auto &p : pawn_) p.make(c.parent, PAWN_BODY);
    art_y_ = y - gap + (c.height - h - (g_->host ? 0 : ui::px(4)) - y + gap - cup_.h) / 2;
    foot_.make(g_, c.parent, c.width, c.height);
    paint();
  }

  bool on_back() override { return false; }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    Setup &s = g_->setup_;
    g_->touch();
    for (int i = 0; i < 2; ++i) if (side_[i].hit(p)) s.teams = i;
    for (int i = 0; i < COLORS; ++i) if (chip_[i].hit(p)) s.picked ^= 1 << i;
    if (foot_.back.hit(p)) return g_->leave_setup();
    if (foot_.go.hit(p) && count_() >= MIN_SIDES) return g_->open_rules();
    paint();
  }

  void paint() override {
    const Setup &s = g_->setup_;
    static constexpr const char *SIDES[2] = {"players", "teams"};
    for (int i = 0; i < 2; ++i) {
      ui::set_text(side_[i].word, g_->text(SIDES[i]));
      side_[i].color(s.teams == i);
    }
    ui::set_text(hint_, g_->text(s.teams ? "pick_teams" : "pick_players"));
    ui::set_color(hint_, theme::INK_SOFT);
    // The colors in use, three to a row.
    const int gap = ui::px(10), h = key_height(g_), cw = (w_ - 2 * gap) / 3, line = ui::px(4);
    int n = 0;
    for (int i = 0; i < COLORS; ++i) {
      Key &k = chip_[i];
      k.visible(g_->side_[i].used);
      if (!k.shown) continue;
      const bool on = s.picked >> i & 1;
      k.at(n % 3 * (cw + gap), chips_y_ + n / 3 * (h + gap), cw, h);
      ++n;
      lv_obj_set_style_bg_color(k.box, on ? ui::card_color(color_of(i)) : ui::color(theme::KEY), 0);
      lv_obj_set_style_border_width(k.box, on ? line : 0, 0);
      lv_obj_set_style_border_color(k.box, ui::color(theme::ACCENT), 0);
      const int in = on ? line : 0;  // LVGL counts from inside the border
      const std::string name = g_->name_of(i);
      const int room = cw - 2 * ui::px(8);
      const uint32_t icon = g_->icon_of(i);
      const int left = room - (icon ? ui::line_height(Font::ICON_SMALL) + ui::px(6) : 0);
      // A long name takes the smaller letters, and then the icon's place too.
      const Font f = ui::text_width(name, Font::BODY_LARGE) <= left ? Font::BODY_LARGE : Font::BODY;
      name_[i].set(ui::text_width(name, f) <= left ? icon : 0, name, f, ui::px(8) - in, -in, room, h);
      name_[i].color(ui::color(on ? theme::INK : theme::INK_SOFT));
    }
    const int plays = count_(), apart = ui::px(6), foot = art_y_ + cup_.h;
    // The more pawns, the closer together, where the room asks for it.
    const int step = std::min(ui::px(42), (w_ - die_.w - cup_.w - pawn_[0].w - 2 * apart) / std::max(1, plays - 1));
    const int wide = plays ? (plays - 1) * step + pawn_[0].w : 0;
    int x = (w_ - die_.w - wide - cup_.w - 2 * apart) / 2;
    die_.at(x, foot - die_.h);
    x += die_.w + apart;
    for (int i = 0; i < COLORS; ++i) {
      const bool on = g_->side_[i].used && (s.picked >> i & 1);
      pawn_[i].visible(on);
      if (!on) continue;
      pawn_[i].at(x, foot - pawn_[i].h);
      color_pawn(pawn_[i], i);
      x += step;
    }
    cup_.at(x - (plays ? step - pawn_[0].w : 0) + apart, art_y_);
    color_die(die_);
    color_cup(cup_);
    const bool ready = plays >= MIN_SIDES;
    foot_.set(g_->text("next"), ready);
  }

 private:
  int count_() const {
    int n = 0;
    for (int i = 0; i < COLORS; ++i) n += g_->side_[i].used && (g_->setup_.picked >> i & 1);
    return n;
  }
  int chips_y_ = 0, w_ = 0, art_y_ = 0;
  Picture<3> die_, pawn_[COLORS];
  Picture<4> cup_;
  Key side_[2], chip_[COLORS];
  Foot foot_;
  Named name_[COLORS];
  lv_obj_t *hint_{};
};

// ---- How it is scored, the rounds and the dice ----

class RulesCard : public GameCard {
 public:
  using GameCard::GameCard;

  void open(const tessera::CardContext &c) override {
    g_->card = this;
    w_ = c.width;
    for (auto &k : score_) k.make(c.parent);
    for (auto &k : wins_) k.make(c.parent);
    for (auto &k : from_) k.make(c.parent);
    for (auto &k : round_) k.make(c.parent, Font::HEADLINE);
    for (auto &k : dice_) k.make(c.parent);
    for (auto &l : line_) {
      l.word = ui::label(c.parent, Font::BODY_LARGE);
      l.value = centered(c.parent, Font::HEADLINE);
    }
    foot_.make(g_, c.parent, w_, c.height);
    paint();
  }

  bool on_back() override {
    g_->open_setup();
    return true;
  }

  bool tap_repeats() override {
    const tessera::Point p = tessera::tap_point();
    for (auto &k : from_) if (k.hit(p)) return true;
    return round_[0].hit(p) || round_[1].hit(p);
  }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    Setup &s = g_->setup_;
    g_->touch();
    if (foot_.back.hit(p)) return g_->open_setup();
    if (foot_.go.hit(p)) return g_->open_timer();
    for (int i = 0; i < 3; ++i) if (score_[i].hit(p)) s.score = static_cast<Score>(i);
    for (int i = 0; i < 2; ++i) {
      if (wins_[i].hit(p)) s.lowest = i;
      if (round_[i].hit(p)) s.rounds = std::clamp(s.rounds + (i ? 1 : -1), 0, MAX_ROUNDS);
      if (dice_[i].hit(p)) s.dice = i == 0;
    }
    // Four keys reach any number in a few taps: back to 0, or that much more.
    for (int i = 0; i < 4; ++i) if (from_[i].hit(p)) s.from = i ? std::min(s.from + ADD[i], MAX_POINTS) : 0;
    paint();
  }

  void paint() override {
    const Setup &s = g_->setup_;
    const bool points = s.score == Score::POINTS;
    // Five rows with points, and room between the last one and Next.
    const int gap = ui::px(8), h = std::min(key_height(g_), (foot_.go.y - ui::px(14) - 4 * gap) / 5);
    int y = 0;
    static constexpr const char *SCORES[3] = {"points", "wins", "no_score"}, *LEADS[2] = {"highest", "lowest"};
    for (int i = 0; i < 3; ++i) {
      ui::set_text(score_[i].word, g_->text(SCORES[i]));
      score_[i].color(static_cast<int>(s.score) == i);
    }
    lay_keys(score_, 0, y, w_, h, gap);
    y += h + gap;
    for (int i = 0; i < 2; ++i) {
      wins_[i].visible(points);
      ui::set_text(wins_[i].word, g_->text(LEADS[i]));
      wins_[i].color(s.lowest == (i == 1));
    }
    for (auto &k : from_) k.visible(points);
    if (points) {
      lay_keys(wins_, 0, y, w_, h, gap);
      y += h + gap;
      const int kw = ui::px(60), small = ui::px(6), keys = 4 * kw + 3 * small;
      for (int i = 0; i < 4; ++i) {
        ui::set_text(from_[i].word, i ? "+" + std::to_string(ADD[i]) : "0");
        from_[i].color(false);
        from_[i].at(w_ - keys + i * (kw + small), y, kw, h);
      }
      line_[0].set(g_->text("start_at"), std::to_string(s.from), y, h, ui::px(82), ui::px(82), w_ - keys - small);
      y += h + gap;
    }
    line_[0].visible(points);
    const int kw = ui::px(80), vw = ui::px(84);
    for (int i = 0; i < 2; ++i) {
      ui::set_text(round_[i].word, i ? "+" : "-");
      round_[i].color(false);
      round_[i].at(w_ - (i ? kw : 2 * kw + vw), y, kw, h);
    }
    line_[1].set(g_->text("rounds"), s.rounds ? std::to_string(s.rounds) : std::string(g_->text("off")), y, h, w_ - 2 * kw - vw, w_ - kw - vw, w_ - kw);
    y += h + gap;
    for (int i = 0; i < 2; ++i) {
      ui::set_text(dice_[i].word, g_->text(i ? "off" : "on"));
      dice_[i].color(s.dice == (i == 0));
      dice_[i].at(w_ - (2 - i) * (kw + vw / 2) + (i ? gap / 2 : 0), y, kw + vw / 2 - gap / 2, h);
    }
    line_[2].set(g_->text("use_dice"), "", y, h, w_ - 2 * kw - vw, w_ - kw - vw, w_ - kw);
    foot_.set(g_->text("next"));
  }

 private:
  static constexpr int ADD[4] = {0, 1, 10, 100};
  // What a row is about in the first `room` pixels, and its value between `from` and `to`.
  struct Line {
    lv_obj_t *word{}, *value{};
    void set(const std::string &what, const std::string &much, int y, int h, int room, int from, int to) {
      const int lw = ui::line_height(Font::BODY_LARGE), lv = ui::line_height(Font::HEADLINE);
      ui::set_text(word, what);
      ui::set_text(value, much);
      place(word, 0, y + (h - lw) / 2, room, lw);
      place(value, from, y + (h - lv) / 2, to - from, lv);
      ui::set_color(word, theme::INK);
      ui::set_color(value, theme::INK);
    }
    void visible(bool on) {
      show(word, on);
      show(value, on);
    }
  };
  int w_ = 0;
  Key score_[3], wins_[2], from_[4], round_[2], dice_[2];
  Foot foot_;
  Line line_[3];
};

// ---- The timer ----

class TimerCard : public GameCard {
 public:
  using GameCard::GameCard;

  void open(const tessera::CardContext &c) override {
    g_->card = this;
    const int gap = ui::px(10), h = key_height(g_), lh = ui::line_height(Font::BODY_LARGE);
    w_ = c.width;
    int y = 0;
    hint_ = ui::label(c.parent, Font::BODY_LARGE, theme::INK_SOFT);
    place(hint_, 0, y, w_, lh);
    y += lh + ui::px(6);
    for (auto &k : who_) k.make(c.parent);
    lay_keys(who_, 0, y, w_, h, gap);
    y += h + gap + ui::px(4);
    for (auto &k : how_) k.make(c.parent);
    lay_keys(how_, 0, y, w_, h, gap);
    y += h + gap + ui::px(8);
    const int dh = ui::line_height(Font::DIGITS), side = ui::px(80);
    time_y_ = y, side_w_ = side;
    time_.make(c.parent);
    less_.make(c.parent, Font::HEADLINE);
    more_.make(c.parent, Font::HEADLINE);
    less_.at(0, y + (dh - h) / 2, side, h);
    more_.at(w_ - side, y + (dh - h) / 2, side, h);
    foot_.make(g_, c.parent, w_, c.height);
    paint();
  }

  bool on_back() override {
    g_->open_rules();
    return true;
  }

  // - and + take taps as fast as they come.
  bool tap_repeats() override { return less_.hit(tessera::tap_point()) || more_.hit(tessera::tap_point()); }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    Timer &t = g_->setup_.timer;
    g_->touch();
    if (foot_.back.hit(p)) return g_->open_rules();
    if (foot_.go.hit(p)) return g_->start();
    if (who_[0].hit(p) && who() != 0) t = Timer::TURN;
    if (who_[1].hit(p) && who() != 1) t = Timer::ROUND;
    if (who_[2].hit(p)) t = Timer::NONE;
    for (int i = 0; i < 2; ++i)
      if (how_[i].hit(p)) t = who() ? (i ? Timer::WHOLE : Timer::ROUND) : (i ? Timer::BANK : Timer::TURN);
    if (t != Timer::NONE && (less_.hit(p) || more_.hit(p))) {
      uint16_t &s = g_->setup_.seconds[static_cast<int>(t)];
      const bool up = more_.hit(p);
      const int step = s > 300 || (up && s == 300) ? 60 : s > 60 || (up && s == 60) ? 15 : 5;
      s = std::clamp(s + (up ? step : -step), 5, 5400);
    }
    paint();
  }

  void paint() override {
    const Setup &s = g_->setup_;
    static constexpr const char *WHO[3] = {"each_side", "everyone", "no_timer"};
    ui::set_text(hint_, g_->text("one_timer_for"));
    ui::set_color(hint_, theme::INK_SOFT);
    for (int i = 0; i < 3; ++i) {
      ui::set_text(who_[i].word, g_->text(i == 0 ? (s.teams ? "each_team" : "each_player") : WHO[i]));
      who_[i].color(who() == i);
    }
    const bool timed = s.timer != Timer::NONE;
    for (int i = 0; i < 2; ++i) {
      how_[i].visible(timed);
      ui::set_text(how_[i].word, g_->text(who() == 1 ? (i ? "whole_game" : "each_round") : (i ? "time_bank" : "each_turn")));
      how_[i].color(s.timer == (who() == 1 ? (i ? Timer::WHOLE : Timer::ROUND) : (i ? Timer::BANK : Timer::TURN)));
    }
    less_.visible(timed);
    more_.visible(timed);
    ui::set_text(less_.word, "-");
    ui::set_text(more_.word, "+");
    less_.color(false);
    more_.color(false);
    if (timed) {
      time_.set(s.seconds[static_cast<int>(s.timer)] * 1000u, side_w_, time_y_, w_ - 2 * side_w_, true);
      time_.color(ui::color(theme::INK));
    }
    show(time_.right, timed);
    if (!timed) {
      show(time_.left, false);
      for (auto *d : time_.dot) show(d, false);
    }
    foot_.set(g_->text("start_game"));
  }

 private:
  int who() const { return g_->setup_.timer == Timer::NONE ? 2 : g_->shared() ? 1 : 0; }
  int w_ = 0, time_y_ = 0, side_w_ = 0;
  Key who_[3], how_[2], less_, more_;
  Foot foot_;
  BigTime time_;
  lv_obj_t *hint_{};
};

// ---- The turn, in the color of who plays ----

class PlayCard : public GameCard {
 public:
  using GameCard::GameCard;

  void open(const tessera::CardContext &c) override {
    g_->card = this;
    const Room room = room_of(g_, c);
    w_ = room.w, full_ = room.full, here_ = g_->host;
    const int gap = ui::px(10);
    pad_ = here_ ? 0 : ui::px(14), key_h_ = key_height(g_);
    ground_ = ui::block(c.parent, theme::CARD);
    place(ground_, 0, 0, room.w, room.h);
    lv_obj_set_style_radius(ground_, full_ ? 0 : ui::px(22), 0);
    back_.make(ground_, Font::ICON_SMALL);
    ui::set_text(back_.word, ui::icon(BACK));
    back_.at(pad_, pad_, key_h_, key_h_);
    lv_obj_set_style_radius(back_.box, LV_RADIUS_CIRCLE, 0);
    back_.visible(full_ || here_);
    if (here_) lv_obj_set_style_bg_opa(ground_, LV_OPA_TRANSP, 0);  // the tile itself has the color
    head_.make(ground_, Font::HEADLINE);
    head_y_ = full_ || here_ ? pad_ : gap;
    head_h_ = full_ || here_ ? key_h_ : ui::line_height(Font::HEADLINE);
    int top = head_y_ + head_h_ + gap;
    // The rounds: a key back and a key on, as a turn does not say when a round is over. With a timer for each round the
    // tap that starts the next one counts them.
    counts_ = g_->setup_.rounds && g_->setup_.timer != Timer::ROUND;
    for (int i = 0; i < 2; ++i) {
      step_[i].make(ground_, Font::ICON_SMALL);
      ui::set_text(step_[i].word, ui::icon(i ? RIGHT : LEFT));
      step_[i].at(i ? w_ - pad_ - ui::px(70) : pad_, top, ui::px(70), std::max(ui::mm(7), ui::px(46)));
      step_[i].visible(counts_);
    }
    round_ = centered(ground_, Font::HEADLINE);
    const int lt = ui::line_height(Font::HEADLINE);
    place(round_, pad_ + ui::px(76), top + (step_[0].h - lt) / 2, w_ - 2 * pad_ - ui::px(152), lt);
    show(round_, counts_);
    if (counts_) top += step_[0].h + gap;

    keys_y_ = room.h - pad_ - key_h_;
    const int hint_h = ui::line_height(Font::BODY_LARGE), hint_y = keys_y_ - gap - hint_h;
    hint_ = centered(ground_, Font::BODY_LARGE);
    place(hint_, pad_, hint_y, w_ - 2 * pad_, hint_h);

    if (g_->timed()) {
      const int ring = std::min(w_ - 2 * pad_, hint_y - gap - top), stroke = std::max(8, ring / 14);
      arc_ = lv_arc_create(ground_);
      lv_obj_remove_style_all(arc_);
      lv_obj_remove_flag(arc_, LV_OBJ_FLAG_CLICKABLE);
      place(arc_, (w_ - ring) / 2, top, ring, ring);
      lv_arc_set_rotation(arc_, 270);
      lv_arc_set_bg_angles(arc_, 0, 360);
      for (auto part : {LV_PART_MAIN, LV_PART_INDICATOR}) lv_obj_set_style_arc_width(arc_, stroke, part);
      lv_obj_set_style_arc_opa(arc_, LV_OPA_20, LV_PART_MAIN);
      lv_obj_set_style_arc_rounded(arc_, true, LV_PART_INDICATOR);
      room_ = ring - 2 * stroke - gap;
      time_y_ = top + ring / 2 - (ui::line_height(Font::DIGITS) + ui::line_height(Font::BODY)) / 2;
      time_.make(ground_);
      status_ = centered(ground_, Font::BODY);
      place(status_, (w_ - room_) / 2, time_y_ + ui::line_height(Font::DIGITS), room_, ui::line_height(Font::BODY));
    } else {
      // No timer, so nothing that counts: the pawn of whose turn it is.
      const bool large = hint_y - gap - top >= MASKS[PIECE_BODY].h;
      pawn_.make(ground_, large ? PIECE_BODY : PAWN_BODY);
      pawn_.at((w_ - pawn_.w) / 2, top + (hint_y - gap - top - pawn_.h) / 2);
    }
    // Before the first turn everyone stands in a row, and the pick goes along it.
    const int n = g_->game.sides;
    if (n && !g_->shared()) {
      const int lift = ui::px(12), names = ui::line_height(Font::BODY) + ui::px(6), high = hint_y - gap - top;
      slot_ = (w_ - 2 * pad_) / n, plate_w_ = std::min(slot_ - ui::px(4), ui::px(132));
      const bool large = MASKS[PIECE_BODY].w + ui::px(12) <= slot_ && MASKS[PIECE_BODY].h + 2 * lift + names <= high;
      const Mask &m = MASKS[large ? PIECE_BODY : PAWN_BODY];
      bool named = true;
      for (int i = 0; i < n; ++i) named &= ui::text_width(g_->side_name(i), Font::BODY) <= slot_ - ui::px(8);
      const int plate_h = m.h + 2 * lift + (named ? names : 0);
      line_y_ = top + (high - plate_h) / 2 + lift;
      plate_ = ui::block(ground_, theme::CARD);
      lv_obj_set_size(plate_, plate_w_, plate_h);
      lv_obj_set_style_radius(plate_, ui::px(18), 0);
      for (int i = 0; i < n; ++i) {
        line_[i].make(ground_, large ? PIECE_BODY : PAWN_BODY);
        line_[i].at(pad_ + i * slot_ + (slot_ - m.w) / 2, line_y_);
        if (!named) continue;
        word_[i] = centered(ground_, Font::BODY);
        place(word_[i], pad_ + i * slot_, line_y_ + m.h + ui::px(6), slot_, ui::line_height(Font::BODY));
        ui::set_text(word_[i], g_->side_name(i));
      }
    }
    for (auto &k : key_) k.make(ground_);
    paint();
  }

  // One step of the pick changes two pawns, not the card.
  void hop() override { g_->picking() ? light_() : paint(); }

  bool on_back() override {
    g_->leave_unstarted();
    return false;
  }

  // The rounds take taps as fast as they come.
  bool tap_repeats() override { return step_[0].hit(tessera::tap_point()) || step_[1].hit(tessera::tap_point()); }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    const Phase was = g_->game.phase;
    g_->touch();
    if (back_.hit(p)) {
      g_->leave_unstarted();
      if (here_) return g_->open_setup();
      return tessera::close_card();
    }
    if (g_->picking()) return g_->land();
    if (step_[0].hit(p) || step_[1].hit(p)) {
      g_->turn_round(step_[1].hit(p) ? 1 : -1);
    } else if (key_[0].hit(p)) {
      was == Phase::READY ? g_->pick_first() : g_->toggle_pause();
    } else if (key_[1].hit(p)) {
      return g_->open_scores();
    } else if (key_[2].hit(p)) {
      return g_->start();
    } else if (key_[3].hit(p)) {
      return g_->end();
    } else if (key_[4].hit(p)) {
      g_->show_dice();
    } else if (p.y < keys_y_ - ui::px(4) && p.y >= (counts_ ? step_[0].y + step_[0].h : head_y_ + head_h_)) {
      g_->tap();  // not a miss beside a key, which would pass the turn
    }
    paint();
  }

  void paint() override {
    const Game &s = g_->game;
    const Setup &set = g_->setup_;
    if (!s.sides) {  // no game: only the bench opens this then
      for (auto *k : {&back_, &step_[0], &step_[1], &key_[0], &key_[1], &key_[2], &key_[3], &key_[4]}) k->visible(false);
      return;
    }
    const bool ready = s.phase == Phase::READY, paused = s.phase == Phase::PAUSED, all = g_->shared(), picking = g_->picking();
    // Everyone's timer is nobody's color: the dark face of an instrument, in both looks.
    const lv_color_t ink = ui::color(all ? theme::INSTRUMENT_INK : theme::INK);
    lv_obj_set_style_bg_color(ground_, all ? ui::color(theme::INSTRUMENT) : picking ? ui::color(theme::CARD) : ui::card_color(g_->side_color(s.side)), 0);
    if (!full_ && !here_) edge(ground_);
    // In a tile there is nothing to go back to once the game runs.
    if (here_) back_.visible(ready);
    for (auto *l : {hint_, round_}) lv_obj_set_style_text_color(l, ink, 0);
    head_.color(ink);

    std::string head;
    if (set.timer == Timer::ROUND) head = g_->round_text();
    else if (set.timer == Timer::WHOLE) head = g_->text("everyone_plays");
    else if (picking) head = g_->text("who_first");
    else head = g_->say(ready ? "goes_first" : "turn", g_->side_name(s.side));
    const int left = back_.shown ? back_.x + back_.w + ui::px(8) : pad_, hw = w_ - 2 * left;
    const uint32_t icon = all || picking ? 0 : g_->side_icon(s.side);
    const int iw = icon ? ui::line_height(Font::ICON_SMALL) + ui::px(8) : 0;
    const bool wide = ui::text_width(head, Font::HEADLINE) + iw > hw;
    // In full screen a long name may run on to the right edge: nothing stands there.
    const bool very = back_.shown && ui::text_width(head, Font::TITLE) + iw > hw;
    head_.set(icon, head, wide ? Font::TITLE : Font::HEADLINE, left, head_y_, very ? w_ - left - pad_ : hw, head_h_);
    ui::set_text(round_, g_->round_text());

    std::string hint;
    if (picking) hint = "";
    else if (ready) hint = g_->text("tap_start");
    else if (paused) hint = g_->timed() ? "" : g_->text("paused");
    else if (set.timer == Timer::ROUND && !g_->last_round()) hint = tessera::format(g_->text("tap_round"), s.round + 1);
    else if (all) hint = g_->text("tap_pause");
    else hint = g_->say("tap_pass", g_->side_name((s.side + 1) % s.sides));
    ui::set_text(hint_, hint);

    static constexpr const char *WORDS[5] = {"pause", "scores", "new_game", "end_game", "dice"};
    for (int i = 0; i < 5; ++i) ui::set_text(key_[i].word, g_->text(WORDS[i]));
    if (ready || paused) ui::set_text(key_[0].word, g_->text(ready ? "again" : "resume"));
    if (g_->dice.rolls) ui::set_text(key_[4].word, tessera::format(g_->text("dice_total"), g_->dice.total()));
    if (set.score == Score::WINS) ui::set_text(key_[1].word, g_->text("winner"));
    key_[0].visible(!(ready && all) && !picking);
    key_[1].visible(set.score != Score::NONE && !ready);
    key_[2].visible(paused);
    key_[3].visible(paused);
    key_[4].visible(set.dice && !paused && !picking);
    lay_keys(key_, pad_, keys_y_, w_ - 2 * pad_, key_h_, ui::px(8));
    for (auto &k : key_) k.color(false);
    back_.color(false);
    for (auto &k : step_) k.color(false);
    lined_ = ready && !all;
    if (plate_) {
      show(plate_, lined_);
      for (int i = 0; i < s.sides; ++i) {
        line_[i].visible(lined_);
        if (word_[i]) show(word_[i], lined_);
        color_pawn(line_[i], s.color[i]);
      }
      if (lined_) light_();
    }
    if (!arc_) {
      pawn_.visible(!lined_);
      return color_pawn(pawn_, s.color[s.side]);
    }
    show(arc_, !lined_);
    show(status_, !lined_);
    lv_obj_set_style_arc_color(arc_, ink, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc_, ink, LV_PART_INDICATOR);
    lv_obj_set_style_text_color(status_, ink, 0);
    time_.color(ink);
    second();
  }

  // Only what a second changes: a whole card drawn again each second would cost the screen its touch.
  void second() override {
    if (!arc_) return;
    if (lined_) {
      for (auto *o : {time_.left, time_.right, time_.dot[0], time_.dot[1]}) show(o, false);
      return;
    }
    show(time_.right, true);
    const Game &s = g_->game;
    const uint32_t shown = g_->left();
    time_.set(shown, (w_ - room_) / 2, time_y_, room_);
    ui::set_text(status_, g_->text(s.phase == Phase::PAUSED ? "paused" : shown == 0 ? "times_up"
                                   : s.phase == Phase::RUNNING && shown <= HURRY_MS ? "hurry" : "left"));
    const int angle = static_cast<int>(360ULL * std::min(shown, g_->full_ms()) / g_->full_ms());
    if (angle == angle_) return;
    lv_arc_set_angles(arc_, 0, angle_ = angle);
    lv_obj_set_style_arc_opa(arc_, angle > 0 ? LV_OPA_COVER : LV_OPA_TRANSP, LV_PART_INDICATOR);
  }

 private:
  // Who has the light stands on a plate, a step up. The others fade.
  void light_() {
    const int lit = g_->lit();
    const bool picking = g_->picking();
    lv_obj_set_pos(plate_, pad_ + lit * slot_ + (slot_ - plate_w_) / 2, line_y_ - ui::px(12) - ui::px(6));
    lv_obj_set_style_bg_color(plate_, picking ? ui::card_color(g_->side_color(lit)) : ui::color(theme::CARD), 0);
    for (int i = 0; i < g_->game.sides; ++i) {
      const lv_opa_t opa = i == lit ? LV_OPA_COVER : picking ? LV_OPA_60 : LV_OPA_30;
      line_[i].at(pad_ + i * slot_ + (slot_ - line_[i].w) / 2, line_y_ - (i == lit ? ui::px(6) : 0));
      for (auto *o : line_[i].layer) lv_obj_set_style_image_opa(o, opa, 0);
      if (!word_[i]) continue;
      ui::set_color(word_[i], theme::INK);
      lv_obj_set_style_text_opa(word_[i], opa, 0);
    }
  }
  int slot_ = 0, plate_w_ = 0, line_y_ = 0;
  bool lined_ = false;
  lv_obj_t *plate_{}, *word_[MAX_SIDES]{};
  Picture<3> line_[MAX_SIDES];
  int w_ = 0, pad_ = 0, room_ = 0, time_y_ = 0, head_y_ = 0, head_h_ = 0, keys_y_ = 0, key_h_ = 0, angle_ = -1;
  bool full_ = false, here_ = false, counts_ = false;
  lv_obj_t *ground_{}, *hint_{}, *round_{}, *arc_{}, *status_{};  // no arc: no timer
  Named head_;
  BigTime time_;
  Picture<3> pawn_;
  Key back_, step_[2], key_[5];
};

// ---- Points: a row for each side. Wins: a block for each side, and a tap on it is the win. ----

class ScoresCard : public GameCard {
 public:
  using GameCard::GameCard;

  void open(const tessera::CardContext &c) override {
    g_->card = this;
    const Room room = room_of(g_, c);
    wins_ = g_->setup_.score == Score::WINS;
    lv_obj_t *parent = c.parent;
    if (room.full) {
      parent = page_ = ui::block(c.parent, theme::PAGE);
      lv_obj_set_style_radius(page_, 0, 0);
      place(page_, 0, 0, room.w, room.h);
    }
    const int pad = room.full ? ui::px(14) : 0, kh = key_height(g_), small = ui::px(8);
    x_ = pad, w_ = room.w - 2 * pad;
    int y = pad;
    // The first row: back in full screen, and how much a tap counts (or the question who won).
    back_.make(parent, Font::ICON_SMALL);
    ui::set_text(back_.word, ui::icon(BACK));
    back_.at(pad, y, kh, kh);
    lv_obj_set_style_radius(back_.box, LV_RADIUS_CIRCLE, 0);
    const bool own = room.full || g_->host;  // a back key of its own
    back_.visible(own);
    const int from = pad + (own ? kh + small : 0);
    for (auto &k : per_) {
      k.make(parent);
      k.visible(!wins_);
    }
    // What was thrown last can be counted in one tap.
    thrown_.make(parent);
    thrown_.visible(!wins_ && g_->setup_.dice && g_->dice.rolled);
    int end = pad + w_;
    if (thrown_.shown) {
      const std::string words = tessera::format(g_->text("dice_total"), g_->dice.total());
      const int tw = ui::text_width(words, Font::BODY_LARGE) + ui::px(20);
      ui::set_text(thrown_.word, words);
      thrown_.at(end - tw, y, tw, kh);
      end -= tw + small;
    }
    if (!wins_) lay_keys(per_, from, y, end - from, kh, small);
    title_ = centered(parent, Font::HEADLINE);
    place(title_, from, y + (kh - ui::line_height(Font::HEADLINE)) / 2, w_ - 2 * (from - pad), ui::line_height(Font::HEADLINE));
    show(title_, wins_ && own);
    if (own || !wins_) y += kh + ui::px(10);

    const int n = std::max(1, g_->game.sides), gap = ui::px(wins_ ? 10 : g_->host ? 4 : 6), high = room.h - y - pad;
    const int cols = wins_ ? 2 : 1, rows = (n + cols - 1) / cols;
    h_ = std::min((high - (rows - 1) * gap) / rows, ui::px(wins_ ? 170 : 72));
    cw_ = (w_ - (cols - 1) * gap) / cols;
    step_ = ui::px(76);
    for (int i = 0; i < n; ++i) {
      Row &r = row_[i];
      r.x = pad + i % cols * (cw_ + gap), r.y = y + i / cols * (h_ + gap);
      if (wins_) {
        r.block.make(parent);
        r.block.at(r.x, r.y, cw_, h_);
        r.name.make(r.block.box, Font::TITLE);
        r.value = centered(r.block.box, Font::DIGITS);
        r.cup.make(r.block.box, ui::px(30));
        lv_obj_set_pos(r.cup.box, cw_ - ui::px(40), ui::px(10));
      } else {
        r.name.make(parent, Font::HEADLINE);
        r.cup.make(parent, ui::px(30));
        r.less.make(parent, Font::HEADLINE);
        r.more.make(parent, Font::HEADLINE);
        r.value = centered(parent, Font::VALUE);
        const int rh = std::min(h_, kh), ky = r.y + (h_ - rh) / 2, end = pad + w_;
        r.more.at(end - step_, ky, step_, rh);
        r.less.at(end - 2 * step_ - value_w(), ky, step_, rh);
      }
    }
    paint();
  }

  bool on_back() override {
    g_->open_play();
    return true;
  }

  // More points than one tap gives are more fast taps on +.
  bool tap_repeats() override { return !wins_ && !back_.hit(tessera::tap_point()); }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    g_->touch();
    if (back_.hit(p)) return g_->open_play();
    for (int i = 0; i < 4; ++i)
      if (per_[i].hit(p)) {
        by_dice_ = false;
        g_->set_per_tap(i);
        return paint();
      }
    if (thrown_.hit(p)) {
      by_dice_ = true;
      return paint();
    }
    for (int i = 0; i < g_->game.sides; ++i) {
      if (wins_) {
        if (row_[i].block.hit(p)) return g_->won(i);
      } else if (row_[i].less.hit(p) || row_[i].more.hit(p)) {
        const int by = by_();
        g_->add_point(i, row_[i].more.hit(p) ? by : -by);
        return paint();
      }
    }
  }

  void paint() override {
    if (page_) lv_obj_set_style_bg_color(page_, ui::color(theme::PAGE), 0);
    back_.color(false);
    ui::set_text(title_, tessera::format(g_->text("who_won"), g_->number));
    ui::set_color(title_, theme::INK);
    const std::string by = std::to_string(by_());
    thrown_.color(by_dice_);
    for (int i = 0; i < 4; ++i) {
      ui::set_text(per_[i].word, std::to_string(PER_TAP[i]));
      per_[i].color(!by_dice_ && i == g_->setup_.per_tap);
    }
    for (int i = 0; i < g_->game.sides; ++i) {
      Row &r = row_[i];
      const int value = g_->score(i);
      const bool leads = g_->leads(i);
      const std::string name = g_->side_name(i);
      show(r.cup.box, leads);
      if (wins_) {
        const int lh = ui::line_height(Font::TITLE);
        const Font f = fit(r.value, std::to_string(value), cw_, h_ - lh, {Font::DIGITS, Font::VALUE, Font::HEADLINE});
        const int vh = ui::line_height(f), y = (h_ - lh - vh) / 2;
        lv_obj_set_style_bg_color(r.block.box, ui::card_color(g_->side_color(i)), 0);
        edge(r.block.box);
        const int side = ui::px(leads && y < ui::px(38) ? 42 : 10);
        r.name.set(g_->side_icon(i), name, Font::TITLE, side, y, cw_ - 2 * side, lh);
        place(r.value, 0, y + lh, cw_, vh);
        r.cup.color(ui::color(theme::INK));
      } else {
        const int cup = ui::px(30), room = w_ - 2 * step_ - value_w() - ui::px(8) - (leads ? cup + ui::px(8) : 0);
        const uint32_t icon = g_->side_icon(i);
        const int letters = room - (icon ? ui::line_height(Font::ICON_SMALL) + ui::px(8) : 0);
        const Font f = ui::text_width(name, Font::HEADLINE) <= letters ? Font::HEADLINE : Font::TITLE;
        // A long name that leads takes its icon's place too.
        r.name.set(ui::text_width(name, f) <= letters ? icon : 0, name, f, x_, r.y, room, h_, false);
        lv_obj_set_pos(r.cup.box, x_ + room + ui::px(4), r.y + (h_ - cup) / 2);
        r.cup.color(ui::tone_color(tessera::Tone::BUSY, theme::INK));
        const Font big = fit(r.value, std::to_string(value), value_w() - ui::px(10), h_, {Font::VALUE, Font::HEADLINE, Font::TITLE});
        const int vh = ui::line_height(big);
        place(r.value, x_ + w_ - step_ - value_w(), r.y + (h_ - vh) / 2, value_w(), vh);
        for (Key *k : {&r.less, &r.more}) {
          ui::set_text(k->word, (k == &r.more ? "+" : "-") + by);
          k->color(false);
          lv_obj_set_style_bg_color(k->box, ui::card_color(g_->side_color(i)), 0);
          edge(k->box);
        }
      }
      r.name.color(ui::color(theme::INK));
      ui::set_color(r.value, theme::INK);
    }
  }

 private:
  static int value_w() { return ui::px(84); }
  int by_() const { return by_dice_ ? g_->dice.total() : PER_TAP[g_->setup_.per_tap]; }
  struct Row {
    int x = 0, y = 0;
    Key block, less, more;
    Named name;
    Trophy cup;
    lv_obj_t *value{};
  };
  bool wins_ = false, by_dice_ = false;
  int x_ = 0, w_ = 0, h_ = 0, cw_ = 0, step_ = 0;
  lv_obj_t *page_{}, *title_{};
  Key back_, per_[4], thrown_;
  Row row_[MAX_SIDES];
};

// ---- After a game: who came where, and the games won tonight ----

class StandingsCard : public GameCard {
 public:
  using GameCard::GameCard;

  void open(const tessera::CardContext &c) override {
    g_->card = this;
    const Room room = room_of(g_, c);
    lv_obj_t *parent = c.parent;
    if (room.full) {
      parent = page_ = ui::block(c.parent, theme::PAGE);
      lv_obj_set_style_radius(page_, 0, 0);
      place(page_, 0, 0, room.w, room.h);
    }
    const int pad = room.full ? ui::px(14) : 0, kh = key_height(g_), gap = ui::px(6);
    x_ = pad, w_ = room.w - 2 * pad;
    points_ = g_->last.points;
    // The first line: what this is, and over the numbers what they count.
    const int lh = ui::line_height(Font::HEADLINE), lb = ui::line_height(Font::BODY);
    title_ = ui::label(parent, Font::HEADLINE);
    place(title_, x_ + ui::px(4), pad, w_ - 2 * num_w() - ui::px(8), lh);
    show(title_, room.full || g_->host);  // else the card's own bar says it
    for (int i = 0; i < 2; ++i) {
      over_[i] = centered(parent, Font::BODY, theme::INK_SOFT);
      place(over_[i], x_ + w_ - (2 - i) * num_w(), pad + lh - lb, num_w(), lb);
    }
    const int y = pad + lh + ui::px(6), foot = room.h - pad - kh, n = std::max(1, g_->last.game.sides);
    for (auto &k : key_) k.make(parent);
    lay_keys(key_, x_, foot, w_, kh, ui::px(10));
    const int high = foot - ui::px(10) - y;
    h_ = std::min((high - (n - 1) * gap) / n, ui::px(64));
    for (int i = 0; i < n; ++i) {
      Row &r = row_[i];
      r.y = y + i * (h_ + gap);
      r.box = ui::block(parent, theme::CARD);
      place(r.box, x_, r.y, w_, h_);
      lv_obj_set_style_radius(r.box, ui::px(14), 0);
      r.place = centered(r.box, Font::HEADLINE);
      r.cup.make(r.box, std::min(ui::px(32), h_ - ui::px(6)));
      r.name.make(r.box, Font::HEADLINE);
      for (auto &v : r.value) v = centered(r.box, Font::HEADLINE);
    }
    // Few who play leave room for the cup, between the first and the second.
    const int below = y + n * (h_ + gap), left = foot - below;
    if (n >= 2 && left >= MASKS[CUP_GOLD].h + ui::px(12)) {
      const int floor = below + (left + MASKS[CUP_GOLD].h) / 2, mid = room.w / 2;
      cup_.make(parent, CUP_GOLD);
      cup_.at(mid - cup_.w / 2, floor - cup_.h);
      for (int i = 0; i < 2; ++i) {
        pawn_[i].make(parent, PAWN_BODY);
        pawn_[i].at(i ? mid + cup_.w / 2 + ui::px(12) : mid - cup_.w / 2 - ui::px(12) - pawn_[i].w, floor - pawn_[i].h);
      }
    }
    paint();
  }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    g_->touch();
    if (key_[0].hit(p)) return g_->start();
    if (key_[1].hit(p)) return g_->open_setup();
    if (key_[2].hit(p)) return g_->leave_setup();
  }

  void paint() override {
    const Game &s = g_->last.game;
    const auto score = [&](int side) { return points_ ? s.points[side] : g_->wins[s.color[side]]; };
    if (page_) lv_obj_set_style_bg_color(page_, ui::color(theme::PAGE), 0);
    ui::set_text(title_, g_->text("standings"));
    ui::set_color(title_, theme::INK);
    ui::set_text(over_[0], g_->text("points"));
    ui::set_text(over_[1], g_->text("wins"));
    for (auto *o : over_) ui::set_color(o, theme::INK_SOFT);
    show(over_[0], points_);
    static constexpr const char *WORDS[3] = {"rematch", "next_game", "done"};
    for (int i = 0; i < 3; ++i) {
      ui::set_text(key_[i].word, g_->text(WORDS[i]));
      key_[i].color(i == 2);
    }
    for (int i = s.sides; i < MAX_SIDES; ++i) if (row_[i].box) show(row_[i].box, false);  // a new night began
    // The best first; who are level keep their order and share the place.
    int order[MAX_SIDES];
    for (int i = 0; i < s.sides; ++i) order[i] = i;
    const bool low = points_ && g_->last.lowest;
    std::stable_sort(order, order + s.sides, [&](int a, int b) { return low ? score(a) < score(b) : score(a) > score(b); });
    int rank = 0;
    for (int i = 0; i < s.sides; ++i) {
      Row &r = row_[i];
      const int side = order[i];
      if (!i || score(side) != score(order[i - 1])) rank = i + 1;
      const int color = s.color[side];
      lv_obj_set_style_bg_color(r.box, ui::card_color(color_of(color)), 0);
      // The first has the cup, the others their number.
      const int pw = ui::px(48), lh = ui::line_height(Font::HEADLINE);
      show(r.cup.box, rank == 1);
      show(r.place, rank != 1);
      lv_obj_set_pos(r.cup.box, (pw - lv_obj_get_style_width(r.cup.box, LV_PART_MAIN)) / 2, (h_ - lv_obj_get_style_height(r.cup.box, LV_PART_MAIN)) / 2);
      r.cup.color(ui::color(theme::INK));
      ui::set_text(r.place, std::to_string(rank));
      place(r.place, 0, (h_ - lh) / 2, pw, lh);
      const std::string name = g_->name_of(color);
      const int room = w_ - pw - (points_ ? 2 : 1) * num_w();
      const uint32_t icon = g_->icon_of(color);
      const int letters = room - (icon ? ui::line_height(Font::ICON_SMALL) + ui::px(8) : 0);
      const Font f = ui::text_width(name, Font::HEADLINE) <= letters ? Font::HEADLINE : Font::TITLE;
      r.name.set(ui::text_width(name, f) <= letters ? icon : 0, name, f, pw, 0, room, h_, false);
      r.name.color(ui::color(theme::INK));
      const int value[2] = {s.points[side], g_->wins[color]};
      for (int v = 0; v < 2; ++v) {
        show(r.value[v], v || points_);
        const Font big = fit(r.value[v], std::to_string(value[v]), num_w() - ui::px(6), h_, {Font::HEADLINE, Font::TITLE});
        const int vh = ui::line_height(big);
        place(r.value[v], w_ - (2 - v) * num_w(), (h_ - vh) / 2, num_w(), vh);
        ui::set_color(r.value[v], theme::INK);
      }
      if (i < 2 && pawn_[i].w) color_pawn(pawn_[i], s.color[side]);
    }
    if (cup_.w) color_cup(cup_);
  }

 private:
  static int num_w() { return ui::px(76); }
  struct Row {
    int y = 0;
    lv_obj_t *box{}, *place{}, *value[2]{};
    Trophy cup;
    Named name;
  };
  bool points_ = false;
  int x_ = 0, w_ = 0, h_ = 0;
  lv_obj_t *page_{}, *title_{}, *over_[2]{};
  Key key_[3];
  Row row_[MAX_SIDES];
  Picture<4> cup_;
  Picture<3> pawn_[2];
};

GameCard *make_front_card(GameNight *g) { return new FrontCard(g); }
GameCard *make_setup_card(GameNight *g) { return new SetupCard(g); }
GameCard *make_rules_card(GameNight *g) { return new RulesCard(g); }
GameCard *make_timer_card(GameNight *g) { return new TimerCard(g); }
GameCard *make_play_card(GameNight *g) { return new PlayCard(g); }
GameCard *make_scores_card(GameNight *g) { return new ScoresCard(g); }
GameCard *make_standings_card(GameNight *g) { return new StandingsCard(g); }

}  // namespace esphome::game_night
