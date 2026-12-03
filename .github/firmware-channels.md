# Firmware release channels

Use `main` for development. Release tested changes from `stable`, and publish opt-in preview builds from `latest` with a `vX.Y.Z-beta.N` tag and GitHub’s pre-release flag. Use merge commits when an existing candidate tag must remain in the release branch’s history.

## First rollout

1. Build the v2.16.0-based Stable release (`v2.16.2`), the v2.17.1-based migration release (`v2.17.2`), and the first Latest preview. Use private candidate drafts to qualify the builds before tagging the final Stable and migration releases. Run **Build Release** with **publish** turned off. The workflow produces a verified `release-dist` artifact without releasing it or deploying Pages.
2. Stage the candidate manifests and binaries on a test server. A lab firmware build can override the ESPHome `firmware_channel_base` substitution with its model-specific URL. Test a clean Stable install and the upgrade from the legacy feed on an S3 and a P4 V3 running official firmware. Compare the saved layout before and after each install using the device backup API. Test migrations from custom development builds separately because their saved layouts may require unpublished firmware. Verify a reboot retains the selected channel, auto-update never rolls back to a lower version, and an attempted return to Stable with an incompatible layout keeps the installed firmware.
3. After testing, publish the verified drafts through **Build Release**. Keep `v2.17.2` available for panels that still read the legacy feed. The public installer continues to serve the pre-rollout default while the channel rollout is disabled.
4. Set the Actions repository variables `ESPCONTROL_STABLE_RELEASE`, `ESPCONTROL_LATEST_RELEASE`, and `ESPCONTROL_MIGRATION_RELEASE` to the published tags. Set `ESPCONTROL_FIRMWARE_CHANNELS_ENABLED` to `true` and run **Deploy Docs**. The workflow checks the chosen release assets and verifies the public installer, both feeds, and the old update URL.
5. Change only the variable for the channel being promoted and rerun **Deploy Docs**. Keep the migration tag pinned so panels coming back online after rollout can still install the selector. If publishing a channel fails, the last successful Pages deployment remains available.

The factory installer and native update manifest use different URLs. Preserve the v2.15.0 compatibility gateway for older firmware and avoid changing published tags or their files.
