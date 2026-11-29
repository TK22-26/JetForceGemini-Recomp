# GH-053: [Proposal] With Modern Controls a toggle for free movement (like with Classic) with a button press

Status: owner-approved optional Toggle movement action released in v1.5.0; approved reply posted and GitHub issue closed November 9, with reopening offered if it does not work as expected. Regional/device coverage unspecified.

Source: [[Proposal] With Modern Controls a toggle for free movement (like with Classic) with a button press](https://github.com/TK22-26/JetForceGemini-Recomp/issues/53). Evidence snapshot retained privately in D:/JFG-private/remaining-gh-issues-20261027/github-issues.json.

## Current resolution

[v1.5.0](https://github.com/TK22-26/JetForceGemini-Recomp/releases/tag/v1.5.0)
includes **Toggle movement**, assignable in Modern Controls and unbound by
default. It switches between strafing and free movement; holding Aim temporarily
restores Modern strafing. The existing exclusions for race and Floyd contexts
remain in place.

On November 9 the owner approved the public reply and closure. The
[posted reply](https://github.com/TK22-26/JetForceGemini-Recomp/issues/53#issuecomment-6734879531)
explains binding the action, its default and its Aim behavior. GitHub closure
was verified; the reporter was invited to comment if it does not work as expected,
and the owner will reopen it. Prior owner acceptance and configuration, UI and
movement checks retain their scope; no new region, device or gameplay verification
is inferred. Earlier unreleased and pending-approval entries below are historical.

## Reported symptoms and reproduction

### Problem or goal

With modern controls there are only strafe movement controls, i thought a good idea would be to have a toggle with a button press that switches on the left stick between strafe movement and free 360 movement like with the classic control scheme while still retaining the rest of the modern controls, like you automatically have strafe controls when aiming while in the toggled free 360 movement mode.

### Proposed change

This toggle option could help with platforming sections and make those easier with modern controls.

### How could we verify it?

_No response_

## Scope and evidence

Local owner-authorized batch: add bindable strafe/free movement toggle. Preserve existing approved fixes, user profiles and ROMs. No GitHub posting or issue changes. A reported symptom is not yet a confirmed cause. Attempts, results, final remedy and verification limits will be recorded here.

## October 27 candidate

Added bindable Toggle movement action (unbound by default). It switches between the existing strafe scheme and native turning locomotion with independent Modern look; Aim temporarily strafes. Preference survives focus/menu suspension and is explicitly recorded in input replay bit 0x20.

Implementation candidate; validation pending. No release or GitHub changes.

## October 27 local candidate

Modern controls now offer Free movement by default and a bindable Movement toggle action (unbound initially). Free movement retains the native body's movement/turning while the Modern camera remains independently adjustable. Holding Aim uses the existing Modern aiming path. Race and Floyd contexts are excluded. Focus loss preserves the chosen mode; the replay format records it explicitly. Profiles migrate through schema v8 with prior defaults and bindings preserved.

Component/configuration tests, the 1,015-check native UI suite, and normal Play comparisons passed. With the same input timeline, each mode produced 530 ordinary movement updates and 180 Aim updates. Strafe body/view remained aligned; free movement differed in 485 ordinary updates and returned to alignment for all 180 Aim updates. Both runs exited cleanly. This verifies native behavior and transitions, not broad campaign compatibility or the owner's final visual approval.

Private evidence: remaining-gh-issues-20261027/movement-aim-024-analysis.json and the underlying gameplay/replay traces. The first UI test exposed an identifier collision with existing directional-key controls; the new setting now has its own nonoverlapping identifier.

## November 8 owner acceptance

The owner confirms that #53 and #55 were already tested and approved as optional
Advanced control options. Record this existing acceptance; do not ask for repeat
manual sign-off. The confirmation does not enumerate ROM regions or input devices.
Earlier pending-review statements are historical. No release or GitHub closure
is implied.
