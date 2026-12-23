# Fun automations for Game Night

Your screen tells Home Assistant whose turn it is, when time is up and who won. Here is what you can do with that.

To use one: in Home Assistant, go to **Settings**, **Automations & scenes**, create a new automation, choose **Edit in
YAML** from the menu, and paste. Then change:

- `YOUR_SCREEN` to your screen's name, as it appears in its entity ids.
- The lights, players and voices to your own.

**Game turn** reports the color (`Amber`, `Blue`, `Mint`, `Rose`, `Violet` or `White`), not the name you set. Where a name
is spoken, the automation has a small list for you to fill in.

- [The light takes the color of whose turn it is](#the-light-takes-the-color-of-whose-turn-it-is)
- [A voice says whose turn it is](#a-voice-says-whose-turn-it-is)
- [Every side has a victory song](#every-side-has-a-victory-song)
- [The light blinks when time is up](#the-light-blinks-when-time-is-up)
- [More ideas](#more-ideas)

## The light takes the color of whose turn it is

The light follows the turn, stays on the winner's color at the end, and goes back to how it was when the game closes. It
needs a light that does color.

```yaml
alias: "Game Night: turn light"
mode: queued
triggers:
  - trigger: state
    entity_id: binary_sensor.YOUR_SCREEN_game_running
    from: "off"
    to: "on"
    id: start
  - trigger: state
    entity_id: sensor.YOUR_SCREEN_game_turn
    not_from: [unavailable, unknown]
    to: [Amber, Blue, Mint, Rose, Violet, White]
    id: turn
  - trigger: state
    entity_id: binary_sensor.YOUR_SCREEN_game_running
    from: "on"
    to: "off"
    id: end
actions:
  - choose:
      - conditions:
          - condition: trigger
            id: start
        sequence:
          # Remember the light, so the end can put it back.
          - action: scene.create
            data:
              scene_id: before_game_night
              snapshot_entities:
                - light.game_table
      - conditions:
          - condition: trigger
            id: turn
        sequence:
          - action: light.turn_on
            target:
              entity_id: light.game_table
            data:
              transition: 1
              brightness_pct: 60
              rgb_color: >-
                {{ {'Amber': [255, 170, 40], 'Blue': [60, 130, 255],
                    'Mint': [60, 230, 160], 'Rose': [255, 80, 120],
                    'Violet': [150, 90, 255], 'White': [255, 255, 255]}[trigger.to_state.state] }}
      - conditions:
          - condition: trigger
            id: end
        sequence:
          - action: scene.turn_on
            continue_on_error: true
            target:
              entity_id: scene.before_game_night
```

## A voice says whose turn it is

Fill in your names, and add as many lines as you like: it picks one at random. It keeps quiet in a game where everyone
shares one timer.

```yaml
alias: "Game Night: call the turn"
mode: restart
triggers:
  - trigger: state
    entity_id: sensor.YOUR_SCREEN_game_turn
    not_from: [unavailable, unknown]
    to: [Amber, Blue, Mint, Rose, Violet, White]
conditions:
  # The winner is a turn too: leave that moment to the victory song.
  - condition: template
    value_template: "{{ not is_state('sensor.YOUR_SCREEN_game_status', 'finished') }}"
actions:
  # Quick taps in a row only call the last one. It also lets a win arrive first.
  - delay: 1
  - condition: template
    value_template: "{{ not is_state('sensor.YOUR_SCREEN_game_status', 'finished') }}"
  - variables:
      names:
        Amber: Sam
        Blue: The Sharks
        Mint: Mint
        Rose: Rose
        Violet: Violet
        White: White
      name: "{{ names[trigger.to_state.state] }}"
  - action: tts.speak
    target:
      entity_id: tts.YOUR_VOICE
    data:
      media_player_entity_id: media_player.living_room
      message: >-
        {{ [name ~ ', you are up!',
            'Over to ' ~ name ~ '.',
            'No pressure, ' ~ name ~ '.'] | random }}
```

## Every side has a victory song

Put short clips in Home Assistant's media folder (**Media**, **My media**), here in a folder `game_night`. A side without
a clip of its own plays `winner.mp3`. A tie plays nothing.

```yaml
alias: "Game Night: victory song"
mode: single
triggers:
  - trigger: state
    entity_id: sensor.YOUR_SCREEN_game_status
    not_from: [unavailable, unknown]
    to: finished
conditions:
  - condition: state
    entity_id: sensor.YOUR_SCREEN_game_turn
    state: [Amber, Blue, Mint, Rose, Violet, White]
actions:
  - variables:
      songs:
        Amber: amber.mp3
        Blue: blue.mp3
      song: "{{ songs.get(states('sensor.YOUR_SCREEN_game_turn'), 'winner.mp3') }}"
  - action: media_player.play_media
    target:
      entity_id: media_player.living_room
    data:
      media_content_type: music
      media_content_id: "media-source://media_source/local/game_night/{{ song }}"
      # Music that was playing comes back after the clip, on players that can do that.
      announce: true
```

## The light blinks when time is up

```yaml
alias: "Game Night: time is up"
mode: single
triggers:
  - trigger: state
    entity_id: sensor.YOUR_SCREEN_game_status
    from: playing
    to: times_up
actions:
  - action: light.turn_on
    target:
      entity_id: light.game_table
    data:
      flash: short
```

## More ideas

- **Set the room:** when **Game running** turns on, dim the lights, start a playlist and pause the TV. Put it all back
  when it turns off.
- **Thinking music:** play something tense while **Game status** is `playing`, and pause it on `paused`.
- **Nag the slow one:** if **Game turn** has not changed for five minutes, let the voice ask if they fell asleep. A state
  trigger with `for: "00:05:00"` does it.
- **Snack break:** when **Game status** goes to `paused`, turn on the kitchen light.
- **A light for each seat:** with a lamp at each place at the table, turn on only the one whose turn it is.

Made a good one? Share it in an [issue](https://github.com/bwente/tessera-game-night/issues).
