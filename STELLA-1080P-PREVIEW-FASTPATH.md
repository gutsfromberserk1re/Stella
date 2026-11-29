# Stella 1080p/60 preview fast-path update

## What changed

This update targets the default, untouched 1080p clip path without reducing preview resolution, frame rate, or image quality.

### GPU compositor (`Backend/backend-ffi/src/renderer/preview.wgsl`)

- Skips per-pixel rotation trigonometry when rotation is zero.
- Skips the inverse corner-pin homography when all four distortion offsets are zero.
- Retains the first sampled RGBA value and reuses its alpha instead of sampling the source texture a second time.
- Uses uniform feature flags to skip the eight HSL hue-mask/`atan2` calculations when HSL is neutral.
- Skips the basic exposure/contrast/saturation/tonal-range stage when all those controls are neutral.
- Skips the three colour-balance luma masks when all wheels/temperature are neutral.
- Preserves the original 0..1 clamp before HSL and later effects when the basic grading stage is skipped.

### Uniform mapping (`Backend/backend-ffi/src/renderer/params.rs`)

- Reuses previously reserved uniform lanes as per-layer feature flags.
- Flags are derived from actual colour parameters, not UI selection state.
- Added unit tests for neutral flags and activation by colour adjustments.

### CPU decode conversion (`Backend/backend-ffi/src/decoder.rs`)

- Added a 1:1 YUV path that avoids constructing box-edge tables and averaging 1x1 boxes. Subsampled chroma is reused across its native luma block.
- Added 1:1 packed RGBA/BGRA/ARGB/RGB24 paths, including row-copy for already ordered RGBA.
- Avoids scanning every output pixel for opacity when the converter has already guaranteed alpha=255 (YUV and RGB24).
- Added tests for YUV sampling and packed channel order.

## What this does not change

- It does not lower the preview to 720p or use a lower-quality proxy.
- It does not change the shared WGPU preview/export shader semantics for non-neutral controls.
- It does not eliminate the WGPU CPU-readback fallback. If Stella reports `WGPU CPU readback`, the WGPU-to-CPU map/copy and the subsequent host texture upload may still be the dominant cost. That needs the current F3 timing breakdown and the `Stella WGL` startup/fallback messages to diagnose safely.
- The F3 `gpu submit` field is CPU command-submission time; it is not a GPU timestamp measurement. The async readback number is the map/readback completion latency on the fallback path.

## Validation performed here

- A numerical equivalence check compared the new 1:1 YUV path with the previous generic scaler for 20 odd/even width/height and chroma-subsampling combinations; all output RGB values matched.
- Source checks confirm the new uniform flags are populated and consumed consistently, the duplicate alpha texture sample is removed, and only three source files changed.
- Full `cargo test` / Windows GitHub Actions build was not run here because this environment has no Rust toolchain installed. Please run:

```powershell
cargo test --manifest-path Backend/Cargo.toml -p pluto-backend-ffi
```

After building, check the F3 overlay at 1080p/60 with a single untouched clip. If it still exceeds budget, capture the eight F3 rows and the DebugView/Visual Studio Output lines beginning with `Stella WGL`; those determine whether the remaining time is decode/transfer/conversion, GPU readback, or the WGL shared-texture path.
