"""Keep the SDK application names writable for panel rename on ESPHome 2027.1."""

import esphome.codegen as cg
from esphome.core import CORE
from esphome.cpp_generator import ExternTableDefinitionExpression


def use_mutable_app_names():
    # ESPHome moved these StringRefs out of App and into flash. Keep its public
    # read-only names as aliases of writable storage with the same initial
    # values, including the original buffers used by MAC suffix generation.
    names = {"esphome::APP_NAME": "espcontrol_app_name",
             "esphome::APP_FRIENDLY_NAME": "espcontrol_app_friendly_name"}
    for index, statement in enumerate(CORE.global_statements):
        definition = getattr(statement, "expression", None)
        if not isinstance(definition, ExternTableDefinitionExpression) or definition.name not in names:
            continue
        storage = names.pop(definition.name)
        CORE.global_statements[index] = cg.RawStatement(
            f'extern "C" {{ constinit esphome::StringRef {storage} = {definition.rhs}; }}\n'
            f'extern decltype({definition.name}) {definition.name} __attribute__((alias("{storage}")));'
        )
    if names:
        raise ValueError("Review panel identity code generation: ESPHome application name definitions changed")
