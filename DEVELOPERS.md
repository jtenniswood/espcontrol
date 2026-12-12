# Developing EspControl

For contribution guidance, see [Contributing](https://espcontrol.app/reference/contributing).
The project check suite can be run with `npm run check:ci`.
Before pushing, use `npm run prepare:ci` to install locked dependencies,
regenerate derived files, and run the firmware and editor CI checks.

Run the public site and browser installer checks in [espcontrol-docs](https://github.com/jtenniswood/espcontrol-docs). To validate changes to the legacy Pages redirects here, run `npm run docs:build` and then `python3 scripts/redirect_published_docs.py docs/.vitepress/dist`.

For documentation images, see [how to capture the physical 4-inch S3 screen](screen-captures/README.md).
