---
name: fix-deprecation-warnings
description: >-
  Find, fix, and verify deprecation warnings in EspControl ESPHome firmware
  builds. Use when asked to clean up deprecated build APIs, investigate
  -Wdeprecated-declarations, or audit firmware logs for deprecations.
---

# Fix firmware deprecation warnings

## Capture a baseline

- Resolve the active EspControl worktree with `git rev-parse --show-toplevel`.
  Keep any source changes in that worktree. Read warning logs as build output.
- Use the supplied build and log when available. Otherwise read the pinned
  ESPHome version from `.github/esphome.env` and use the Docker build procedure
  from [compile](../compile/SKILL.md). For a general audit, start with the S3
  and P4 representatives from `python3 scripts/device_matrix.py pr`. Include
  any other variants in the request. Use the release matrix for all devices.
- Save combined stdout and stderr and record the build exit status separately.
  For example, redirect the compile command with `> "$log" 2>&1` and capture
  its exit status immediately. Keep separate before and after logs per build.
  Use an isolated fresh build directory when cached objects could hide warnings.
  Ensure the ESPHome component source resolves to the checked-out revision.
- Run `python3 .agents/skills/fix-deprecation-warnings/scripts/summarize.py LOG [LOG ...]`.
  It reports matching diagnostic locations and counts per log. Read the full log
  for include stacks, macro expansions, suggested replacements, and build errors.

## Fix the source

- Trace every diagnostic in scope to the maintained source. Generated
  `.esphome` paths and compatibility macros may name a dependency even when
  the fix belongs in `components/`, `common/`, or `devices/`.
- Use replacements supported by the ESPHome and library versions the repo
  supports. Reuse compatibility helpers. For example, LVGL object flags use
  `components/espcontrol/lvgl_object_flags.h` to select the right API for the
  installed LVGL version. Preserve the original flags and behavior.
- Fix each EspControl-owned cause. Shared headers often produce the same
  diagnostic in several translation units. If a warning originates entirely
  in a dependency, check for a compatible upstream fix within the requested
  scope. Report any warning that still requires an upstream change. Keep warning
  flags enabled and make changes in source files so regenerated builds retain them.

## Verify and report

- Rebuild each affected configuration with the same toolchain and warning
  settings. Ensure the changed sources and their dependents actually compile.
  If that is unclear, use a fresh build directory with dependency caches intact.
  For compatibility code, also check the supported toolchain paths the edit can affect.
- Require a successful build and scan its complete log with
  `summarize.py --fail-on-warnings LOG`. Repeat the fix and rebuild loop for
  remaining in-scope warnings. Inspect the full output for unfamiliar diagnostic
  formats. A clean scan alone cannot verify a failed or incomplete build.
- Report the source fixes, device/configuration and ESPHome version for each
  verified build, and any remaining diagnostics or unverified configurations.
  Identify a host or builder difference when the original environment was unavailable.
