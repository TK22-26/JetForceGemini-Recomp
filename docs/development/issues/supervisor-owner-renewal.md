# Supervisor could not admit an owner-approved run after shelving

**Status** Implemented locally on November 18, 2026. All 475 automation tests passed, including concurrent operator commands against an isolated ledger.

The production timing investigation had consumed all 172 attempts and 145
activity slots. Its definition still had time available. After the owner
approved a two-hour run, the trusted continuation operation rejected it
because the investigation was shelved. This blocked the ant and player
measurement before either platform could start.

Registration deliberately preserves the original investigation definition.
Continuation requires active capacity. Together these rules left no
operator entry point for a fresh, explicitly authorized run on the same
investigation. Schema 4 adds a host-issued authorization for one named job,
with an absolute expiry and durable consumption on the first lease.
Authorization preserves counters, decisions and roots. Ordinary jobs stay
subject to the original budget. Supervisor heartbeat and lease expiration
enforce the deadline after restart.

Validation covers the reported exhausted state, an unsuccessful predecessor,
duplicate and conflicting grants, a sibling job, expiry before and after
lease, retry denial and migration. The [operator instructions](../../planning/autonomy-progress-guard.md#owner-authorized-single-run-renewal)
describe issuing and auditing the grant. Older workers must finish before
upgrading their supervisor. The automation change is local to this checkout.

The production ledger was backed up and checked before migration. The first
renewal preserved the original investigation row at 172 attempts and 145
activity slots. Leasing the named timing job charged attempt 173. The
original definition and shelved state survived both operations.

That launch exposed a separate host error. The operator selected the Windows
Store Python alias. Windows process containment rejected the supervisor before
it created a worker. The ledger retained the failed attempt and graded it as
no progress. The cartridge and the recomp received no new capture from this
attempt. The maintenance supervisor's unpackaged Python passed the Windows
package identity check on this host. Launch operators should check the
selected interpreter before claiming a lease. Private evidence is held in
the maintenance run's schema 3 backup and the ground timing run's admission
receipt, process guard record and host error log.

After the owner approved a replacement, the trusted host checked the unpackaged
Python identity before opening the ledger for writes. The same production
investigation charged attempt 174. Windows confirmed both the supervisor's
process containment and the worker's membership. The worker booted the
original game in Swamp bog, captured ground telemetry in the emulator, built
the matching native logger, verified the two cartridge images and their saves
by SD readback, and armed the USB receiver.
