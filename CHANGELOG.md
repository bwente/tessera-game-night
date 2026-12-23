# Changelog

## 0.9.0
- The coin flip is drawn in full: a gold star side and a blue crown side with a rim, beads and a grooved edge. It rises,
  turns over and lands, and the screen counts how often each side came up tonight.
- Every die has the shape of its kind: a d4 is a triangle, a d8, d10, d12 and d20 show their faces. The ring of a kept
  die follows that shape.
- Every roll, flip and pick now comes straight from the chip's hardware random numbers. They were even before as well,
  but came from a formula that the hardware only started.

## 0.8.1
- First public release. Nothing changes on the screen since 0.8.0.

## 0.8.0
- The standings stay within reach after a game: a key on the whole-page tile, and the first thing a tap on a smaller tile
  opens. New game is one tap further.
- You see who goes first being picked: the light goes along everyone who plays, slows down and stays on one, and the
  others fade. A tap skips it.

## 0.7.0
- After the winner, Done shows the standings: who came where, the points, and the games each has won tonight.
- A game won on points counts as a win for the night too, and Undo on the winner's screen works for points as well.
- The last roll stays. Dice opens on the same throw until the turn passes, its key shows the total, and Scores has a key
  that counts that total in one tap.
- Pictures on the smaller tiles: the cup, the pawn of whose turn it is, a coin, and the dice as they were thrown.
- The top bar items also show while no game is on.

## 0.6.0
- The Game Night tile can take the whole page. The game then plays in the tile, from the setup to the winner, instead of
  opening over the page. On the home page Back to Home no longer closes it.

## 0.5.0
- Full screen: the game and the scores fill the whole glass, without the title bar. The setting Full screen turns it off.
- Without a timer no clock shows during the game. A pawn shows whose turn it is.
- New setup step, Rules: a starting score, highest or lowest score wins, a number of rounds, and dice on or off.
- Scores: choose how much a tap counts, 1, 5, 10 or 100.
- Dice show the time left while the timer runs on. The coin has left the game's screen and stays on its own tile.
- Drawn dice, pawns and a trophy on the setup and winner screens.
- The screen asks once more who plays and which timer: what it remembered from 0.4 does not carry over.

## 0.4.1
- Red dice with white pips, the same in light and dark. A die you keep gets a ring.
- The keys of the dice and the winner stand out in the dark look.

## 0.4.0
- Dice: tap the ones to keep and roll the others again. It counts the rolls, and there can be six dice.
- Sounds on a screen with a speaker: the last five seconds, time's up, the winner, the dice and the coin.
- Fewer dice are drawn larger.

## 0.3.0
- Choose who plays on the screen: players or teams, two to six colors, with names and icons you set on the tile.
- Scores by points or by wins, a trophy for the leader, and a winner with confetti.
- Timers: a new clock each turn, a time bank for each side, one clock for the whole group, or none.
- Home Assistant hears the winner: Game status is finished, and Game turn is the winner's color.
- The number of players and the time per turn moved from the tile to the screen, which remembers them.

## 0.2.0
- Home Assistant sees Game running, Game status and Game turn, for lights, music and other automations.
- Pause now offers End game. Dice are back after Resume.
- The screen also stays on while a game is paused or waiting to start.

## 0.1.0
- First test: a turn timer for two to four players or teams, a coin flip and a dice roll.
