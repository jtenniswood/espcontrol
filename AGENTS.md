# AGENTS.md

## Communication

- The user is technical but not development-oriented. Explain changes in approachable terms and avoid unnecessary implementation detail.
- Keep final updates concise: what changed, how it was checked, and what the user needs to test.

## Development workflow

- Resolve the active repository root with `git rev-parse --show-toplevel` and
  use that worktree for repository files and commands. Do not assume the main
  checkout's path; this repository is often used through linked worktrees.
- Keep changes and checks in the worktree where the task was started unless a
  workflow explicitly needs another branch or worktree.

- Treat `main` as the stable branch.
- For normal code, firmware, configuration, UI, or documentation changes, create a short-lived branch from the latest `main`.
- Use a separate git worktree for feature or fix work so multiple issues can be developed and tested at the same time without changing `main`.
- Use short, descriptive branch names like `fix-display-timeout` or `update-pr-workflow`; do not include `codex` in branch names or PR titles.
- Infer the branch name from the requested outcome unless the task is ambiguous.
- Keep each branch focused on one bug fix, feature, device change, cleanup, or documentation change.
- If a request starts to include unrelated work, keep the extra work out of the branch unless the user explicitly asks to include it.
- Commit completed changes and push the branch.
- Open a pull request marked ready for review so automated checks and review systems run, instead of merging directly to `main`.
- Leave the pull request open until the user confirms they have tested it.
- Do not close related GitHub issues until the user confirms the fix works.
- Only work directly on `main` when the user explicitly asks for it, or for a tiny emergency/documentation-only change where a PR would add no value.
- After a pull request is merged, clean up its local worktree and branch when practical.

## Device bring-up notes

- For RGB (MIPI parallel) panels, declare `byte_order` on the `display` platform to
  match how the panel latches RGB565 words. ESPHome's big-endian default arrives
  byte-swapped on some panels: white and black still look correct, but greys and
  antialiased text edges take on a green/cyan cast. LVGL follows the display setting
  automatically, so never set the byte order on the `lvgl` block instead.
- ESP32-S31 devices need `framework: type: esp-idf, version: "6.1"`; earlier framework
  versions do not know the `esp32s31` target.
- Do not set `CONFIG_LCD_RGB_ISR_IRAM_SAFE` for ESP32-S31 panel builds: with the
  IDF 6.1 preview support the IRAM-safe path faults on PSRAM cache accesses. The
  ESP32-S3 devices need the opposite, so keep the two device families separate here.
- Vendor panel pixel clocks can be marginal on real wiring. If the screen flashes at
  intervals, lower `pclk_frequency` until it is stable before changing anything else.
- Guition board definitions (https://github.com/Guition-JC/Guition) are the reference
  for Guition panel timings, touch and backlight pins.

## Pull requests

- PR descriptions should explain the purpose of the change, the practical impact, and how it was checked.
- Include clear testing notes so the user can test the branch independently of `main`.
- If firmware needs flashing, name the affected display or device in the PR body.
- Distinguish automated checks from physical device testing. A compile/build pass is not the same as user-confirmed device testing.
- Use the automated PR testing guidance as the starting point for the PR body whenever it is available.
