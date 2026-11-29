# Stella export drawer

The export drawer is a native raylib overlay inside Stella's single editor window. It uses the supplied newer panel design and the existing export backend.

## Interaction and animation

- Clicking the top-bar **Export** action opens the drawer from the right.
- The drawer retains its quick ease-out open / close motion.
- Switching between **Image** and **Video** slides the content in from the direction of the selected tab, with a 200 ms quartic ease-out and a matching animated tab pill, like Transform / Colors / Media.
- The close button, Escape, and clicking outside dismiss the drawer.
- Pointer input is captured while the drawer is open or animating so the timeline underneath does not receive clicks.

## Readability and rendering

- Reference panel size is 432 × 950 logical pixels.
- Text and controls are larger than the earlier 396 × 934 version.
- Short windows retain the same readable scale and scroll vertically instead of shrinking every control.
- Export-specific rounded geometry uses higher tessellation; the application continues to use its existing 4× MSAA window setting.

## Saving

- Export does not open File Explorer or a Save As dialog.
- MP4 files are written to `%USERPROFILE%\Videos\Stella Exports` by default, with profile-root and temporary-folder fallbacks if necessary.
- The folder path is visible in the panel and can be copied using **Copy**.
- Existing filenames are preserved by automatically selecting the next available numbered filename.
- The normal Open dialogs for media import and relink are unchanged.

## Supported export options

- Video output: MP4 through the existing WGPU export path.
- Resolution: Original, 4K, 1080p, 720p, or custom dimensions.
- Frame rate: 24, 30, or 60 fps.
- Quality: Low / Medium / High / Max.
- Include timeline audio: on / off.
- Image export and WebM / GIF encoding remain unavailable until their encoders are implemented.
