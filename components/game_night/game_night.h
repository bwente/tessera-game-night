#pragma once
#include <string>
#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/preferences.h"
#include "esphome/components/binary_sensor/binary_sensor.h"
#include "esphome/components/switch/switch.h"
#include "esphome/components/text_sensor/text_sensor.h"
#include "esphome/components/smart_display/plugin_api.h"
#ifdef USE_GAME_NIGHT_SOUND
#include "esphome/components/smart_display/plugin_sound.h"
#endif

namespace esphome::game_night {

using tessera::CardColor;

constexpr int COLORS = 6, MAX_SIDES = 6, MIN_SIDES = 2, MAX_DICE = 6, MAX_ROUNDS = 99, MAX_POINTS = 9999;
constexpr int PER_TAP[4] = {1, 5, 10, 100};

// In the order of SOUNDS in __init__.py.
enum class Sfx : uint8_t { TICK, TIMES_UP, WINNER, DICE, COIN, COUNT };

enum class Phase : uint8_t { NONE, READY, RUNNING, PAUSED, FINISHED };
enum class Score : uint8_t { POINTS, WINS, NONE };
// TURN: a clock that starts over each turn. BANK: a clock of each side's own. ROUND, WHOLE: one clock for everyone.
enum class Timer : uint8_t { TURN, BANK, ROUND, WHOLE, NONE };

// What the three setup screens choose. Kept over a restart, so plain fields only; a new shape needs a new key.
struct Setup {
  uint8_t teams = 0;
  uint8_t picked = 0x0F;  // a bit per color
  Score score = Score::POINTS;
  Timer timer = Timer::TURN;
  uint16_t seconds[4] = {60, 600, 60, 2700};  // of TURN, BANK, ROUND and WHOLE
  uint16_t from = 0;      // the points everyone starts with
  uint8_t rounds = 0;     // how many rounds the game has, 0 to not count them
  uint8_t per_tap = 0;    // which of PER_TAP a tap on the scores counts
  bool lowest = false;    // the lowest score wins
  bool dice = true;       // the dice key on the game's screen
};

// What a person calls a color, from the options of the Game Night tile.
struct Side {
  tessera::Text name;
  uint32_t icon = 0;
  bool used = true;
};

// The game itself. It lives in the plugin, not in a tile or card, so it goes on while its card is closed.
struct Game {
  Phase phase = Phase::NONE;
  int sides = 0, side = 0, round = 1, winner = -1;  // winner: a side, -1 for none, -2 for a tie
  uint8_t color[MAX_SIDES]{};                       // the color of each side
  int points[MAX_SIDES]{};
  uint32_t left_ms[MAX_SIDES]{}, played_ms = 0;     // one clock uses left_ms[0], except BANK
};

// The game that ended last, as its standings show it whatever the setup says by now.
struct Ended {
  Game game;  // no sides: none has ended yet
  bool points = false, lowest = false;
};

struct Dice {
  int faces = 6, count = 2;
  int value[MAX_DICE]{};
  bool keep[MAX_DICE]{};  // stays on the table when the others are thrown again
  int rolls = 0;          // throws of this turn
  bool rolled = false;    // there is a throw to look at or to score, also after the turn passed
  int total() const {
    int sum = 0;
    for (int i = 0; i < count; ++i) sum += value[i];
    return sum;
  }
  int kept() const {
    int n = 0;
    for (int i = 0; i < count; ++i) n += keep[i];
    return n;
  }
  // A new turn: every die is loose again.
  void loosen() {
    for (auto &k : keep) k = false;
    rolls = 0;
  }
};

class GameNight;

// A card that also repaints when the game changes by itself.
class GameCard : public tessera::Card {
 public:
  explicit GameCard(GameNight *plugin) : g_(plugin) {}
  ~GameCard() override;
  virtual void paint() = 0;
  virtual void second() {}  // the shown time stepped
  virtual void hop() { paint(); }  // the pick of who goes first went on
  void on_theme() override { paint(); }
 protected:
  GameNight *g_;
};

// A tile over the whole page, in which the game's screens show instead of opening as cards over the page.
class Host {
 public:
  virtual void show(const char *screen) = 0;  // the screen shown now is deleted only after the call under way
};

class GameNight : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void set_keep_on(switch_::Switch *s) { keep_on_ = s; }
  void set_icons(switch_::Switch *s) { icons_ = s; }
  void set_full(switch_::Switch *s) { full_ = s; }
  void set_running(binary_sensor::BinarySensor *s) { running_ = s; }
  void set_status(text_sensor::TextSensor *s) { status_ = s; }
  void set_turn(text_sensor::TextSensor *s) { turn_ = s; }

#ifdef USE_GAME_NIGHT_SOUND
  void set_speaker(speaker::Speaker *s) { player_.set_speaker(s); }
  void set_sound_on(switch_::Switch *s) { sound_on_ = s; }
  void set_sound(int which, const tessera::Sound &sound) { sound_[which] = sound; }
  void loop() override { player_.loop(); }
#endif
  void sound(Sfx which);  // nothing on a screen without a speaker

  void on_interval(uint32_t now_ms) override;
  bool settings(tessera::SettingsPage &page) override;

  // Opening screens. Each closes the one before it: call nothing of a card after these.
  void open_from_tile(int tile);
  void open_setup();
  void open_rules();
  void open_timer();
  void open_play();
  void open_scores();
  void open_standings();
  void show_coin();
  void show_dice();
  void show_winner();

  void start();          // a new game with the setup as it stands
  void end();            // points: the winner; else the end
  void finish(int winner);
  void close_game();     // back to no game
  void show_standings(); // the game is over, and who came where stays on the glass until a tap
  void leave_setup();    // out of the first setup screen
  void leave_unstarted();
  void new_night();
  void pick_first();     // the light goes around, slows down and stays on who starts
  void land();           // at once, for who does not want to wait
  bool picking() const { return hop_ < HOPS && game.phase == Phase::READY; }
  int lit() const { return picking() ? (game.side + game.sides * HOPS - HOPS + 1 + hop_) % game.sides : game.side; }
  void tap();            // the big area of the play screen
  void toggle_pause();
  void add_point(int side, int by);
  void turn_round(int by);  // the round counter
  void set_per_tap(int which);
  void won(int side);
  void undo_win();
  void touch();

  bool shared() const { return setup_.timer == Timer::ROUND || setup_.timer == Timer::WHOLE; }
  uint32_t &left() { return game.left_ms[setup_.timer == Timer::BANK ? game.side : 0]; }
  uint32_t full_ms() const { return setup_.timer == Timer::NONE ? 0 : setup_.seconds[static_cast<int>(setup_.timer)] * 1000u; }
  bool time_up() { return setup_.timer != Timer::NONE && left() == 0; }
  bool timed() const { return setup_.timer != Timer::NONE; }
  bool ticking() const { return timed() && game.phase == Phase::RUNNING; }
  bool full_screen() const { return full_->state; }
  bool last_round() const { return setup_.rounds && game.round >= setup_.rounds; }
  std::string round_text() const;  // "Round 4 of 9", or "Round 4" when nobody said how many
  int best() const;      // the score that leads: the highest, or the lowest where that wins
  bool leads(int side) const;  // nobody does while all are level
  int score(int side) const;
  CardColor side_color(int side) const;
  std::string name_of(int color) const;
  std::string side_name(int side) const { return name_of(game.color[side]); }
  uint32_t icon_of(int color) const;
  uint32_t side_icon(int side) const { return icon_of(game.color[side]); }
  std::string title() const;
  std::string say(const char *key, const std::string &name) const;  // {name}, and "{name}'s" for a name that ends in s

  Setup setup_;
  Side side_[COLORS];
  Game game;
  Ended last;
  Dice dice;
  int number = 0, wins[COLORS]{};
  int coin = -1;         // -1 not flipped yet, 0 heads, 1 tails
  int flips[2]{};        // how often it was heads and tails tonight
  GameCard *card = nullptr;  // the screen of the game opened last, while it is there
  Host *host = nullptr;      // the whole-page tile it is played in, or none: the screens open as cards
  uint32_t changes = 0;      // steps whenever a finger or an end changed the game, for a tile that shows it too

 private:
  void open_(const char *card, const std::string &title);
  static constexpr int HOPS = 11;
  int hop_ = HOPS, wait_ = 0;  // where the pick is, and how many quarter seconds until it goes on
  void tell_();          // the sensors, only what changed
  switch_::Switch *keep_on_{}, *icons_{}, *full_{};
  binary_sensor::BinarySensor *running_{};
  text_sensor::TextSensor *status_{}, *turn_{};
#ifdef USE_GAME_NIGHT_SOUND
  switch_::Switch *sound_on_{};
  tessera::SoundPlayer player_;
  tessera::Sound sound_[static_cast<int>(Sfx::COUNT)];
#endif
  ESPPreferenceObject kept_;
  std::string told_status_, told_turn_;
  int told_running_ = -1, tile_ = -1, last_win_ = -1;
  uint32_t last_ms_ = 0, touched_ms_ = 0, woke_ms_ = 0;
};

inline GameCard::~GameCard() { if (g_->card == this) g_->card = nullptr; }

int fair(uint32_t n);    // 0 to n-1, each as likely as the others
CardColor color_of(int color);

GameCard *make_front_card(GameNight *g);
GameCard *make_setup_card(GameNight *g);
GameCard *make_rules_card(GameNight *g);
GameCard *make_timer_card(GameNight *g);
GameCard *make_play_card(GameNight *g);
GameCard *make_scores_card(GameNight *g);
GameCard *make_standings_card(GameNight *g);
tessera::Popup *make_coin_popup(GameNight *g);
tessera::Popup *make_dice_popup(GameNight *g);
tessera::Popup *make_winner_popup(GameNight *g);

}  // namespace esphome::game_night
