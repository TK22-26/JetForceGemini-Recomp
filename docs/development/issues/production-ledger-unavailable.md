# Production supervisor ledger unavailable

**STORAGE-002** · 2026-12-18 UTC · High severity for supervised work on the
Windows host. Guarded execution is available for new work. Earlier investigation
state remains unavailable.

## Evidence and impact

The checkout's private autonomy junction pointed into a missing directory on D:.
Resolving the ledger through the junction failed. A search of mounted storage
found no usable original or backup. The owner confirmed the loss. The cause of
the directory's disappearance is unknown. There is no evidence linking this to
the [earlier storage cleanup](diagnostic-storage-exhaustion.md).

## Recovery and limits

The owner authorized one replacement on the Desktop. The host enabled the
guard in the staged ledger, checked SQLite integrity, preserved the stale
junction and pointed the active junction at the verified directory. Subsequent
status checks showed the guard enabled and retained attempts, including a
failed schema check, across supervised jobs for the new GitHub #71 request.

The replacement did not recover historical roots, allowances or evidence.
Those investigations remain unavailable. Never infer a fresh budget from an
absent record. Verify the junction target, ledger and counters before work.
If a prior copy surfaces, preserve it separately for reconciliation. See the
[operating rules](../../planning/autonomy-progress-guard.md#production-ledger).
