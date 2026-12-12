---
name: stage-firmware-channel
description: Prepare or explain how to prepare a verified Stable, Latest or Nightly package from an existing EspControl GitHub release. Use when the user asks to stage a firmware channel or to set a published tag to Stable, Latest or Nightly for a future rollout.
---

# Stage an EspControl firmware channel

Use the published release tag the user specifies or the unambiguous tag already under discussion. Ask for a tag when neither is available. Use `stable` by default and `latest` when requested. Stable requires a published full release. Latest accepts published full releases and non-nightly prereleases. Use `nightly` only for published `v0.0.0-nightly.*` prereleases. The Nightly Firmware workflow checks main at 02:00 UTC and skips already released commits.

For a how-to question, explain the steps and check whether **Prepare Firmware Channel** is available on `main`. For a staging request, check the release and workflow, then dispatch the workflow:

```bash
gh release view "$release_tag" --repo jtenniswood/espcontrol --json tagName,isDraft,isPrerelease
gh workflow view firmware-channel.yml --repo jtenniswood/espcontrol --ref main --yaml
gh workflow run firmware-channel.yml --repo jtenniswood/espcontrol --ref main \
  -f channel="$channel" -f release_tag="$release_tag"
```

Use the returned run URL to identify the run. Watch it with `gh run watch <run-id> --repo jtenniswood/espcontrol --exit-status`. After it succeeds, check the artifact names with `gh api "repos/jtenniswood/espcontrol/actions/runs/$run_id/artifacts" --jq '.artifacts[].name'`. Report the run link and the verified `firmware-<channel>-<tag>` artifact. If the run fails, report the failing step.

Before the workflow is on `main`, a checkout containing the staging script can prepare and verify the same files locally:

```bash
output_root="$(mktemp -d)"
python3 -B scripts/stage_firmware_channel.py --repo jtenniswood/espcontrol \
  --channel "$channel" --tag "$release_tag" \
  --output "$output_root/firmware-$channel-$release_tag"
```

Report the local output path when using the fallback. Treat the verified staging artifact as the completion condition. Publishing, changing live update feeds, and flashing devices are separate tasks.
