---
name: test-performance
description: Run optional EspControl interaction performance benchmarks on a prepared physical panel. Use for /test-performance, performance baseline, panel responsiveness comparison, or an extended interaction run.
---

# Test EspControl interaction performance

Use the active EspControl worktree and its pinned Python environment. See the [device performance guide](https://espcontrol.app/reference/device-performance-tests) for fixture calibration, virtual entities, safe setup, and recording physical wake and short taps.

## Interpret the request

- Default to Standard. Quick uses ten repetitions. Extended uses 200, and can include the physical observations from the guide.
- The baseline command records a new report. Use a new output directory, then keep its report as the current stable or historical reference as requested. Keep earlier reports.
- A comparison uses the selected panel's saved stable report and an optional historical report. Select the mode used for those reports. If there is no matching baseline, record the candidate and report that it has no reference.
- Use the same calibrated fixture on both builds. The fixture and baseline are prerequisites for a comparison. Never substitute a fixture from a different panel or trigger gestures on a regular layout. Enable Diagnostics on the prepared display and bring it to the fixture dashboard.
- If the requested panel is clear from the conversation, use it. If it is unclear, ask which panel. Use an explicitly given address first. For the known lab, the default addresses and exact model variants are listed in the [flash-displays skill](../flash-displays/SKILL.md). For all, run the five known panels sequentially, each with its own fixture and references. Continue on other prepared panels if one is unavailable. This skill never flashes firmware.
- Confirm the manually prepared test layout is in use before passing the required fixture flag. Run the physical video protocol if requested and a person or recorded clips are available.

## Run

Run this command from the worktree. Supply absolute paths for the fixture and reports so they survive a checkout change. Omit the baseline options when recording. Add the optional observations with the runner's physical flag.

    python3 scripts/test_device_performance.py --host PANEL run FIXTURE.json \
      --test-layout --mode standard --output NEW_OUTPUT_DIRECTORY \
      --baseline STABLE/report.json --baseline HISTORICAL/report.json

Use the environment variables described in the [runtime test guide](https://espcontrol.app/reference/device-runtime-tests) for native API and HTTP credentials. Keep captured frames and reports local unless asked to share them.

## Report

Link the local report for each panel. Include the running firmware build and reference versions, any failed gestures, changes in response time, and whether physical wake and touch were measured. Re-run a suspected regression under the same conditions in a fresh directory. Report incomplete runs and missing comparisons explicitly.
