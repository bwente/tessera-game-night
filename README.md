# Game Night

Turn timers and scores for the table, for players or teams, with a coin flip and a dice roll. For the Guition 4-inch
screen.

> Update Tessera and the screen's firmware first (it needs plugin API 0.31). This is a beta, so please
> report what goes wrong at https://github.com/bwente/tessera-game-night/issues

![Game Night on the Guition 4-inch](store.png)

![Picking who goes first, the standings and the tiles](docs/screens.png)

## Set up

1. Add the plugin to your screen in Tessera. The screen builds once.
2. In Layout, place the **Game Night** tile. **Coin flip** and **Dice roll** are tiles of their own.
3. In the inspector of the Game Night tile, give the colors a name and an icon. Leave a name empty to use the color.
   Choose **Not in use** as the icon to take a color out of the game.
4. Best for a game table: turn on **Whole page** for the tile. The game then plays in the tile, and on the home page the
   screen never closes it. With **Whole page** you can skip the next step.
5. With a smaller tile the game opens over the page. Turn off **Back to page 1** (newer versions: **Back to Home**) in the screen's settings, or give it a time longer
   than your longest turn. Otherwise the screen closes the game after that long without a tap. The game keeps running,
   and a tap on the tile opens it again.

## Play

- Tap the tile. Choose players or teams, and tap who plays.
- **Rules**: points, wins or no score; whether the highest or the lowest score wins; the score everyone starts with;
  how many rounds, if you want them counted; and whether the game's screen has a **Dice** key.
- Choose the timer: a clock for each player that starts over **each turn**, a **time bank** for each, one clock for the
  **whole group** by round or for the whole game, or none. The screen remembers what you chose.
- It picks who goes first: the light goes along everyone who plays and stays on one. **Pick again** does it once more.
  Tap the screen to start, and again to pass the turn. At zero it waits for a tap.
- With **No timer** no clock shows while you play. A pawn in the color of whose turn it is takes its place.
- With rounds, the arrows beside **Round 1 of 9** go a round on or back. With a timer for each round, the tap that starts
  the next round counts it.
- **Scores** has a - and a + for each side, and a trophy for who leads. The row at the top says how much a tap counts: 1,
  5, 10 or 100. With wins, tap the side that won.
- After a roll, the top row of Scores also has **Dice 17**: tap it, and - and + count that much. It stays until the next roll.
- **Pause** also offers **New** and **End**. With points, End shows the winner.
- **Done** on the winner's screen shows the **Standings**: the places, the points, and the games each has won tonight.
  **Undo** takes the end back.
- After that the standings stay within reach until **New game night** or a restart: tap **Standings** on the whole page, or
  tap a smaller tile.
- The top bar can show the game number and the time played: add them to a page's top bar, under From plugins. Each page
  has a top bar of its own, so add them on the page with the game.
  The time played stays away in a game without a timer.
- **Full screen** in the plugin's settings is for a smaller tile: it gives the game and the scores the whole glass, without the title bar. The
  arrow at the top left goes back.

## Dice

- Choose the kind of dice and how many. They roll at once. Each kind has its own shape, from the triangle of a d4 to the
  many faces of a d20.
- Tap dice to keep them, then **Roll** throws the others. Tap a kept die to let it go. It counts the rolls; the rules of
  your game say how many you get.
- **New turn** throws them all. Passing the turn in a game does that too.
- During a turn with a timer the clock runs on, and the time left shows at the top of the dice.
- Closing the dice loses nothing. During a turn they open on the same throw, and the Dice key shows its total.

## Coin

- Tap the **Coin flip** tile: the coin goes up, turns over and lands on heads, a gold star, or tails, a blue crown. Tap it
  to flip again. Under it you see how often each side came up tonight, until **New game night**.

## Is it fair?

Rolls, flips and the pick of who goes first come from the ESP32's hardware random number generator, a new number each
time, and every face is exactly as likely as the others.

## Sounds

The Guition's speaker needs a plugin that drives it, and none is published yet. Without one the game is silent and
Tessera does not offer the part, so there is nothing to turn off. With a speaker plugin on the screen, the part **Sounds** plays a tick for the last five seconds of a turn, time's up, a
winner, the dice and the coin, at the screen's volume. The switch **Game sounds** turns them off.

## In Home Assistant

- **Game running** is on from the start of a game until its end, or until 30 minutes pass without a tap.
- **Game status** is `off`, `ready`, `playing`, `times_up`, `paused` or `finished`.
- **Game turn** is `Amber`, `Blue`, `Mint`, `Rose`, `Violet` or `White`, whatever you named them: whose turn it is, and
  the winner once the game is finished. It is `everyone` with a timer for the whole group, and `none` without a game or
  after a tie.
- **New game night** starts the game count and the wins over.

Some fun to have with it, ready to paste from [Fun automations](https://github.com/bwente/tessera-game-night/blob/main/docs/automations.md):

- The light takes the color of whose turn it is.
- A voice calls the next player by name.
- Every player or team has a victory song.
- The light blinks when time is up.

## Good to know

- Everything runs on the screen. A Wi-Fi drop does not stop a game, a restart does.
- **Keep screen on** holds standby off during a game, until 30 minutes pass without a tap.
- Tried on a Guition 4-inch (ESP32-S3-4848S040). The standings and the pick of who goes first are new, and were checked
  on Tessera's preview bench.
- Other screens are not supported yet: everything is laid out for the 4-inch square.
