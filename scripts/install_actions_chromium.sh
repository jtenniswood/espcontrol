#!/usr/bin/env bash
set -euo pipefail

# The lockfile selects the Playwright and Chromium revisions. The CLI uses
# PLAYWRIGHT_BROWSERS_PATH when supplied, or its normal per-user cache.
npx --no-install playwright install chromium

can_launch_chromium() {
  node <<'JS'
const { chromium } = require('playwright');
(async () => {
  const browser = await chromium.launch();
  await browser.close();
})().catch(error => {
  console.error(error.message);
  process.exitCode = 1;
});
JS
}

# Skip the package manager on hosts that can already launch the pinned browser.
if ! can_launch_chromium; then
  (
    flock 9
    if ! can_launch_chromium; then
      npx --no-install playwright install-deps chromium
      can_launch_chromium
    fi
  ) 9>/tmp/espcontrol-playwright-deps.lock
fi
