# v1.5.1 release checks

The first CI run on draft PR #66 stopped the Linux and Windows builds and rejected several tracked files in the history check. Linux treated shadowed lambda parameters in the VI-clock regression as errors. On Windows the Debug CRT returned status 3 on abort, so the fixture missed the fatal report observed in retail builds. The history findings included updated controller artwork, synthetic instructions and RDP buffer-busy counter medians. This was a release blocker.

The VI-clock test uses distinct parameter names. The crash fixture selects the CRT fatal-report behavior before invoking abort. Each reviewed asset or source fixture is pinned to its byte length and hash. The RDP exception covers numeric fields verified in that exact evidence document. The working-tree hygiene check passed. The draft PR tracks the CI reruns and package status.

The Linux rerun reached the SI DMA reply test and flagged its literal byte-lane XOR as a possible exponentiation typo. Naming the guest reply offset keeps the native word-swapped indexing and makes the intent explicit.

The Linux build also flagged implicit integer-to-float conversions in the weapon HUD bounds, its tests and the interpolation fixtures. The corrected expressions use explicit conversions at the arithmetic boundaries.

Subsequent Linux compilation found the same implicit conversions in rain and reticle interpolation and in the audio staging position. Those conversions are now explicit. A reticle test initializes its optional origin explicitly.

The policy suite found three native headers absent from the explicit evidence-input inventory. The inventory now includes the cutscene query, rain capture and reticle capture headers. The native source closure regression passes locally.

Both Linux GCC configurations passed all 123 tests. Clang flagged a signed/unsigned addition while numbering the pressed weapon key. The key index now uses the signed result type of the bit-count operation before the existing checked-width conversion.

Clang also identified the signed loop index used to write the 40-by-40 controller texture. The row and column counters now use unsigned indices across the same fixed range.

Clang flagged unsigned distances used with signed audio sample iterators. The bounded source-history erase now converts its offset explicitly. Comparisons in the audio fixture use contiguous sample pointers. The diagnostic run collected all Clang targets. All 123 tests passed under Clang and both GCC configurations. Project validation requires the standard Clang build command, which was restored for publication.

On Windows x64, the two portability edits since the qualified regional binaries produced byte-identical output for the complete 40 × 40 controller texture and 681 blocks of clocked audio across source-history erases. The 705,992-byte comparison had SHA-256 `97165503886ac028b323f35035717cd0d4b34594c65d02355bafac4fedac28ec`.

## Intermittent Windows navigation check

The first CI run on the publication-record PR reported a sharing violation while the simulated map publisher was replacing its live JSON and the navigation reader opened that file. The rejected-landing fixture then received an I/O exception before it could assert the landing outcome. This run exercised temporary test data. Player impact has not been reproduced. The same launcher checks passed on the tagged build and on the source PR. This remains an intermittent validation limitation. [Windows launcher run](https://github.com/TK22-26/JetForceGemini-Recomp/actions/runs/46216586780/job/141201989805)

A second Windows runner reproduced the same sharing exception on the successful-landing path. The simulator used .NET File.Replace while the native snapshot writer replaces the closed temporary file using MoveFileExW. The Windows fixture now uses the native writer's replace-existing and write-through flags. The existing runner and landing assertions still exercise both navigation outcomes. This test-only change follows publication of v1.5.1. [Second Windows launcher run](https://github.com/TK22-26/JetForceGemini-Recomp/actions/runs/46216758807/job/141202572825)
