"""Serves the AirPlay cover art over HTTP, so that Home Assistant and its dashboards can show it."""

import re

import esphome.codegen as cg
from esphome.components import text_sensor, web_server_base
from esphome.components.web_server_base import CONF_WEB_SERVER_BASE_ID
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_URL

AUTO_LOAD = ["web_server_base", "text_sensor", "network"]
DEPENDENCIES = ["airplay", "esp32", "psram"]
CODEOWNERS = ["@sbuchbauer"]

CONF_AIRPLAY_ID = "airplay_id"
CONF_MAX_SIZE = "max_size"
CONF_PATH = "path"

airplay_ns = cg.esphome_ns.namespace("airplay_")
AirPlayHub = airplay_ns.class_("AirPlayHub", cg.Component)
AirPlayCover = airplay_ns.class_("AirPlayCover", cg.Component)

def _validate_path(value):
    value = cv.string_strict(value)
    if not re.fullmatch(r"/[A-Za-z0-9_\-]{1,30}", value):
        raise cv.Invalid("path must look like /cover (letters, digits, _ and - only)")
    return value


CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(): cv.declare_id(AirPlayCover),
        cv.GenerateID(CONF_AIRPLAY_ID): cv.use_id(AirPlayHub),
        cv.GenerateID(CONF_WEB_SERVER_BASE_ID): cv.use_id(web_server_base.WebServerBase),
        # Covers from iOS are usually 600x600 JPEGs of 50-200 KB; larger ones are skipped
        cv.Optional(CONF_MAX_SIZE, default="1MB"): cv.All(
            cv.validate_bytes, cv.int_range(min=16 * 1024, max=4 * 1024 * 1024)
        ),
        cv.Optional(CONF_PATH, default="/cover"): _validate_path,
        # Full URL of the current cover with a version parameter, empty without cover
        cv.Optional(CONF_URL): text_sensor.text_sensor_schema(icon="mdi:image-album"),
    }
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    base = await cg.get_variable(config[CONF_WEB_SERVER_BASE_ID])
    var = cg.new_Pvariable(config[CONF_ID], base)
    await cg.register_component(var, config)
    hub = await cg.get_variable(config[CONF_AIRPLAY_ID])
    cg.add(var.set_hub(hub))
    cg.add(var.set_max_size(config[CONF_MAX_SIZE]))
    cg.add(var.set_path(config[CONF_PATH]))
    if url_config := config.get(CONF_URL):
        sens = await text_sensor.new_text_sensor(url_config)
        cg.add(var.set_url_sensor(sens))
    cg.add_define("USE_AIRPLAY_COVER")
    cg.add(hub.set_cover_sink(var))
