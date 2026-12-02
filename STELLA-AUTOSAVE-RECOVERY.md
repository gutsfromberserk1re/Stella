# Stella autosave and recovery

Stella writes a recovery snapshot every 15 seconds when no edit gesture or media-import job is in progress. It also writes a final snapshot when the application closes normally.

On Windows, the snapshot is stored at:

`%LOCALAPPDATA%\Stella\Recovery\autosave.json`

Writes go to a temporary file first, are flushed to disk, and then atomically replace the previous snapshot. An interrupted write therefore does not replace the last complete recovery point.

The snapshot contains the complete serialized timeline (clips, timing, tracks, properties, keyframes, snapping and magnetic settings), media file paths, media-folder hierarchy and assignments, playhead position, preview resolution, and preview frame rate. Media files themselves are not copied into the recovery folder.

At the next launch, Stella offers to restore the previous snapshot. Choosing **No** discards it. Choosing **Yes** restores the timeline and re-inspects media paths in the background so thumbnails, waveforms, and library metadata can be rebuilt. If a media file is unavailable, its timeline clip remains in the project and the path is retained in the recovery snapshot so it can be reconnected later.


The export drawer typography is scaled up by 25% across headings, labels, values, and action text. Text-width calculations use the same scale, so truncation and alignment remain consistent; control hitboxes and panel geometry are unchanged.


The recovery choice is shown in Stella's dark in-app modal so it follows the editor theme. Audio output recovery is separate from project recovery: on Windows, the frontend watches the default render endpoint and device-change notifications. When the selected output disappears/changes, the app stops its audio stream workers, releases cached streams, recreates the Raylib/miniaudio device, and resumes audio from the current timeline playhead. Failed device initialization is retried with a capped backoff; video/timeline transport is not reset.
