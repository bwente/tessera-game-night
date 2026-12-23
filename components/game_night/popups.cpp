// What comes over the screen for a moment: the coin, the dice and the winner.
#include "game_night.h"
#include "parts.h"

namespace esphome::game_night {

static constexpr uint32_t HURRY_MS = 10000;
static constexpr int FACES[6] = {4, 6, 8, 10, 12, 20};

// ---- The coin ----

// The coin goes up, turns over and comes down on a ground in its color; the words under it say what it is, and how often
// each side came up tonight.
class CoinPopup : public tessera::Popup {
 public:
  explicit CoinPopup(GameNight *plugin) : g_(plugin) {}

  void open(const tessera::PopupContext &c) override {
    const int gap = ui::px(10), lt = ui::line_height(Font::TITLE), lh = ui::line_height(Font::HEADLINE);
    const int lb = ui::line_height(Font::BODY_LARGE);
    w_ = c.width;
    title_ = ui::label(c.parent, Font::TITLE);
    place(title_, 0, (c.key - lt) / 2, w_ - c.corner, lt);
    ui::set_text(title_, g_->text("coin_tile"));
    rise_ = ui::px(26);
    const int air = ui::px(16);
    size_ = std::min({ui::px(190), w_ - 2 * air, c.height - c.key - 3 * gap - lh - 2 * lb - rise_ - 2 * air});
    int y = c.key + gap;
    stage_ = ui::block(c.parent, theme::CARD);
    place(stage_, 0, y, w_, size_ + rise_ + 2 * air);
    lv_obj_set_style_radius(stage_, ui::px(16), 0);
    middle_ = air + rise_ + size_ / 2;
    y += size_ + rise_ + 2 * air + gap;
    wave_ = ui::block(stage_, theme::CARD);
    place(wave_, (w_ - size_) / 2, middle_ - size_ / 2, size_, size_);
    lv_obj_set_style_radius(wave_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(wave_, LV_OPA_50, 0);
    shadow_ = ui::block(stage_, theme::INK);
    lv_obj_set_style_radius(shadow_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(shadow_, LV_OPA_20, 0);
    for (auto &l : layer_) {
      l = lv_image_create(stage_);
      lv_obj_remove_flag(l, LV_OBJ_FLAG_CLICKABLE);
      lv_obj_set_style_image_recolor_opa(l, LV_OPA_COVER, 0);
    }
    word_ = centered(c.parent, Font::HEADLINE);
    place(word_, 0, y, w_, lh);
    y += lh;
    tally_ = centered(c.parent, Font::BODY_LARGE);
    place(tally_, 0, y, w_, lb);
    y += lb + gap;
    hint_ = centered(c.parent, Font::BODY_LARGE, theme::INK_SOFT);
    place(hint_, 0, y, w_, lb);
    flip_();
  }

  void on_interval(uint32_t) override {
    if (step_ > STEPS + WAVES) return;
    ++step_;
    if (step_ == STEPS) {
      settle_();
      tessera::refresh();
    }
    if (step_ <= STEPS) paint_();
    if (step_ == STEPS) {
      show(wave_, true);
      ui::animate(wave_, tessera::Motion::RIPPLE, 750);
    } else if (step_ == STEPS + WAVES) {
      ui::still(wave_);
      show(wave_, false);
    }
  }
  void on_theme() override { paint_(); }
  void on_tap() override { if (step_ >= STEPS) flip_(); }
  // Closed in the air: it still lands.
  void on_dismiss() override { settle_(); }

 private:
  static constexpr int STEPS = 6, WAVES = 3;  // of 250 ms
  // What each step in the air shows: how far the coin is turned, which side of it, and how high it is.
  struct Pose {
    uint8_t turn;   // of OPEN
    bool other;     // the side it will not land on
    uint8_t up;     // in quarters
  };
  static constexpr float OPEN[3] = {1.0f, 0.55f, 0.10f};
  static constexpr Pose POSES[STEPS + 1] = {{1, true, 1}, {2, true, 3}, {1, false, 4}, {0, false, 4}, {2, true, 3}, {1, false, 1}, {0, false, 0}};

  void flip_() {
    ui::still(wave_);
    show(wave_, false);
    result_ = fair(2);
    settled_ = false;
    step_ = 0;
    g_->sound(Sfx::COIN);
    paint_();
  }
  void settle_() {
    if (settled_) return;
    settled_ = true;
    g_->coin = result_;
    ++g_->flips[result_];
  }
  void paint_() {
    const bool landed = step_ >= STEPS;
    const Pose &pose = POSES[std::min(step_, STEPS)];
    const bool tails = (result_ == 1) != pose.other;
    auto &sheet = coin_[tails][pose.turn];
    if (!sheet.w) draw_coin(sheet, size_, OPEN[pose.turn], tails);
    const int up = rise_ * pose.up / 4, wide = size_ * (12 - pose.up) / 14;
    const lv_color_t metal = ui::color(tails ? theme::MARK_BLUE : theme::MARK_AMBER), white = ui::color(theme::PRIDE_WHITE);
    const lv_color_t colors[COIN_LAYERS] = {metal, white, tails ? lv_color_mix(ui::color(theme::PRIDE_BLACK), metal, 170) : ui::color(theme::PRIDE_BROWN), white};
    for (int i = 0; i < COIN_LAYERS; ++i) {
      lv_image_set_src(layer_[i], &sheet.image[i]);
      place(layer_[i], (w_ - size_) / 2, middle_ - static_cast<int>(size_ * OPEN[pose.turn] / 2) - up, sheet.w, sheet.h);
      lv_obj_set_style_image_recolor(layer_[i], colors[i], 0);
    }
    const int thin = ui::px(12);
    place(shadow_, (w_ - wide) / 2, middle_ + size_ / 2 - thin / 4, wide, thin);
    lv_obj_set_style_bg_color(stage_, ui::card_color(!landed ? CardColor::GRAY : tails ? CardColor::BLUE : CardColor::YELLOW), 0);
    lv_obj_set_style_bg_color(shadow_, ui::color(theme::PRIDE_BLACK), 0);
    lv_obj_set_style_bg_color(wave_, metal, 0);
    ui::set_text(word_, g_->text(!landed ? "flipping" : result_ ? "tails" : "heads"));
    std::string tally;
    for (int i = 0; i < 2; ++i) tally += (i ? ", " : "") + std::string(g_->text(i ? "tails" : "heads")) + " " + std::to_string(g_->flips[i]);
    ui::set_text(tally_, tally);
    ui::set_text(hint_, landed ? g_->text("flip_again") : "");
    ui::set_color(title_, theme::INK);
    ui::set_color(word_, theme::INK);
    ui::set_color(tally_, theme::INK_SOFT);
    ui::set_color(hint_, theme::INK_SOFT);
  }
  GameNight *g_;
  int size_ = 0, w_ = 0, middle_ = 0, rise_ = 0, step_ = 0, result_ = 0;
  bool settled_ = true;
  lv_obj_t *title_{}, *stage_{}, *wave_{}, *shadow_{}, *layer_[COIN_LAYERS]{}, *word_{}, *tally_{}, *hint_{};
  Sheet<COIN_LAYERS> coin_[2][3];  // each side, each turn: drawn when first shown, gone with the popup
};

// ---- The dice ----

// Throw, tap the dice to keep, throw the others again. The throw is the plugin's, so closing this loses nothing: during a
// turn it opens on the same throw, and the scores can count it.
class DicePopup : public tessera::Popup {
 public:
  explicit DicePopup(GameNight *plugin) : g_(plugin) {}

  void open(const tessera::PopupContext &c) override {
    w_ = c.width;
    gap_ = ui::px(8);
    const int lh = ui::line_height(Font::HEADLINE), lb = ui::line_height(Font::BODY);
    head_ = ui::label(c.parent, Font::HEADLINE);
    place(head_, 0, (c.key - lh - lb) / 2, c.width - c.corner, lh);
    sub_ = ui::label(c.parent, Font::BODY, theme::INK_SOFT);
    place(sub_, 0, (c.key - lh - lb) / 2 + lh, c.width - c.corner, lb);
    // The game's timer runs on under the dice, so its time shows here too, left of the close key.
    time_ = ui::label(c.parent, Font::HEADLINE);
    time_right_ = c.width - c.corner, time_y_ = (c.key - lh) / 2;
    const int kw = (w_ - 5 * gap_) / 6, kh = std::max(ui::mm(7), ui::px(48));
    y_ = c.key + gap_;
    room_ = std::min(ui::px(104), c.height - y_ - 3 * kh - 4 * gap_);
    for (auto &d : die_) d.make(c.parent);
    int y = y_ + room_ + gap_ + ui::px(2);
    for (int i = 0; i < 6; ++i) {
      faces_[i].make(c.parent); faces_[i].raised = true;
      faces_[i].at(i * (kw + gap_), y, kw, kh);
      ui::set_text(faces_[i].word, "d" + std::to_string(FACES[i]));
      count_[i].make(c.parent); count_[i].raised = true;
      count_[i].at(i * (kw + gap_), y + kh + gap_, kw, kh);
      ui::set_text(count_[i].word, std::to_string(i + 1));
    }
    y += 2 * (kh + gap_);
    for (auto &k : act_) { k.make(c.parent); k.raised = true; }
    act_[0].at(0, y, 2 * kw + gap_, kh);
    act_[1].at(2 * (kw + gap_), y, w_ - 2 * (kw + gap_), kh);
    ui::set_text(act_[0].word, g_->text("new_turn"));
    if (g_->dice.kept() || (g_->dice.rolls && g_->game.phase != Phase::NONE)) {
      step_ = STEPS;
      paint_();
    } else {
      fresh_();
    }
  }

  void on_interval(uint32_t) override {
    paint_time_();
    if (step_ >= STEPS) return;
    ++step_;
    paint_();
    if (step_ == STEPS) tessera::refresh();
  }
  void on_theme() override { paint_(); }
  // The game's screen under it says what was thrown.
  void on_dismiss() override {
    g_->touch();
    if (g_->card) g_->card->paint();
    tessera::refresh();
  }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    Dice &d = g_->dice;
    g_->touch();
    for (int i = 0; i < 6; ++i) {
      if (faces_[i].hit(p)) { d.faces = FACES[i]; return fresh_(); }
      if (count_[i].hit(p)) { d.count = i + 1; return fresh_(); }
    }
    if (step_ < STEPS) return;  // still rolling
    if (act_[0].hit(p)) return fresh_();
    if (act_[1].hit(p)) {
      if (d.kept() < d.count) roll_();
      return;
    }
    if (d.count < 2) return;  // one die has no others to throw
    for (int i = 0; i < d.count; ++i)
      if (p.y >= y_ && p.y < y_ + room_ && p.x >= x_[i] - 2 * Die::RING && p.x < x_[i] + size_ + 2 * Die::RING) {
        d.keep[i] = !d.keep[i];
        return paint_();
      }
  }

 private:
  static constexpr int STEPS = 3;  // of 250 ms
  void fresh_() {
    g_->dice.loosen();
    roll_();
  }
  void roll_() {
    // The throw is settled here; what shows while it rolls is only for the eye.
    Dice &d = g_->dice;
    for (int i = 0; i < d.count; ++i)
      if (!d.keep[i]) d.value[i] = 1 + fair(d.faces);
    d.rolled = true;
    ++d.rolls;
    step_ = 0;
    g_->sound(Sfx::DICE);
    paint_();
  }
  void paint_time_() {
    show(time_, g_->ticking());
    if (!g_->ticking()) return;
    const uint32_t left = g_->left();
    const std::string words = left ? clock_text(left) : std::string(g_->text("times_up"));
    const int w = ui::text_width(words, Font::HEADLINE) + 2;
    ui::set_text(time_, words);
    ui::set_tone(time_, left <= HURRY_MS ? tessera::Tone::ALERT : tessera::Tone::NORMAL, theme::INK);
    place(time_, time_right_ - w, time_y_, w, ui::line_height(Font::HEADLINE));
  }
  void paint_() {
    paint_time_();
    const Dice &d = g_->dice;
    const bool landed = step_ >= STEPS;
    // The fewer dice, the larger.
    // Between two dice there is room for both their rings, and at the ends for one.
    const int edge = 2 * Die::RING, between = 2 * edge;
    size_ = std::min(room_ - 2 * edge, (w_ - 2 * edge - (d.count - 1) * between) / d.count);
    int x = (w_ - d.count * size_ - (d.count - 1) * between) / 2;
    for (int i = 0; i < MAX_DICE; ++i) {
      show(die_[i].box, i < d.count);
      if (i >= d.count) continue;
      die_[i].resize(size_);
      die_[i].at(x_[i] = x, y_ + (room_ - size_) / 2);
      x += size_ + between;
      die_[i].set(d.faces, landed || d.keep[i] ? d.value[i] : 1 + fair(d.faces));
      die_[i].color(d.keep[i]);
    }
    const int kept = d.kept();
    ui::set_text(head_, landed ? tessera::format(g_->text(d.count > 1 ? "total" : "rolled"), d.total()) : g_->text("rolling"));
    std::string sub = tessera::format(g_->text("throw"), d.rolls);
    if (d.count > 1) sub += ", " + (kept ? tessera::format(g_->text("kept"), kept) : std::string(g_->text("tap_keep")));
    ui::set_text(sub_, sub);
    ui::set_color(head_, theme::INK);
    ui::set_color(sub_, theme::INK_SOFT);
    for (int i = 0; i < 6; ++i) {
      faces_[i].color(FACES[i] == d.faces);
      count_[i].color(i + 1 == d.count);
    }
    ui::set_text(act_[1].word, kept ? tessera::format(g_->text("reroll"), d.count - kept) : std::string(g_->text("roll")));
    act_[0].color(false);
    act_[1].color(kept < d.count);
    if (kept == d.count) {
      ui::set_text(act_[1].word, g_->text("all_kept"));
      ui::set_color(act_[1].word, theme::INK_SOFT);
    }
  }
  GameNight *g_;
  int w_ = 0, gap_ = 0, size_ = 0, room_ = 0, y_ = 0, step_ = 0, time_right_ = 0, time_y_ = 0, x_[MAX_DICE]{};
  lv_obj_t *head_{}, *sub_{}, *time_{};
  Die die_[MAX_DICE];
  Key faces_[6], count_[MAX_DICE], act_[2];
};

// ---- The winner ----

class WinnerPopup : public tessera::Popup {
 public:
  explicit WinnerPopup(GameNight *plugin) : g_(plugin) {}

  void open(const tessera::PopupContext &c) override {
    const Game &s = g_->game;
    const int gap = ui::px(10), lh = ui::line_height(Font::HEADLINE), lb = ui::line_height(Font::BODY_LARGE);
    const int kh = std::max(ui::mm(8), ui::px(54));
    // The confetti falls in the upper part, from the top of the card to the foot of the trophy.
    stage_h_ = std::min(ui::px(190), c.height - lh - lb - kh - 4 * gap);
    w_ = c.width;
    stage_ = ui::block(c.parent, theme::CARD);
    place(stage_, 0, 0, w_, stage_h_);
    lv_obj_set_style_radius(stage_, ui::px(16), 0);
    static constexpr theme::Role MARKS[4] = {theme::MARK_AMBER, theme::MARK_BLUE, theme::MARK_PURPLE, theme::MARK_GREEN};
    for (int i = 0; i < BITS; ++i) {
      Bit &b = bit_[i];
      const int d = ui::px(11 + i % 3 * 3);
      b.part = ui::block(stage_, MARKS[i % 4]);
      lv_obj_set_style_radius(b.part, i % 2 ? LV_RADIUS_CIRCLE : 2, 0);
      // One column each, so they spread over the width; they start above the edge at heights of their own.
      b.x = (2 * i + 1) * w_ / (2 * BITS) - d / 2 + fair(9) - 4;
      b.y = -d - fair(stage_h_ * 2 / 3);
      b.fall = stage_h_ / 9 + fair(std::max(2, stage_h_ / 12));
      place(b.part, b.x, b.y, d, d);
      if (s.winner < 0) show(b.part, false);
      else ui::animate(b.part, tessera::Motion::PULSE, 500 + 60 * (i % 5), 70 * i);
    }
    const int foot = stage_h_ - (stage_h_ - MASKS[TROPHY_GOLD].h) / 2;
    if (s.winner >= 0) {
      // The cup, with the winner's pawn and the dice beside it.
      cup_.make(stage_, TROPHY_GOLD);
      cup_.at((w_ - cup_.w) / 2, foot - cup_.h);
      pawn_[0].make(stage_, PAWN_BODY);
      pawn_[0].at((w_ - cup_.w) / 2 - ui::px(18) - pawn_[0].w, foot - pawn_[0].h);
      die_.make(stage_, DIE_BODY);
      die_.at((w_ + cup_.w) / 2 + ui::px(12), foot - die_.h);
    } else {
      // A tie: the pawns of all who share it.
      int many = 0;
      for (int i = 0; i < s.sides; ++i) many += g_->score(i) == g_->best();
      const int step = ui::px(62);
      int x = (w_ - (many - 1) * step - MASKS[PAWN_BODY].w) / 2;
      for (int i = 0; i < s.sides; ++i)
        if (g_->score(i) == g_->best()) {
          pawn_[i].make(stage_, PAWN_BODY);
          pawn_[i].at(x, (stage_h_ - pawn_[i].h) / 2);
          x += step;
        }
    }
    int y = stage_h_ + gap;
    head_.make(c.parent, Font::HEADLINE);
    head_y_ = y;
    y += lh;
    sub_ = centered(c.parent, Font::BODY_LARGE, theme::INK_SOFT);
    place(sub_, 0, y, w_, lb);
    y += lb + gap + ui::px(4);
    for (auto &k : key_) { k.make(c.parent); k.raised = true; }
    lay_keys(key_, 0, y, w_, kh, gap);
    paint_();
  }

  void on_interval(uint32_t) override {
    if (step_ >= STEPS || g_->game.winner < 0) return;
    ++step_;
    for (auto &b : bit_) {
      b.y += b.fall;
      lv_obj_set_y(b.part, b.y);
      if (step_ == STEPS || b.y > stage_h_) {
        ui::still(b.part);
        // What reached the ground is gone, so nothing lies over the words when it is over.
        show(b.part, false);
      }
    }
  }
  void on_theme() override { paint_(); }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    GameNight *g = g_;
    if (key_[0].hit(p)) {
      tessera::close_popup(g);
      g->start();
    } else if (key_[1].hit(p)) {
      tessera::close_popup(g);
      g->undo_win();
    } else if (key_[2].hit(p)) {
      tessera::close_popup(g);
      g->show_standings();
    }
  }
  void on_dismiss() override { g_->show_standings(); }

 private:
  static constexpr int BITS = 16, STEPS = 16;  // of 250 ms
  struct Bit {
    lv_obj_t *part{};
    int x = 0, y = 0, fall = 0;
  };

  void paint_() {
    const Game &s = g_->game;
    const bool tie = s.winner < 0;
    lv_obj_set_style_bg_color(stage_, ui::card_color(tie ? CardColor::GRAY : g_->side_color(s.winner)), 0);
    if (!tie) {
      color_cup(cup_);
      color_die(die_);
      color_pawn(pawn_[0], s.color[s.winner]);
    } else {
      for (int i = 0; i < s.sides; ++i)
        if (pawn_[i].w) color_pawn(pawn_[i], s.color[i]);
    }
    const std::string head = tie ? std::string(g_->text("tie")) : g_->say("wins_it", g_->side_name(s.winner));
    head_.set(tie ? 0 : g_->side_icon(s.winner), head, Font::HEADLINE, 0, head_y_, w_, ui::line_height(Font::HEADLINE));
    head_.color(ui::color(theme::INK));
    const std::string score = g_->setup_.score == Score::WINS
                                  ? tessera::format(g_->text("wins_tonight"), tie ? 0 : g_->score(s.winner))
                                  : tessera::format(g_->text("n_points"), g_->best());
    ui::set_text(sub_, score + ", " + tessera::format(g_->text("minutes"), s.played_ms / 60000));
    ui::set_color(sub_, theme::INK_SOFT);
    static constexpr const char *WORDS[3] = {"rematch", "undo", "done"};
    for (int i = 0; i < 3; ++i) {
      ui::set_text(key_[i].word, g_->text(WORDS[i]));
      key_[i].color(i == 0);
    }
  }
  GameNight *g_;
  int w_ = 0, stage_h_ = 0, head_y_ = 0, step_ = 0;
  lv_obj_t *stage_{}, *sub_{};
  Bit bit_[BITS];
  Picture<4> cup_;
  Picture<3> die_, pawn_[MAX_SIDES];
  Named head_;
  Key key_[3];
};

tessera::Popup *make_coin_popup(GameNight *g) { return new CoinPopup(g); }
tessera::Popup *make_dice_popup(GameNight *g) { return new DicePopup(g); }
tessera::Popup *make_winner_popup(GameNight *g) { return new WinnerPopup(g); }

}  // namespace esphome::game_night
