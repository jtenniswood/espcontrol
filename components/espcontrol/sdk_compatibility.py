"""ESPHome versions reviewed for the native Home Assistant adapters."""

import logging

# First and last reviewed patch in each month. Keep the .0 exclusions for
# October and November. Review the native adapters before adding a month.
_REVIEWED = {(2026, 10): (1, 2), (2026, 11): (1, 3), (2026, 12): (0, 2), (2027, 1): (0, 0)}


def check_sdk_version(version):
    bounds = _REVIEWED.get((version.major, version.minor))
    if bounds is None or version.patch < bounds[0]:
        raise ValueError(
            f"This EspControl release does not support ESPHome {version}. "
            "Use the ESPHome version in its release notes or update espcontrol_version."
        )
    if version.patch > bounds[1]:
        if version.extra:
            raise ValueError(f"Use a stable ESPHome patch instead of {version} with this EspControl release.")
        logging.getLogger(__name__).warning(
            "ESPHome %s is newer than the last patch reviewed for this EspControl release (%d.%d.%d). "
            "Continuing the build. Check Home Assistant state updates and the panel name after reboot.",
            version, version.major, version.minor, bounds[1],
        )
