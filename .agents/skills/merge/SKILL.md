---
name: merge
description: >-
  Prepare and merge a specific EspControl pull request by addressing remaining
  review feedback, resolving conflicts with main, and merging only when required
  reviews and checks are clear. Use when the user says "/merge" or asks to get a
  pull request ready and merge it.
---

# /merge

## Goal

Take one identified pull request through the repository's final review and
conflict-resolution workflows, then merge it when GitHub reports that it is
ready. Invoking this skill authorizes the merge attempt for that pull request;
it does not authorize bypassing protections, merging unrelated work, closing
issues, or claiming that physical device testing occurred. An explicit request
from the repository owner to "just merge it" waives only manual testing of the
PR's firmware image, including any build or flash done solely for that test.
Follow every other merge step and run all other applicable checks and tests.
A normal request to merge, including `/merge` on its own, still requires the
usual testing confirmation.

## Workflow

### 1. Identify One Pull Request

Use the PR number or URL supplied by the user or the single PR clearly
identified by the current chat. If there is not exactly one PR with confidence,
stop and ask for its number or URL. Do not select one by recency, branch, or the
open PR list.

Record the PR's URL, title, base and head branches, draft state, review decision,
merge state, and checks. Keep the same PR number through every stage below.

### 2. Clear Review Feedback

Read and follow [the `pr-review` skill](../pr-review/SKILL.md) completely for the
identified PR. Address and push all actionable unresolved feedback and resolve
only the threads that were actually addressed.

Do not continue toward merge if actionable feedback remains, a requested change
is intentionally left open, or the review workflow cannot safely complete.
Report what blocks the merge instead.

### 3. Update the Branch and Resolve Conflicts

After review feedback is clear, read and follow [the `resolve-pr-conflicts`
skill](../resolve-pr-conflicts/SKILL.md) completely for the same PR. Bring the
latest base branch into the PR branch and resolve any conflicts, preserving both
the PR's intent and newer base-branch changes. Push the result.

The nested skill normally leaves a PR open; for this `/merge` workflow, continue
to the readiness gate below because the user explicitly requested a merge.

If the source branch cannot be updated, the conflict resolution is uncertain,
or a replacement PR would be required, stop without merging and explain the
next action needed.

### 4. Recheck Merge Readiness

After every review fix, conflict resolution, base-branch update, and other push
is complete, record any explicit firmware image testing waiver in the PR's
testing notes. Keep the testing guidance and any affected device details
available.

Refresh GitHub state and record the current head as the candidate head SHA.
Wait for checks for that exact commit, including PR Process after any
description edit. Before merging, require all of the following for the
candidate head:

- the PR is open and not a draft;
- the candidate head contains the latest base branch tip, verified by fetching
  the base ref and running `git merge-base --is-ancestor <base-sha> <candidate-head-sha>`;
- GitHub reports it mergeable with no conflicts;
- no actionable unresolved review threads or change requests remain;
- all required reviews and required status checks have passed;
- the user has explicitly confirmed all applicable manual testing on the candidate
  head after the last head-changing push, with only firmware image testing
  exempted when the repository owner explicitly waived it for this PR;
- branch protection does not report another unmet requirement.

Run any focused local check required by the two nested skills. Do not treat a
local build as physical device testing, and do not waive a required check
because a similar local command passed.

If required testing is still unconfirmed, prepare the PR as far as possible,
leave it open, and ask the user to test it. Any later head-changing push
invalidates the readiness result and any prior testing confirmation. Repeat
this step for the new candidate head. An explicit firmware image testing waiver
covers review fixes and base-branch updates made during the same merge attempt
for the same PR. Get fresh authorization if its scope materially changes.
Require the owner's explicit request in the current merge attempt.

When a checklist PR with a waiver is otherwise ready to merge, select
"Ready to merge with firmware image testing waived by the repository owner."
as its sole PR status and wait for PR Process to pass after that edit.

If the base tip has advanced or GitHub reports conflicts, return to step 3 and
repeat the readiness checks. If GitHub is still calculating mergeability,
refresh briefly. If checks are pending, wait for them rather than enabling auto-merge. If any gate fails, leave
the PR open and report the exact blocker with links where possible. Never use an
administrator override or otherwise bypass branch protection.

### 5. Merge

Refresh the PR and fetch the base branch again immediately before merging. If
the base tip is no longer an ancestor of the current PR head or GitHub reports
conflicts, return to step 3 to update the branch and repeat the readiness checks.
If the head SHA changed, validate the new head in step 4. Merge the identified
PR once GitHub confirms it is still mergeable and the validated head is current.
Use the repository's established merge method, preferring squash when no clear
convention is available. Bind the merge to the unchanged candidate head SHA so
it fails safely if another commit arrives. Prefer GitHub connector tools when
available and pass their expected-head equivalent; otherwise use
`gh pr merge <number> --squash --match-head-commit <candidate-head-sha>` (or the
established method's equivalent).

Do not delete the source branch or close linked issues as part of this skill.
After the command returns, refresh the PR. If GitHub placed it in a merge queue,
monitor the queued PR at reasonable intervals until GitHub reports it merged or
reports that it left the queue without merging. Do not treat queue admission as
success, and do not stop merely because the PR remains open while queued. If it
leaves the queue without merging, report the rejection or failed requirement
and leave the PR open. Otherwise, verify that GitHub reports the PR as merged. A
successful command or queue admission alone is not sufficient confirmation.

## Final Update

Keep the result concise and include:

- the PR number, title, and URL;
- review feedback addressed or confirmation that none remained;
- conflict/base-branch update performed;
- final checks, review state, and whether firmware image testing was waived;
- the verified merge result, or the precise blocker if it stayed open.
