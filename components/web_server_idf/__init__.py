import hashlib

import esphome.codegen as cg
from esphome.components.esp32 import (
    add_idf_sdkconfig_option,
    include_builtin_idf_component,
)
import esphome.config_validation as cv
from esphome.const import __version__
from esphome.core import CORE, Version

CODEOWNERS = ["@dentra"]

CONFIG_SCHEMA = cv.All(
    cv.Schema({}),
    cv.only_on_esp32,
)

AUTO_LOAD = ["web_server"]


def require_plain_http(_consumer: str) -> None:
    """The EspControl web server always uses plain HTTP."""


def _web_ota_source_filter(previous):
    # Keep the upstream schema/header and replace only the implementation that
    # lacks AsyncWebHandler's explicit cancellation hook.
    def excluded_sources():
        return [*(previous() if previous else []), "ota_web_server.cpp"]

    return excluded_sources


async def to_code(config):
    # Mirror ESPHome's UTF-8 input before gzip. A weak validator survives
    # compression metadata changes, even on local builds with the same version.
    js_include = CORE.config.get("web_server", {}).get("js_include")
    if js_include:
        script = CORE.relative_config_path(js_include).read_text(encoding="utf-8")
        digest = hashlib.sha256(script.encode("utf-8")).hexdigest()
        cg.add_define("ESPCONTROL_EDITOR_ETAG", f'W/"{digest}"')

    version = Version.parse(__version__)
    if (version.major, version.minor) < (2026, 11):
        from esphome.components.web_server import ota as web_server_ota

        web_server_ota.FILTER_SOURCE_FILES = _web_ota_source_filter(
            getattr(web_server_ota, "FILTER_SOURCE_FILES", None)
        )
    # ESPHome excludes these IDF components from native builds unless a
    # component explicitly requests them. This component includes their
    # headers directly and links against their implementations.
    include_builtin_idf_component("esp_http_server")
    include_builtin_idf_component("esp-tls")

    # Increase the maximum supported size of headers section in HTTP request packet to be processed by the server
    add_idf_sdkconfig_option("CONFIG_HTTPD_MAX_REQ_HDR_LEN", 4096)
