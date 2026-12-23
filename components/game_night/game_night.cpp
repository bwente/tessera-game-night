#include "game_night.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "parts.h"

namespace esphome::game_night {

static const char *const TAG = "game_night";

// What Home Assistant hears, the same in every language and whatever a side is called, so an automation keeps working.
static constexpr const char *COLOR_NAME[COLORS] = {"Amber", "Blue", "Mint", "Rose", "Violet", "White"};
static constexpr const char *COLOR_KEY[COLORS] = {"amber", "blue", "mint", "rose", "violet", "white"};
static constexpr CardColor COLOR[COLORS] = {CardColor::YELLOW, CardColor::BLUE, CardColor::MINT,
                                            CardColor::PINK, CardColor::PURPLE, CardColor::GRAY};
static constexpr uint32_t IDLE_MS = 30 * 60 * 1000, WAKE_EVERY_MS = 10000, TICKS = 5;

// The icons a side can have, all of Tessera's set. The words are the choices of the manifest.
static constexpr struct { const char *id; uint32_t code; } ICONS[] = {
    {"star", 0xF04CE}, {"water", 0xF058C}, {"leaf", 0xF032A}, {"heart", 0xF02D1}, {"moon", 0xF0594},
    {"snowflake", 0xF0717}, {"sun", 0xF0599}, {"bolt", 0xF0241}, {"fire", 0xF0238}, {"flower", 0xF024A},
    {"tree", 0xF0531}, {"dog", 0xF0A43}, {"cat", 0xF011B}, {"rocket", 0xF14DE}, {"music", 0xF075A}};
static constexpr const char *DEFAULT_ICON[COLORS] = {"star", "water", "leaf", "heart", "moon", "snowflake"};

int fair(uint32_t n) {
  // Straight from the chip's own random numbers, which it makes from the noise of its radio: nothing that a formula could
  // foretell. The top of the range that does not divide evenly is thrown again.
  const uint32_t limit = UINT32_MAX - UINT32_MAX % n;
  uint32_t r;
  do random_bytes(reinterpret_cast<uint8_t *>(&r), sizeof(r)); while (r >= limit);
  return static_cast<int>(r % n);
}

CardColor color_of(int color) { return COLOR[color]; }

// ---- The tiles ----

// The Game Night tile over the whole page: the game plays in it, and nothing opens over the page but the dice and the
// winner. On the home page Back to Home has nothing to close, so the game stays however long a turn takes.
class PageTile : public tessera::Tile, public Host {
 public:
  PageTile(GameNight *plugin, const tessera::TileContext &c) : g_(plugin), parent_(c.parent), w_(c.width), h_(c.height), tile_(c.tile) {}
  ~PageTile() override {
    if (g_->host == this) g_->host = nullptr;
  }
  void create(const tessera::TileContext &) override { follow_(); }

  void show(const char *screen) override {
    // The card shown now may be the one whose call this is: it goes in the tile's next call.
    dead_ = std::move(card_);
    if (room_) lv_obj_delete(room_);
    room_ = ui::block(parent_, theme::CARD);
    lv_obj_set_style_bg_opa(room_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(room_, 0, 0);
    place(room_, 0, 0, w_, h_);
    playing_ = !strcmp(screen, "play") || !strcmp(screen, "scores");
    colored_ = !strcmp(screen, "play");
    auto make = !strcmp(screen, "setup")    ? make_setup_card
                : !strcmp(screen, "rules")  ? make_rules_card
                : !strcmp(screen, "timer")  ? make_timer_card
                : !strcmp(screen, "play")   ? make_play_card
                : !strcmp(screen, "scores") ? make_scores_card
                : !strcmp(screen, "standings") ? make_standings_card
                                               : make_front_card;
    card_.reset(make(g_));
    card_->open({room_, w_, h_, "", tile_});
  }

  void on_tick(uint32_t) override {
    dead_.reset();
    if (seen_ != g_->changes) follow_();
    else if (g_->card != card_.get()) card_->second();  // another screen of the game gets its seconds from the plugin
    color_();
  }
  void on_theme() override {
    card_->on_theme();
    color_();
  }
  bool tap_repeats() override { return card_->tap_repeats(); }
  void on_tap() override {
    dead_.reset();
    if (seen_ != g_->changes) follow_();
    g_->host = this;
    g_->card = card_.get();
    card_->on_tap();
    seen_ = g_->changes;
    color_();
  }

 private:
  // The game may have gone on elsewhere: on a card from a smaller tile, under a popup, or from the settings.
  void follow_() {
    Host *host = g_->host;
    GameCard *card = g_->card;
    const bool mine = host == this;
    seen_ = g_->changes;
    const bool game = g_->game.phase != Phase::NONE;
    if (card_ && game == playing_) return card_->paint();
    if (card_ && !game && !playing_) return;
    g_->host = this;
    show(game ? "play" : "front");
    if (!mine) g_->host = host, g_->card = card;
  }
  void color_() {
    const Game &s = g_->game;
    ui::set_card_color(!colored_ || !s.sides || s.phase == Phase::NONE || g_->picking() ? CardColor::NONE
                       : g_->shared() ? CardColor::INSTRUMENT : g_->side_color(s.side));
  }
  GameNight *g_;
  lv_obj_t *parent_, *room_{};
  int w_, h_, tile_;
  bool playing_ = false, colored_ = false;
  uint32_t seen_ = 0;
  std::unique_ptr<GameCard> card_, dead_;
};

enum class Kind : uint8_t { GAME, COIN, DICE };

class WordTile : public tessera::Tile {
 public:
  WordTile(GameNight *plugin, Kind kind) : g_(plugin), kind_(kind) {}

  void create(const tessera::TileContext &c) override {
    w_ = c.width, h_ = c.height, tile_ = c.tile;
    if (kind_ == Kind::GAME) read_(c.options);
    if (kind_ == Kind::GAME && c.full) {
      page_.reset(new PageTile(g_, c));
      return page_->create(c);
    }
    box_ = ui::block(c.parent, theme::CARD);
    lv_obj_set_style_bg_opa(box_, LV_OPA_TRANSP, 0);
    lv_obj_set_style_radius(box_, 0, 0);
    big_ = centered(c.parent, Font::HEADLINE);
    small_ = centered(c.parent, Font::BODY, theme::SLATE);
  }

  void on_tick(uint32_t epoch) override {
    if (page_) return page_->on_tick(epoch);
    std::string big, small;
    const Game &s = g_->game;
    const Dice &d = g_->dice;
    if (kind_ == Kind::COIN) {
      big = g_->text(g_->coin < 0 ? "coin_tile" : g_->coin ? "tails" : "heads");
      small = g_->text(g_->coin < 0 ? "tap_flip" : "coin_tile");
    } else if (kind_ == Kind::DICE) {
      big = d.rolled ? std::to_string(d.total()) : g_->text("dice_tile");
      small = d.rolled ? std::to_string(d.count) + "d" + std::to_string(d.faces) : g_->text("tap_roll");
    } else if (s.phase == Phase::NONE) {
      big = g_->text("game_tile");
      small = g_->text(g_->last.game.sides ? "tap_scores" : "tap_start");
      ui::set_card_color(CardColor::NONE);
    } else {
      // Without a timer no clock shows anywhere while people play: whose turn it is takes its place.
      const bool timed = g_->timed();
      big = timed ? clock_text(g_->left()) : g_->side_name(s.side);
      small = s.phase == Phase::PAUSED ? std::string(g_->text("paused"))
              : !timed ? (g_->setup_.rounds ? g_->round_text() : g_->title())
              : g_->shared() ? g_->title() : g_->say("turn", g_->side_name(s.side));
      ui::set_card_color(g_->shared() ? CardColor::NONE : g_->side_color(s.side));
    }
    // The picture stands over the words where there is height for it, and else left of them. Words that need the whole
    // width have it.
    const int sh = ui::line_height(Font::BODY), gap = ui::px(8), words = ui::line_height(Font::HEADLINE) + sh;
    const bool over = h_ >= MASKS[CUP_GOLD].h + gap + words, large = over || w_ >= ui::px(340);
    draw_(large && h_ >= MASKS[PAWN_BODY].h, over ? w_ : large ? w_ / 2 : ui::px(80), over ? h_ - gap - words : h_);
    const int side = over ? 0 : art_w_ + 2 * gap;
    const bool room = over || std::max(ui::text_width(small, Font::BODY), ui::text_width(big, Font::BODY)) <= w_ - side;
    show(box_, room);
    const int x = room ? side : 0, w = w_ - x, above = over ? art_h_ + gap : 0;
    const Font f = fit(big_, big, w, h_ - sh - above, {Font::DIGITS, Font::VALUE, Font::HEADLINE, Font::TITLE, Font::BODY});
    ui::set_text(small_, small);
    const int bh = ui::line_height(f), top = std::max(0, (h_ - above - bh - sh) / 2);
    lv_obj_set_pos(box_, over ? (w_ - art_w_) / 2 : gap, over ? top : (h_ - art_h_) / 2);
    lv_obj_set_width(big_, w);
    lv_obj_set_width(small_, w);
    lv_obj_set_pos(big_, x, top + above);
    lv_obj_set_pos(small_, x, top + above + bh);
  }

  void on_theme() override {
    if (page_) return page_->on_theme();
    drawn_.clear();  // drawn again in the next tick
    ui::set_color(big_, theme::INK);
    ui::set_color(small_, theme::SLATE);
  }

  bool tap_repeats() override { return page_ && page_->tap_repeats(); }

  void on_tap() override {
    if (page_) return page_->on_tap();
    if (kind_ == Kind::COIN) g_->show_coin();
    else if (kind_ == Kind::DICE) g_->show_dice();
    else g_->open_from_tile(tile_);
  }

 private:
  // The names and icons of the six colors, for the whole plugin: the game shows them on its own screens.
  void read_(JsonObjectConst options) {
    for (int i = 0; i < COLORS; ++i) {
      char key[16];
      snprintf(key, sizeof(key), "%s_name", COLOR_KEY[i]);
      Side &side = g_->side_[i];
      side.name = options[key] | "";
      snprintf(key, sizeof(key), "%s_icon", COLOR_KEY[i]);
      const std::string icon = options[key] | DEFAULT_ICON[i];
      side.used = icon != "off";
      side.icon = 0;
      for (const auto &known : ICONS)
        if (icon == known.id) side.icon = known.code;
    }
  }
  // The picture in box_, made again only when it shows something else.
  void draw_(bool large, int w, int h) {
    const Game &s = g_->game;
    const Dice &d = g_->dice;
    const bool playing = s.phase != Phase::NONE, turn = playing && !g_->shared();
    std::string key = large ? "L" : "S";
    if (kind_ == Kind::COIN) key += std::to_string(g_->coin);
    else if (kind_ == Kind::GAME) key += turn ? std::to_string(s.color[s.side]) : "-";
    else if (d.rolled) {
      key += std::to_string(d.faces);
      for (int i = 0; i < d.count; ++i) key += "," + std::to_string(d.value[i]);
    }
    if (key == drawn_) return;
    drawn_ = key;
    lv_obj_clean(box_);
    art_w_ = art_h_ = 0;
    const int apart = ui::px(8);
    if (kind_ == Kind::DICE && d.rolled) {
      // The dice as they lie, as large as they fit.
      int cols = 1, size = 0;
      for (int c = 1; c <= d.count; ++c) {
        const int rows = (d.count + c - 1) / c;
        const int fits = std::min({(w - (c - 1) * apart) / c, (h - (rows - 1) * apart) / rows, ui::px(84)});
        if (fits > size) size = fits, cols = c;
      }
      for (int i = 0; i < d.count; ++i) {
        Die &die = die_[i];
        die.make(box_);
        die.resize(size);
        die.set(d.faces, d.value[i]);
        die.color(false);
        die.at(i % cols * (size + apart), i / cols * (size + apart));
      }
      const int rows = (d.count + cols - 1) / cols;
      art_w_ = cols * (size + apart) - apart, art_h_ = rows * (size + apart) - apart;
    } else if (kind_ == Kind::DICE) {
      Picture<3> die, three;
      die.make(box_, large ? DIE_BODY : MINI_DIE_BODY);
      color_die(die);
      add_(die, apart);
      if (large) {
        three.make(box_, DIE_THREE_BODY);
        color_die(three);
        add_(three, apart);
      }
    } else if (kind_ == Kind::COIN) {
      Picture<3> coin;
      const bool tails = g_->coin == 1;
      coin.make(box_, large ? (tails ? TAILS_BODY : COIN_BODY) : tails ? MINI_TAILS_BODY : MINI_COIN_BODY);
      color_coin(coin, tails);
      add_(coin, apart);
    } else if (turn) {
      Picture<3> pawn;
      pawn.make(box_, large ? PAWN_BODY : MINI_PAWN_BODY);
      color_pawn(pawn, s.color[s.side]);
      add_(pawn, apart);
    } else {
      Picture<4> cup;
      Picture<3> pawn[2];
      cup.make(box_, large ? CUP_GOLD : MINI_CUP_GOLD);
      color_cup(cup);
      if (large) {
        for (int i = 0; i < 2; ++i) {
          pawn[i].make(box_, PAWN_BODY);
          color_pawn(pawn[i], i + 1);
        }
        add_(pawn[0], apart);
        add_(cup, apart);
        add_(pawn[1], apart);
        for (auto &p : pawn) for (auto *o : p.layer) lv_obj_set_y(o, art_h_ - p.h);  // on one floor
      } else {
        add_(cup, apart);
      }
    }
    lv_obj_set_size(box_, art_w_, art_h_);
  }
  // One more picture, right of the ones before.
  template<int N> void add_(Picture<N> &picture, int apart) {
    const int x = art_w_ ? art_w_ + apart : 0;
    picture.at(x, 0);
    art_w_ = x + picture.w;
    art_h_ = std::max(art_h_, picture.h);
  }
  GameNight *g_;
  Kind kind_;
  int w_ = 0, h_ = 0, tile_ = -1;
  std::unique_ptr<tessera::Tile> page_;  // over the whole page
  lv_obj_t *box_{}, *big_{}, *small_{};
  Die die_[MAX_DICE];
  std::string drawn_;
  int art_w_ = 0, art_h_ = 0;
};

// ---- The plugin ----

void GameNight::setup() {
  kept_ = global_preferences->make_preference<Setup>(fnv1_hash("game_night.setup.2"));
  Setup kept;
  if (kept_.load(&kept) && kept.timer <= Timer::NONE && kept.score <= Score::NONE && kept.teams < 2 &&
      kept.per_tap < 4 && kept.from <= MAX_POINTS && kept.rounds <= MAX_ROUNDS) {
    for (auto &s : kept.seconds) s = std::clamp<uint16_t>(s, 5, 5400);
    setup_ = kept;
  }
  add_tile("game", [this]() { return new WordTile(this, Kind::GAME); });
  add_tile("coin", [this]() { return new WordTile(this, Kind::COIN); });
  add_tile("dice", [this]() { return new WordTile(this, Kind::DICE); });
  add_card("setup", [this]() { return make_setup_card(this); });
  add_card("rules", [this]() { return make_rules_card(this); });
  add_card("timer", [this]() { return make_timer_card(this); });
  add_card("play", [this]() { return make_play_card(this); });
  add_card("scores", [this]() { return make_scores_card(this); });
  add_card("standings", [this]() { return make_standings_card(this); });
  // Someone put these in a top bar, so they show without a game too: an empty bar looks broken.
  add_bar_item("number", [this]() {
    tessera::BarItem item;
    item.shown = true;
    item.icon = 0xF0297;  // gamepad-variant
    item.text = number ? title() : std::string(text("no_game"));  // short: a bar without room drops it
    return item;
  });
  add_bar_item("time", [this]() {
    tessera::BarItem item;
    item.shown = game.phase == Phase::NONE || timed();  // no clock at all while a game without a timer is on
    item.icon = 0xF051B;  // timer-outline
    item.text = tessera::format(text("minutes"), game.played_ms / 60000);
    return item;
  });
}

bool GameNight::settings(tessera::SettingsPage &page) {
  page.icon = "\U000F0297";
  page.toggle(text("keep_on"), [this] { return keep_on_->state; },
              [this](bool on) { on ? keep_on_->turn_on() : keep_on_->turn_off(); });
  page.toggle(text("show_icons"), [this] { return icons_->state; },
              [this](bool on) { on ? icons_->turn_on() : icons_->turn_off(); });
  page.toggle(text("full_screen"), [this] { return full_->state; },
              [this](bool on) { on ? full_->turn_on() : full_->turn_off(); });
#ifdef USE_GAME_NIGHT_SOUND
  page.toggle(text("sounds"), [this] { return sound_on_->state; },
              [this](bool on) { on ? sound_on_->turn_on() : sound_on_->turn_off(); });
#endif
  page.action(text("new_night"), "\U000F0594", [this] { new_night(); }, nullptr);
  return true;
}

CardColor GameNight::side_color(int side) const { return COLOR[game.color[side]]; }
std::string GameNight::name_of(int color) const {
  return side_[color].name.empty() ? std::string(text(COLOR_KEY[color])) : roomy::plain(side_[color].name);
}
uint32_t GameNight::icon_of(int color) const { return icons_->state ? side_[color].icon : 0; }
std::string GameNight::title() const { return tessera::format(text("game_title"), number); }

std::string GameNight::say(const char *key, const std::string &name) const {
  std::string words = text(key);
  if (!name.empty() && (name.back() == 's' || name.back() == 'S')) {
    const size_t at = words.find("}'s");
    if (at != std::string::npos) words.erase(at + 2, 1);
  }
  return tessera::fill(words.c_str(), "name", name);
}

int GameNight::score(int side) const { return setup_.score == Score::WINS ? wins[game.color[side]] : game.points[side]; }
int GameNight::best() const {
  const bool low = setup_.score == Score::POINTS && setup_.lowest;
  int top = score(0);
  for (int i = 1; i < game.sides; ++i) top = low ? std::min(top, score(i)) : std::max(top, score(i));
  return top;
}
bool GameNight::leads(int side) const {
  bool level = true;
  for (int i = 1; i < game.sides; ++i) level &= score(i) == score(0);
  return !level && score(side) == best();
}

std::string GameNight::round_text() const {
  if (!setup_.rounds) return tessera::format(text("round"), game.round);
  return tessera::fill(tessera::format(text("round_of"), game.round).c_str(), "total", std::to_string(setup_.rounds));
}

// ---- Time ----

void GameNight::sound(Sfx which) {
#ifdef USE_GAME_NIGHT_SOUND
  if (sound_on_->state) player_.play(sound_[static_cast<int>(which)]);
#endif
}

void GameNight::touch() {
  touched_ms_ = millis();
  ++changes;
}

// Every 250 ms. The time is counted here and not in a card, so it goes on under a popup and with the card closed.
void GameNight::on_interval(uint32_t now_ms) {
  const uint32_t passed = last_ms_ ? now_ms - last_ms_ : 0;
  last_ms_ = now_ms;
  // Nobody touched the game for half an hour: it waits, paused, and Home Assistant hears that it stopped.
  const bool idle = now_ms - touched_ms_ >= IDLE_MS;
  if (idle && game.phase == Phase::RUNNING) {
    game.phase = Phase::PAUSED;
    ++changes;
    if (card) card->paint();
  }
  tell_();
  if (picking() && --wait_ <= 0) {
    if (++hop_ == HOPS) {
      land();
    } else {
      wait_ = hop_ < 6 ? 1 : hop_ < 9 ? 2 : 3;
      if (card) card->hop();
    }
    sound(Sfx::TICK);
  }
  if (game.phase == Phase::NONE || idle) return;
  if (game.phase == Phase::RUNNING) {
    game.played_ms += passed;  // for the winner's screen
    if (timed()) {
      const uint32_t before = (left() + 999) / 1000;
      left() -= std::min(left(), passed);
      const uint32_t shown = (left() + 999) / 1000;
      if (shown != before) {
        if (card) card->second();
        if (shown == 0) sound(Sfx::TIMES_UP);
        else if (shown <= TICKS) sound(Sfx::TICK);
      }
    }
  } else if (!card) {
    return;  // ready or paused, and not on the glass: the screen may sleep
  }
  if (keep_on_->state && now_ms - woke_ms_ >= WAKE_EVERY_MS) {
    woke_ms_ = now_ms;
    tessera::wake(this);  // a lit screen only starts its standby time again
  }
}

void GameNight::tell_() {
  const char *status = "off";
  if (game.phase == Phase::READY) status = "ready";
  else if (game.phase == Phase::PAUSED) status = "paused";
  else if (game.phase == Phase::FINISHED) status = "finished";
  else if (game.phase == Phase::RUNNING) status = time_up() ? "times_up" : "playing";
  const bool on = game.phase != Phase::NONE && millis() - touched_ms_ < IDLE_MS;
  const char *turn = "none";
  if (game.phase == Phase::FINISHED) turn = game.winner >= 0 ? COLOR_NAME[game.color[game.winner]] : "none";
  else if (game.phase != Phase::NONE) turn = shared() ? "everyone" : COLOR_NAME[game.color[game.side]];
  // Running goes first, so an automation has set the room before it hears whose turn it is.
  if (told_running_ != static_cast<int>(on)) {
    told_running_ = on;
    running_->publish_state(on);
    ESP_LOGI(TAG, "Game %d running: %s", number, on ? "on" : "off");
  }
  if (told_turn_ != turn && !picking()) {  // not before the table knows
    turn_->publish_state(told_turn_ = turn);
    ESP_LOGI(TAG, "Turn: %s", turn);
  }
  if (told_status_ != status) {
    status_->publish_state(told_status_ = status);
    ESP_LOGI(TAG, "Status: %s", status);
  }
}

// ---- Screens ----

void GameNight::open_(const char *name, const std::string &title) {
  touch();
  if (host) return host->show(name);
  tessera::open_card(plugin_id(), name, "", tile_, title);
}
void GameNight::open_from_tile(int tile) {
  tile_ = tile;
  host = nullptr;
  if (game.phase == Phase::FINISHED) close_game();
  // After a game the standings come first: from there it is one tap to the next game.
  if (game.phase != Phase::NONE) open_play();
  else last.game.sides ? open_standings() : open_setup();
}
void GameNight::open_setup() { open_("setup", text("game_tile")); }
void GameNight::open_rules() { open_("rules", text("rules_title")); }
void GameNight::open_timer() { open_("timer", text("timer_title")); }
void GameNight::open_play() { open_("play", title()); }
void GameNight::open_scores() {
  open_("scores", setup_.score == Score::WINS ? tessera::format(text("who_won"), number) : title());
}
void GameNight::open_standings() { open_("standings", text("standings")); }
void GameNight::show_coin() { tessera::show_popup(this, [this]() { return make_coin_popup(this); }); }
void GameNight::show_dice() { tessera::show_popup(this, [this]() { return make_dice_popup(this); }, tessera::PopupWidth::WIDE); }
void GameNight::show_winner() { tessera::show_popup(this, [this]() { return make_winner_popup(this); }, tessera::PopupWidth::WIDE); }

// ---- The game ----

void GameNight::start() {
  kept_.save(&setup_);
  Game fresh;
  for (int i = 0; i < COLORS; ++i)
    if (side_[i].used && (setup_.picked >> i & 1)) fresh.color[fresh.sides++] = i;
  if (fresh.sides < MIN_SIDES) return open_setup();  // a color was taken out of use since
  fresh.phase = Phase::READY;
  fresh.side = fair(fresh.sides);
  for (auto &left : fresh.left_ms) left = full_ms();
  for (auto &points : fresh.points) points = setup_.from;
  game = fresh;
  hop_ = HOPS;
  dice.loosen();
  dice.rolled = false;
  ++number;
  if (!shared()) pick_first();
  open_play();
}

void GameNight::pick_first() {
  game.side = fair(game.sides);
  hop_ = 0;
  wait_ = 1;
}

void GameNight::land() {
  hop_ = HOPS;
  ++changes;
  if (card) card->hop();
  tessera::refresh();  // a tile takes the color of who starts
}

void GameNight::tap() {
  if (game.phase == Phase::PAUSED) return;
  if (game.phase == Phase::READY) {
    game.phase = Phase::RUNNING;
    return;
  }
  switch (setup_.timer) {
    case Timer::WHOLE: return toggle_pause();
    case Timer::ROUND:
      if (last_round()) return toggle_pause();  // where End is
      ++game.round;
      left() = full_ms();
      return;
    case Timer::TURN: left() = full_ms(); [[fallthrough]];
    default:
      game.side = (game.side + 1) % game.sides;
      dice.loosen();  // the next side throws them all
  }
}

void GameNight::toggle_pause() { game.phase = game.phase == Phase::PAUSED ? Phase::RUNNING : Phase::PAUSED; }

void GameNight::add_point(int side, int by) { game.points[side] = std::clamp(game.points[side] + by, -999, MAX_POINTS); }

void GameNight::set_per_tap(int which) {
  setup_.per_tap = which;
  kept_.save(&setup_);
}

void GameNight::turn_round(int by) { game.round = std::clamp(game.round + by, 1, static_cast<int>(setup_.rounds)); }

void GameNight::won(int side) { finish(side); }

void GameNight::undo_win() {
  if (last_win_ >= 0 && wins[last_win_] > 0) --wins[last_win_];
  last_win_ = -1;
  game.phase = Phase::PAUSED;
  game.winner = -1;
  open_scores();
}

void GameNight::end() {
  if (setup_.score != Score::POINTS) return close_game();
  const int top = best();
  int at = -1, many = 0;
  bool any = false;
  for (int i = 0; i < game.sides; ++i) {
    any |= game.points[i] != setup_.from;
    if (game.points[i] == top) at = i, ++many;
  }
  if (!any) return close_game();  // nobody kept score
  finish(many == 1 ? at : -2);
}

void GameNight::finish(int winner) {
  game.phase = Phase::FINISHED;
  game.winner = winner;
  // Points or wins, a game won counts for the night.
  last_win_ = winner >= 0 ? game.color[winner] : -1;
  if (last_win_ >= 0) ++wins[last_win_];
  tell_();
  if (winner >= 0) sound(Sfx::WINNER);
  show_winner();
}

void GameNight::close_game() {
  game.phase = Phase::NONE;
  ++changes;
  tell_();
  tessera::refresh();
  host ? host->show("front") : tessera::close_card();
}

// The game itself stays as it ended, for the standings to show.
void GameNight::show_standings() {
  if (setup_.score != Score::NONE) last = {game, setup_.score == Score::POINTS, setup_.lowest};
  game.phase = Phase::NONE;
  tell_();
  tessera::refresh();
  open_standings();
}

void GameNight::leave_setup() { host ? host->show("front") : tessera::close_card(); }

// Back before anyone started: that game never was.
void GameNight::leave_unstarted() {
  if (game.phase != Phase::READY) return;
  game.phase = Phase::NONE;
  --number;
  tell_();
}

void GameNight::new_night() {
  if (game.phase != Phase::NONE) close_game();
  number = 0;
  std::fill(std::begin(wins), std::end(wins), 0);
  flips[0] = flips[1] = 0;
  last_win_ = -1;
  last = {};
  ++changes;
  if (card) card->paint();
  ESP_LOGI(TAG, "New night");
}

}  // namespace esphome::game_night
