"""ESP32-C6 hosted firmware update platform with a background manifest check."""

import esphome.codegen as cg
from esphome.components import esp32, update
from esphome.components.http_request import HttpRequestComponent
import esphome.config_validation as cv
from esphome.const import CONF_SOURCE

AUTO_LOAD = ["json", "sha256", "watchdog"]
DEPENDENCIES = ["esp32_hosted", "http_request"]

CONF_HTTP_REQUEST_ID = "http_request_id"
C6Update = cg.esphome_ns.namespace("c6_update").class_(
    "C6Update", update.UpdateEntity, cg.Component
)

CONFIG_SCHEMA = cv.All(
    update.update_schema(C6Update, device_class="firmware").extend(
        {
            cv.GenerateID(CONF_HTTP_REQUEST_ID): cv.use_id(HttpRequestComponent),
            cv.Required(CONF_SOURCE): cv.url,
        }
    ).extend(cv.COMPONENT_SCHEMA),
    esp32.only_on_variant(supported=[esp32.VARIANT_ESP32P4]),
)


async def to_code(config):
    var = await update.new_update(config)
    await cg.register_component(var, config)
    await cg.add_variable(var.set_http_request_parent, config[CONF_HTTP_REQUEST_ID])
    cg.add(var.set_source_url(config[CONF_SOURCE]))
