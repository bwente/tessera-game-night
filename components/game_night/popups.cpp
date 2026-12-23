// What comes over the screen for a moment: the coin, the dice and the winner.
#include "game_night.h"
#include "parts.h"

namespace esphome::game_night {

static constexpr uint32_t HURRY_MS = 10000;
static constexpr int FACES[6] = {4, 6, 8, 10, 12, 20};

// ---- The coin ----

class CoinPopup : public tessera::Popup {
 public:
  explicit CoinPopup(GameNight *plugin) : g_(plugin) {}

  void open(const tessera::PopupContext &c) override {
    const int gap = ui::px(14), lt = ui::line_height(Font::TITLE), lb = ui::line_height(Font::BODY_LARGE);
    title_ = ui::label(c.parent, Font::TITLE);
    place(title_, 0, (c.key - lt) / 2, c.width - c.corner, lt);
    ui::set_text(title_, g_->text("coin_tile"));
    size_ = std::min(c.width * 2 / 3, c.height - c.key - 2 * gap - lb);
    y_ = c.key + gap;
    w_ = c.width;
    // The coin turns inside this block, which keeps the popup's height while the coin is thin.
    stage_ = ui::block(c.parent, theme::CARD);
    place(stage_, 0, y_, c.width, size_);
    lv_obj_set_style_bg_opa(stage_, LV_OPA_TRANSP, 0);
    coin_ = ui::block(stage_, theme::CARD);
    face_ = centered(stage_, Font::HEADLINE);
    const int lh = ui::line_height(Font::HEADLINE);
    place(face_, 0, (size_ - lh) / 2, c.width, lh);
    hint_ = centered(c.parent, Font::BODY_LARGE, theme::INK_SOFT);
    place(hint_, 0, y_ + size_ + gap, c.width, lb);
    flip_();
  }

  void on_interval(uint32_t) override {
    if (step_ >= STEPS) return;
    ++step_;
    if (step_ == STEPS) {
      g_->coin = result_;
      tessera::refresh();
    }
    paint_();
  }
  void on_theme() override { paint_(); }
  void on_tap() override { if (step_ >= STEPS) flip_(); }
  // Closed in the air: it still lands.
  void on_dismiss() override { g_->coin = result_; }

 private:
  static constexpr int STEPS = 6;  // of 250 ms
  void flip_() {
    result_ = fair(2);
    step_ = 0;
    g_->sound(Sfx::COIN);
    paint_();
  }
  void paint_() {
    const bool landed = step_ >= STEPS, edge = !landed && step_ % 2 == 1;
    const int shown = landed ? result_ : (step_ / 2) % 2;
    const int width = edge ? size_ / 6 : size_;
    place(coin_, (w_ - width) / 2, 0, width, size_);
    lv_obj_set_style_radius(coin_, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(coin_, ui::card_color(shown ? CardColor::BLUE : CardColor::YELLOW), 0);
    ui::set_text(face_, landed ? g_->text(result_ ? "tails" : "heads") : "");
    ui::set_text(hint_, g_->text(landed ? "flip_again" : "flipping"));
    ui::set_color(title_, theme::INK);
    ui::set_color(face_, theme::INK);
    ui::set_color(hint_, theme::INK_SOFT);
  }
  GameNight *g_;
  int size_ = 0, w_ = 0, y_ = 0, step_ = 0, result_ = 0;
  lv_obj_t *title_{}, *stage_{}, *coin_{}, *face_{}, *hint_{};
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
      lv_obj_set_pos(die_[i].box, x_[i] = x, y_ + (room_ - size_) / 2);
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
