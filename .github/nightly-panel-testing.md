# Nightly panel testing

The hardware run complements the [Nightly Firmware workflow](workflows/nightly-firmware.yml).
It uses the LAN-connected lab host and its five enrolled test displays. One
commit from `main` is used for every display, even if `main` advances during a run.

The runner checks the panel's enrolled MAC suffix before compilation and again
immediately before uploading the board-specific `dev.yaml` over OTA. Uploads run
one at a time. Each image exposes a build ID unique to that run. The overlay\npublishes this ID at a distinct boot priority so the display startup hooks are\npreserved. The runner
requires that ID after OTA and again after observation, so a rollback cannot
pass as the intended firmware. As each panel returns, the [device runtime suite](../docs/reference/device-runtime-tests.md)
starts a six-hour observation while the remaining displays build. It checks
HTTP and the native ESPHome API, records unexpected restarts and crash messages,
and measures free heap and PSRAM where the native connection is available.
The Home Assistant-paired 10-inch V3 uses HTTP identity, boot-clock, and
locally enabled diagnostic log checks. Its saved encryption stays enabled.
Panels enrolled with a calibrated fixture also run the optional interaction
benchmark after OTA and before runtime observation. Physical touch and wake
timing still use the manual video check.

## Lab host setup

Use a private state directory outside all development checkouts. Supply Node.js,
Python 3.12 or newer, and the normal local compiler toolchain on the scheduler's
PATH. Copy `scripts/nightly_panel_testing.py` to the state directory as `run.py`.
Place `config.json` beside it with these fields.

- `secrets` is the absolute path to the existing local ESPHome secrets file.
- `panels` maps each slug in the runner's `DEVICES` list to an object with
  `host` and `mac_suffix`. Verify the actual test panel at each LAN address
  using its `/api/v1/identity` response before enrolling it. For a panel paired
  with an encrypted native API, set `preserve_api_encryption` to `true`.
  Add an optional `api_noise_psk_file` path to a private file containing the
  existing key to enable native monitoring of that panel.

### Enroll performance testing

On a dedicated lab panel, set up the virtual entities and calibrate the fixture
as described in the [performance test guide](https://espcontrol.app/reference/device-performance-tests).
Keep the fixture dashboard awake overnight. Set `performance_fixture` to the
fixture JSON path in that panel's inventory entry. Configure an encrypted
panel's private `api_noise_psk_file` before enrolling it. Panels without a
fixture keep their usual health checks.

The runner defaults to Standard. Set `performance_mode` to `quick`, `standard`,
or `extended` if needed. Use `performance_baseline` to select an existing
matching `report.json`. Otherwise the first complete run becomes the fixed
reference under `performance/baselines/` in the state directory. The runner
keeps that reference. A different fixture or mode requires a matching reference.

Supply an authenticated `gh` on the LaunchAgent's PATH with permission to read
and create issues in the firmware repository. The runner repeats a timing
regression and opens one issue per affected panel when the same metric regresses
twice. It reuses an open issue on subsequent nights. A failed interaction
from the expected starting view is also reported if the panel has an existing
matching baseline. Missing fixtures, setup errors and isolated timing changes
are recorded locally without opening issues.

Run the readiness check from the state directory.

```sh
python3 run.py --config config.json --check
```

The check fetches `main`, installs the pinned ESPHome version and the locked
web dependencies, and verifies the enrolled devices and secrets links. It
does not flash a panel. The checkout in `source/` belongs to the runner.
Leave development work in a separate checkout.

The lab Mac uses a user LaunchAgent at 21:17 local time. Configure it to run
`caffeinate -i python3 run.py --config config.json --scheduled` using absolute
paths for the interpreter, script, and config. Set PATH explicitly in the job.
The Mac needs an active login session, power, and LAN access. A delayed start
after 02:00 skips the hardware run to avoid flashing displays during the day.
For a supervised shorter run, omit `--scheduled` and pass `--duration 120`.

## Morning triage

Use the previous night's `runs/nightly-*/status.json` for the firmware commit
and each panel's build, upload, or test result. A preflight run starts with
`preflight-` and does not count as an overnight result. A running status with
stale activity may indicate that the host or job stopped. Under the same run
directory, build and upload logs are separate from the runtime reports and
device logs. Keep this directory local because logs may include identifying
details and panel configuration. Delete old runs when their evidence is no
longer needed.

Use the repository's normal fix branch and ready-for-review PR workflow for a
reproducible software regression. For other unresolved failures requiring operator
action, open or update an existing GitHub issue with the affected panel model,
phase, firmware commit, and next action. Summarize the evidence in the issue
and keep private addresses, device identities, and raw logs on the lab host.
