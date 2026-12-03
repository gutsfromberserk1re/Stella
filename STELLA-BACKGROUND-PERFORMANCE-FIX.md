# Background and minimized-window performance adjustments

This patch reduces unnecessary UI and GPU work while Stella is not the foreground app.

## Frontend (`Frontend/main.c`)

- Foreground mode keeps the existing VSync-driven frame rate.
- Unfocused mode is capped at 15 FPS.
- Minimized mode is capped at 10 FPS and skips Clay layout construction, preview scheduling, and UI rendering.
- The minimized loop still runs `BeginDrawing`/`EndDrawing` so raylib continues pumping window events and can detect restore events.
- Backend polling, autosave, transcription-result handling, audio monitoring/playback timing, and text auto-update continue while minimized.
- Returning to the foreground marks the preview dirty so Stella requests a fresh frame.

## WGPU (`Backend/backend-ffi/src/renderer/wgpu_renderer.rs`)

- The readback poller no longer calls `Device::poll` on idle D3D12/Vulkan/GL backends.
- It sleeps for 8 ms when no readback is pending and polls every 2 ms only while a map callback is outstanding.
- The previous long busy-poll burst was removed so a stalled/sleeping GPU cannot hold the poller in a near-continuous polling loop.

## Verification

The source changes were inspected and the ZIP archive integrity was checked. A Windows/MSYS2 + Rust build was not run in this environment. These changes reduce background workload; they do not by themselves prove the original crash's root cause. If Stella still crashes, the Windows Reliability Monitor exception details or the faulting-module name are needed to identify the failing subsystem.
