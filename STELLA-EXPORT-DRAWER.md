# Stella export drawer

The supplied standalone `export_panel.c` mockup has been adapted into Stella's existing single-window UI as a native raylib overlay.

## Interaction

- Clicking the top-bar **Export** button opens the drawer from the right.
- The position uses an exponential ease-out (`1 - exp(-22 * dt)`), giving a quick slide of roughly 0.18–0.22 seconds at normal frame rates.
- The close button, Escape, and clicking outside the drawer close it with the same animation.
- Pointer input is captured while the drawer is open or animating, preventing clicks from reaching the editor underneath.

## Supported export options

- Video output: MP4 / H.264 through the existing WGPU export path.
- Resolution: Original (1920×1080), 4K, 1080p, 720p, or custom dimensions. Custom dimensions are bounded to 320–3840 wide and 180–2160 high, matching backend limits.
- Frame rate: 24, 30, or 60 fps.
- Quality: Low / Medium / High / Max mapped to H.264 CRF 28 / 23 / 18 / 15.
- Include timeline audio: on/off.
- The filename and destination are selected with the native Save dialog after clicking **Export video**.

Image export and WebM/GIF encoding are shown as unavailable. The current backend does not implement those output formats, so the panel does not pretend they work.

The new `quality` and `includeAudio` request fields are optional in the Rust backend. Requests from older frontends keep the previous behavior (High / audio included).

## Files changed

- `Frontend/core.h`: drawer open state and keyboard capture.
- `Frontend/backend_bridge.h`: open the drawer from the top bar and submit configured MP4 exports.
- `Frontend/export_panel.h`: new animated export drawer.
- `Frontend/main.c`: input capture, animation update, and overlay rendering.
- `Backend/backend-ffi/src/lib.rs`: honor export quality and audio settings.

## Validation

The new export drawer header passed an isolated GCC C11 syntax check using stubs for Stella's shared drawing/runtime functions. A full Stella/MSYS2 build and Rust test run were not available in this environment because the Rust toolchain and project build dependencies are not installed here. Run the repository's existing GitHub Actions workflow to validate the integrated Windows build.
