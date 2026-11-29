# Stella export panel polish and save-flow update

This update keeps the newer Image / Video export panel inside Stella's existing native raylib overlay and improves its scale, tab animation, and edge quality.

## Visual changes

- Panel reference size increased from 396 × 934 to **432 × 950**.
- The scale now follows available window width; shorter windows scroll vertically instead of shrinking text and controls.
- Increased type sizes across headings, format tabs, option selectors, captions, dimension fields, filename, folder path, summary, and Export button.
- Enlarged the segmented controls, toggles, resolution fields, icons, and Export button to match the larger typography.
- The export panel uses denser rounded-corner geometry; Stella's existing 4× MSAA remains enabled.

## Tab animation

- Image / Video active pill eases smoothly between tabs.
- The panel content slides from the direction of the newly selected tab, using the same **200 ms ease-out quartic** timing and 36 px travel used by Transform / Colors / Media.
- Format-card height and the cards below it animate with the tab change instead of jumping vertically.

## Save behavior

- Removed the export folder browser and the Windows Save As dialog from the export path.
- Exports are written directly to `%USERPROFILE%\Videos\Stella Exports` by default; if that directory cannot be created, Stella falls back to `%USERPROFILE%\Stella Exports`, then the system temporary directory.
- The Save to card shows the active destination. Its **Copy** action copies the folder path to the clipboard without opening File Explorer.
- Existing filenames are never silently overwritten: Stella automatically appends ` (2)`, ` (3)`, and so on when a filename already exists.
- Media import and relink still use their normal Open File dialogs; only the export-save flow is dialog-free.

## Existing behavior retained

- Export drawer still slides in from the right and closes with the close button, Escape, or an outside click.
- Video settings remain wired to the existing MP4 backend: resolution, FPS, quality, and include-audio.
- Image, WebM, and GIF export remain visibly unavailable until their encoders are implemented.

## Files changed

- `Frontend/export_panel.h`: panel sizing, typography, smoother panel-only rounded geometry, 200 ms tab slide and active-pill animation, default destination and Copy action.
- `Frontend/backend_bridge.h`: direct MP4 output path creation, filename sanitization, and collision-safe numbering; removes Save As UI from export.

## Validation

- Export panel header passed isolated GCC C99 syntax checks with both non-Windows and mocked Windows API paths.
- The modified Windows export-submit function passed an isolated GCC C99 syntax check with mocked Win32 APIs.
- The full Stella Windows/MSYS2 workflow was not run in this environment. Run GitHub Actions to validate the complete application and Rust backend together.
