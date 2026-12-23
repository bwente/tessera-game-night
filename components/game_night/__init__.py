"""Game Night: the ESPHome side. The core reads the id, tiles and texts from the manifest beside this folder."""
from pathlib import Path

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor, smart_display, speaker, switch, text_sensor
from esphome.const import CONF_ID

DEPENDENCIES = ["smart_display", "switch", "binary_sensor", "text_sensor"]
CONF_KEEP_ON = "keep_on"
CONF_ICONS = "icons"
CONF_FULL = "full_screen"
CONF_RUNNING = "running"
CONF_STATUS = "status"
CONF_TURN = "turn"
# The part sounds.yaml brings these two; without it the game is silent.
CONF_SPEAKER = "speaker"
CONF_SOUND_ON = "sound_on"
# In the order of the enum Sfx in game_night.h. WAV files of 16-bit samples: swap one to change it.
SOUNDS = ["tick", "times_up", "winner", "dice", "coin"]


def sound_file(name):
    return Path(__file__).parent / "sounds" / f"{name}.wav"


def check_sounds(config):
    if CONF_SPEAKER in config:
        for name in SOUNDS:
            smart_display.read_sound(sound_file(name))
    return config


game_night_ns = cg.esphome_ns.namespace("game_night")
GameNight = game_night_ns.class_("GameNight", cg.Component)

CONFIG_SCHEMA = cv.All(cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(GameNight),
        cv.Required(CONF_KEEP_ON): cv.use_id(switch.Switch),
        cv.Required(CONF_ICONS): cv.use_id(switch.Switch),
        cv.Required(CONF_FULL): cv.use_id(switch.Switch),
        cv.Required(CONF_RUNNING): cv.use_id(binary_sensor.BinarySensor),
        cv.Required(CONF_STATUS): cv.use_id(text_sensor.TextSensor),
        cv.Required(CONF_TURN): cv.use_id(text_sensor.TextSensor),
        cv.Inclusive(CONF_SPEAKER, "sound"): cv.use_id(speaker.Speaker),
        cv.Inclusive(CONF_SOUND_ON, "sound"): cv.use_id(switch.Switch),
    }
).extend(cv.COMPONENT_SCHEMA), check_sounds)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    cg.add(var.set_keep_on(await cg.get_variable(config[CONF_KEEP_ON])))
    cg.add(var.set_icons(await cg.get_variable(config[CONF_ICONS])))
    cg.add(var.set_full(await cg.get_variable(config[CONF_FULL])))
    cg.add(var.set_running(await cg.get_variable(config[CONF_RUNNING])))
    cg.add(var.set_status(await cg.get_variable(config[CONF_STATUS])))
    cg.add(var.set_turn(await cg.get_variable(config[CONF_TURN])))
    await smart_display.register_plugin(var, __file__)
    if CONF_SPEAKER in config:
        cg.add_define("USE_GAME_NIGHT_SOUND")
        cg.add(var.set_speaker(await cg.get_variable(config[CONF_SPEAKER])))
        cg.add(var.set_sound_on(await cg.get_variable(config[CONF_SOUND_ON])))
        for i, name in enumerate(SOUNDS):
            cg.add(var.set_sound(i, smart_display.sound(config[CONF_ID], name, sound_file(name))))
