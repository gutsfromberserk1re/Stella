# Blade precision and keyframe marker fixes

## Blade / split behavior
- Blade pointer cuts are rounded to the active timeline frame grid (`gPreviewFps`).
- A half-frame guard prevents accidental zero-length/tiny edge splits.
- Timeline-core splitting no longer runs magnetic lane compaction. Splitting covers the original interval exactly and must not close unrelated gaps or shift other clips/keyframes.
- Added a regression test that splits a clip on a magnetic timeline and verifies both the original gap and unrelated clip positions remain unchanged.

## Keyframe diamonds
- Restores the original Stella cool-blue filled marker colours (normal and active).
- Keeps the slightly taller diamond proportions.
- Uses a restrained grey outline.
- Removes the dark under-stroke completely.

## Validation
- Source-level checks passed for the edited call sites and regression test presence.
- Cargo and the full Windows/Raylib build were not available in this environment, so GitHub Actions still needs to validate the complete build and execute the Rust test suite.
