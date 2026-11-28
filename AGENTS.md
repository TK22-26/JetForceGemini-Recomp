# Persistent autonomy requirements

The user requires the production anti-stall guard to remain enabled at all
times, including after context compaction, session restart, and Goal resume.

- Before autonomous investigation execution, verify the production ledger's
  guard is enabled and recover its existing investigation state and budget.
- Run autonomous investigation jobs through the guarded supervisor. Foreground
  orchestration and read-only status checks are not substitutes for guarded
  experiment, build, replay, or coding-worker execution.
- Never disable the production guard, reset its counters, rename/re-root the
  same investigation for a fresh allowance, or bypass a denial with direct
  execution. Report an exhausted investigation or blocker and stop that work.
- When the owner explicitly authorizes another named job on a shelved
  investigation, the trusted host can use the documented `--renew-once` command
  on the original investigation. Bind it to the approved deadline and run
  it through the supervisor. A restart or repeated request for the same
  authorization cannot extend the deadline or create another attempt.
- Keep this requirement in every compaction/handoff summary. A Codex Goal
  resume does not reset project budgets or override supervisor decisions.
- Guard-disabled tests may use isolated fixture ledgers only, never the
  operational ledger. Preserve evidence and existing user changes.

Implementation and limits: docs/planning/autonomy-progress-guard.md.

# Upstream reference knowledge

For upstream dependency updates or overlay, controller/save, camera, and
audio investigations, consult [the pinned reference review](docs/upstream/reference-review-2026-10-01.md)
and [reference catalog](docs/upstream/reference-catalog.json). The catalog
separates existing behavior, source observations, and unvalidated work
items. It does not authorize runtime changes, reopen shelved investigations,
or replace the production guard requirements above.

# Maintainer Git identity

For owner-authorized commits in this checkout, use `TK22-26` with
`254768757+TK22-26@users.noreply.github.com` for the author and committer.
Keep commit timestamps in UTC for the existing public metadata policy.
The old generic maintainer identity is accepted only for preserved history;
do not choose it for new maintainer commits or rewrite existing history.

# Persistent issue documentation

For every future bug report, discovered regression or significant limitation,
create or update a record in [docs/development/issues](docs/development/issues/README.md)
while the work proceeds. This is an owner-requested persistent practice, including
across compaction, session restart and handoff.

- Record symptoms, reproduction, affected build/profile, severity, evidence,
  hypotheses, attempted remedies and results, including informative failures.
- Distinguish open work, candidate changes, test verification, pending live
  verification and released resolutions. Never treat a build or partial
  improvement as a completed fix.
- Record the actual final cause and remedy, validation and remaining limits;
  link source, existing feature/fix notes and real commit/release when available.
- Update the issue index and relevant known-issues/feature notes as status changes.
  Preserve existing historical evidence by linking it; do not invent retrospective
  verification or publish ROMs, generated game code or personal save data.
- Record transferable lessons and compatibility implications for future changes.
  Keep this practice in compaction/handoff summaries. It does not override the
  production guard, reopen shelved investigations, or authorize extra execution.

# Automated game audio

The owner requires future automated game sessions to be muted by default.
Pass `JFG_MASTER_VOLUME_CONFIG` pointing to a private test-only `audio.ini`
containing `version=1`, `volume=100` and `muted=1` on separate lines, with a
final newline. Keep audio processing and diagnostic counters enabled. Do not
change system volume, the owner's profiles or manual-testing audio settings.

The owner will report audible issues found during manual testing. Retain
underrun counters as observations; do not pursue further underrun remediation
without an audible report or new authorization. Preserve this preference
through compaction and handoff.
