/* Timeline panel. */
/* ------------------------------------------------------------------ */
/* Rust-backed timeline and editing controls                            */
/* ------------------------------------------------------------------ */
static float TimelinePps(void) { return TimelinePixelsPerSecond(); }
#define TIMELINE_LANE_MIN 56.f
#define TIMELINE_LANE_MAX 80.f
static void TimelineZoomAroundPlayhead(float requestedZoom) {
    const float nextZoom = Clampf(requestedZoom, .35f, 4.f);
    Clay_BoundingBox ruler = Clay_GetElementData(CLAY_ID("Ruler")).boundingBox;
    Clay_BoundingBox timeline = Clay_GetElementData(CLAY_ID("Timeline")).boundingBox;
    float originX = ruler.width > 0.f ? ruler.x :
        timeline.width > 1.f ? timeline.x + 60.f :
        ruler.width > 0.f ? ruler.x : gTimelineRulerOriginX;
    if (originX < 0.f) { gTimelineZoom = nextZoom; return; }
    float playheadX = originX + gTimelinePan + gPlayhead * TimelinePps();
    gTimelineZoom = nextZoom;
    gTimelinePan = fminf(0.f, playheadX - originX - gPlayhead * TimelinePps());
}

static bool TimelineHasSubtitles(void) {
    for (int i = 0; i < gTimelineClipCount; i++) if (gTimelineClips[i].isSubtitle) return true;
    return false;
}
static float gTimelineLaneHeight = TIMELINE_LANE_MIN;

/* Track rows animate independently. A row remains in the Clay layout while it
   is fading out, so the rows below it do not jump when a clip is removed. */
static float gTimelineTrackVis[TIMELINE_MAX_VIDEO_TRACKS] = {1.f};
static bool gTimelineTrackWanted[TIMELINE_MAX_VIDEO_TRACKS] = {true};
static int gTimelineDragTargetTrack = -1;
typedef struct TimelineSnapPoint { float time; int clipIndex; } TimelineSnapPoint;
static TimelineSnapPoint gTimelineSnapPoints[MAX_TIMELINE_CLIPS * 2];
static int gTimelineSnapPointCount;
static bool gTimelineSnapCacheValid;
/* Magnetic ripple edits are committed in Rust; animate the resulting video
   lane movement locally so clips visibly glide into the newly closed gap. */
static char gTimelineMotionIds[MAX_TIMELINE_CLIPS][64];
static float gTimelineMotionStarts[MAX_TIMELINE_CLIPS];
static bool gTimelineMotionReady[MAX_TIMELINE_CLIPS];

static void TimelineTickClipMotion(void) {
    float blend = 1.f - expf(-20.f * fmaxf(0.f, gDt));
    for (int i = 0; i < gTimelineClipCount; i++) {
        TimelineClipUi *clip = &gTimelineClips[i];
        if (!gTimelineMotionReady[i] || strcmp(gTimelineMotionIds[i], clip->id) != 0) {
            strncpy(gTimelineMotionIds[i], clip->id, sizeof(gTimelineMotionIds[i]) - 1);
            gTimelineMotionIds[i][sizeof(gTimelineMotionIds[i]) - 1] = 0;
            gTimelineMotionStarts[i] = clip->start;
            gTimelineMotionReady[i] = true;
            continue;
        }
        float delta = clip->start - gTimelineMotionStarts[i];
        gTimelineMotionStarts[i] += delta * blend;
        if (fabsf(delta) < .001f) gTimelineMotionStarts[i] = clip->start;
    }
}

static float TimelineDisplayStart(int index) {
    if (index < 0 || index >= gTimelineClipCount || !gTimelineMotionReady[index] ||
        strcmp(gTimelineMotionIds[index], gTimelineClips[index].id) != 0)
        return index >= 0 && index < gTimelineClipCount ? gTimelineClips[index].start : 0.f;
    return gTimelineMotionStarts[index];
}

static bool TimelineTrackIsVideo(int track) { return track >= 0 && track < TIMELINE_MAX_VIDEO_TRACKS; }
static bool TimelineTrackIsAudio(int track) { return track >= TIMELINE_MAX_VIDEO_TRACKS && track < TIMELINE_MAX_VIDEO_TRACKS + TIMELINE_MAX_AUDIO_TRACKS; }
static bool TimelineClipNeedsRelink(const TimelineClipUi *clip);
static int TimelineTrackUnderPointer(void);
static int TimelineTrackUnderPointerForDrag(void);
static float gTimelineLastRevealY = -1.f;
static bool gTimelineWasDraggingVideo;
static float gTimelineLastAudioRevealY = -1.f;
static bool gTimelineWasDraggingAudio;
static double gLastPointerCutAt;
static float gLastPointerCutTime;
static int gLastPointerCutTrack = -1;

static bool TimelineVideoTrackIsVisible(int track) {
    for (int i = 0; i < gTimelineVideoTracks; i++)
        if (gTimelineVideoTrackIds[i] == track) return true;
    return false;
}

static void TimelineAddVisibleVideoTrack(int track) {
    if (track < 0 || track >= TIMELINE_MAX_VIDEO_TRACKS || TimelineVideoTrackIsVisible(track) || gTimelineVideoTracks >= TIMELINE_MAX_VIDEO_TRACKS) return;
    /* Higher-numbered video layers sit above V1. Keeping the list in
       descending order also means a newly revealed layer is inserted at the
       top, exactly where an upward drag expects the next lane to appear. */
    int insert = gTimelineVideoTracks;
    while (insert > 0 && gTimelineVideoTrackIds[insert - 1] < track) {
        gTimelineVideoTrackIds[insert] = gTimelineVideoTrackIds[insert - 1];
        insert--;
    }
    gTimelineVideoTrackIds[insert] = track;
    gTimelineVideoTracks++;
}

static void TimelineRebuildVisibleVideoTracks(void) {
    /* V1 is permanent. Other video rows are wanted while occupied or while a
       drag is temporarily exposing them. Rows already fading out stay mounted
       until their visibility reaches zero. This avoids a one-frame layout pop. */
    bool wanted[TIMELINE_MAX_VIDEO_TRACKS] = {true};
    for (int i = 0; i < gTimelineClipCount; i++) {
        int track = gTimelineClips[i].track;
        if (!gTimelineClips[i].isSubtitle && TimelineTrackIsVideo(track)) wanted[track] = true;
    }
    if (gTimelinePendingVideoTrack >= 1) {
        int last = gTimelinePendingVideoTrack < TIMELINE_MAX_VIDEO_TRACKS - 1 ? gTimelinePendingVideoTrack : TIMELINE_MAX_VIDEO_TRACKS - 1;
        for (int track = 1; track <= last; track++) wanted[track] = true;
    }
    for (int track = 0; track < TIMELINE_MAX_VIDEO_TRACKS; track++) gTimelineTrackWanted[track] = wanted[track];

    gTimelineVideoTracks = 0;
    for (int track = TIMELINE_MAX_VIDEO_TRACKS - 1; track >= 0; track--) {
        if (wanted[track] || gTimelineTrackVis[track] > 0.001f)
            TimelineAddVisibleVideoTrack(track);
    }
}

static void TimelineUpdateTrackVisibility(void) {
    const float dt = fminf(fmaxf(gDt, 0.f), 0.05f);
    const float k = 1.f - expf(-24.f * dt);
    for (int track = 0; track < TIMELINE_MAX_VIDEO_TRACKS; track++) {
        float target = gTimelineTrackWanted[track] ? 1.f : 0.f;
        float delta = target - gTimelineTrackVis[track];
        if (fabsf(delta) < 0.002f) {
            gTimelineTrackVis[track] = target;
        } else {
            gTimelineTrackVis[track] += delta * k;
        }
    }
}

/* Audio lanes mirror the video rows, but grow downwards and stay completely
   hidden until an audio clip exists or an audio drag is entering the timeline. */
static void TimelineRebuildVisibleAudioTracks(void) {
    int highestWanted = -1;
    for (int i = 0; i < gTimelineClipCount; i++) {
        int track = gTimelineClips[i].track;
        if (TimelineTrackIsAudio(track)) {
            int lane = track - TIMELINE_MAX_VIDEO_TRACKS;
            if (lane > highestWanted) highestWanted = lane;
        }
    }
    if (gTimelinePendingAudioTrack >= TIMELINE_MAX_VIDEO_TRACKS) {
        int pending = gTimelinePendingAudioTrack - TIMELINE_MAX_VIDEO_TRACKS;
        if (pending >= TIMELINE_MAX_AUDIO_TRACKS) pending = TIMELINE_MAX_AUDIO_TRACKS - 1;
        if (pending > highestWanted) highestWanted = pending;
    }

    /* Audio lanes form a continuous stack: when A3 is occupied, A1 and A2
       remain available as empty lanes rather than leaving a visual hole. */
    bool wanted[TIMELINE_MAX_AUDIO_TRACKS] = {false};
    for (int i = 0; i <= highestWanted && i < TIMELINE_MAX_AUDIO_TRACKS; i++)
        wanted[i] = true;
    for (int i = 0; i < TIMELINE_MAX_AUDIO_TRACKS; i++)
        gTimelineAudioTrackWanted[i] = wanted[i];

    gTimelineAudioTracks = 0;
    for (int i = 0; i < TIMELINE_MAX_AUDIO_TRACKS; i++) {
        if (wanted[i] || gTimelineAudioTrackVis[i] > 0.001f)
            gTimelineAudioTracks = i + 1;
    }
}

static void TimelineUpdateAudioTrackVisibility(void) {
    const float dt = fminf(fmaxf(gDt, 0.f), 0.05f);
    const float k = 1.f - expf(-24.f * dt);
    for (int i = 0; i < TIMELINE_MAX_AUDIO_TRACKS; i++) {
        float target = gTimelineAudioTrackWanted[i] ? 1.f : 0.f;
        float delta = target - gTimelineAudioTrackVis[i];
        if (fabsf(delta) < 0.002f) gTimelineAudioTrackVis[i] = target;
        else gTimelineAudioTrackVis[i] += delta * k;
    }
}

static void TimelineExpandAudioTracksForDrag(void) {
    bool draggingAudio = false;
    int sourceTrack = -1;
    if (gClipDragIndex >= 0 && gClipDragMoved && gClipDragIndex < gTimelineClipCount &&
        TimelineTrackIsAudio(gClipDragTrack)) {
        draggingAudio = true;
        sourceTrack = gClipDragTrack;
    } else if (gMediaDragIndex >= 0 && gMediaDragIndex < gImportedCount &&
               strcmp(gImported[gMediaDragIndex].kind, "audio") == 0) {
        draggingAudio = true;
    }

    bool draggingAny = (gClipDragIndex >= 0 && gClipDragMoved) || gMediaDragIndex >= 0;
    if (!draggingAny || (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) &&
                         !IsMouseButtonReleased(MOUSE_BUTTON_LEFT))) {
        gTimelineWasDraggingAudio = false;
        gTimelineLastAudioRevealY = -1.f;
        gTimelinePendingAudioTrack = -1;
        return;
    }
    if (!draggingAudio) {
        gTimelineWasDraggingAudio = false;
        gTimelineLastAudioRevealY = -1.f;
        return;
    }

    Vector2 mouse = GetMousePosition();
    Clay_BoundingBox viewport = Clay_GetElementData(CLAY_ID("TrackViewport")).boundingBox;
    bool inside = viewport.width > 0.f && CheckCollisionPointRec(mouse,
        (Rectangle){viewport.x, viewport.y, viewport.width, viewport.height});
    if (!gTimelineWasDraggingAudio) {
        gTimelineLastAudioRevealY = sourceTrack >= 0 ? mouse.y + 12.f
            : (viewport.y > 0.f ? viewport.y : mouse.y);
    }
    gTimelineWasDraggingAudio = true;

    /* Reveal A1 when an audio asset first enters the track viewport. It becomes
       a real drop target immediately, even while its row is animating in. */
    if (inside && gTimelinePendingAudioTrack < TIMELINE_MAX_VIDEO_TRACKS)
        gTimelinePendingAudioTrack = TIMELINE_MAX_VIDEO_TRACKS;

    int hovered = TimelineTrackUnderPointerForDrag();
    if (TimelineTrackIsAudio(hovered) && hovered > gTimelinePendingAudioTrack)
        gTimelinePendingAudioTrack = hovered;

    /* Audio layers expand downward one row at a time. The user can drag below
       the last visible row to reveal the next lane, without opening all six. */
    if (inside && gTimelineAudioTracks > 0 && gTimelineAudioTracks < TIMELINE_MAX_AUDIO_TRACKS) {
        int lastTrack = TIMELINE_MAX_VIDEO_TRACKS + gTimelineAudioTracks - 1;
        Clay_BoundingBox last = Clay_GetElementData(CLAY_IDI("TrackLane", lastTrack)).boundingBox;
        if (last.height > 0.f && mouse.y >= last.y + last.height - 5.f &&
            mouse.y <= last.y + last.height + 34.f && mouse.y >= gTimelineLastAudioRevealY) {
            int next = lastTrack + 1;
            if (next > gTimelinePendingAudioTrack) gTimelinePendingAudioTrack = next;
            gTimelineLastAudioRevealY = mouse.y + 12.f;
        }
    }
}

static void TimelineExpandVideoTracksForDrag(void) {
    bool draggingVideo = false;
    int sourceTrack = -1;
    if (gClipDragIndex >= 0 && gClipDragMoved && gClipDragIndex < gTimelineClipCount &&
        TimelineTrackIsVideo(gClipDragTrack)) {
        draggingVideo = true;
        sourceTrack = gClipDragTrack;
    } else if (gMediaDragIndex >= 0 && gMediaDragIndex < gImportedCount &&
               strcmp(gImported[gMediaDragIndex].kind, "audio") != 0) {
        draggingVideo = true;
    }
    bool draggingAny = draggingVideo ||
        (gClipDragIndex >= 0 && gClipDragMoved && gClipDragIndex < gTimelineClipCount) ||
        (gMediaDragIndex >= 0 && gMediaDragIndex < gImportedCount);
    if (!draggingAny || (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) &&
                         !IsMouseButtonReleased(MOUSE_BUTTON_LEFT))) {
        gTimelineWasDraggingVideo = false;
        gTimelineLastRevealY = -1.f;
        gTimelineDragTargetTrack = -1;
        return;
    }
    if (!draggingVideo) {
        /* Audio drags use the same stable lane targeting, but do not reveal
           video rows. The target is refreshed by the drag hit-test below. */
        gTimelineWasDraggingVideo = false;
        gTimelineLastRevealY = -1.f;
        return;
    }

    Vector2 mouse = GetMousePosition();
    if (!gTimelineWasDraggingVideo) {
        int highestAtStart = 0;
        for (int i = 0; i < gTimelineVideoTracks; i++) {
            int track = gTimelineVideoTrackIds[i];
            if ((gTimelineTrackWanted[track] || gTimelineTrackVis[track] >= 0.18f) && track > highestAtStart)
                highestAtStart = track;
        }
        Clay_BoundingBox top = Clay_GetElementData(CLAY_IDI("TrackLane", highestAtStart)).boundingBox;
        /* A clip drag starts inside a lane, so require a deliberate 12px
           upward movement from the grab point. A media-library drag starts
           outside the timeline, so use the visible top lane as its threshold. */
        gTimelineLastRevealY = sourceTrack >= 0 ? mouse.y - 12.f
            : (top.height > 0.f ? top.y + 15.f : mouse.y);
    }
    gTimelineWasDraggingVideo = true;

    int hovered = TimelineTrackUnderPointerForDrag();
    if (TimelineTrackIsVideo(hovered)) {
        /* Reveal skipped tracks between the source lane and the lane under
           the pointer. During the drag those intermediate rows stay mounted;
           after release only tracks containing media remain visible. */
        int first = sourceTrack >= 0 ? (sourceTrack < hovered ? sourceTrack : hovered) : 0;
        int last = sourceTrack >= 0 ? (sourceTrack > hovered ? sourceTrack : hovered) : hovered;
        for (int track = first; track <= last; track++) {
            if (track > gTimelinePendingVideoTrack) gTimelinePendingVideoTrack = track;
            TimelineAddVisibleVideoTrack(track);
        }
    }

    /* One additional lane appears for each deliberate upward movement. The
       pointer can travel just above the track viewport into the ruler area,
       so each new lane requires another small upward step instead of all remaining
       video lanes popping open at once. */
    int highest = -1;
    for (int i = 0; i < gTimelineVideoTracks; i++) {
        int track = gTimelineVideoTrackIds[i];
        if ((gTimelineTrackWanted[track] || gTimelineTrackVis[track] >= 0.18f) && track > highest)
            highest = track;
    }
    if (highest >= 0 && highest < TIMELINE_MAX_VIDEO_TRACKS - 1) {
        Clay_BoundingBox top = Clay_GetElementData(CLAY_IDI("TrackLane", highest)).boundingBox;
        if (top.height > 0.f && mouse.y <= gTimelineLastRevealY &&
            mouse.y >= top.y - 48.f) {
            if (highest + 1 > gTimelinePendingVideoTrack)
                gTimelinePendingVideoTrack = highest + 1;
            TimelineAddVisibleVideoTrack(highest + 1);
            gTimelineLastRevealY = mouse.y - 12.f;
        }
    }
}

static int TimelineTrackUnderPointer(void) {
    Vector2 mouse = GetMousePosition();
    Clay_BoundingBox viewport = Clay_GetElementData(CLAY_ID("TrackViewport")).boundingBox;
    if (viewport.width > 0.f && !CheckCollisionPointRec(mouse,
        (Rectangle){viewport.x, viewport.y, viewport.width, viewport.height})) return -1;
    float best = INFINITY;
    int bestTrack = -1;
    if (TimelineHasSubtitles()) {
        Clay_BoundingBox lane = Clay_GetElementData(CLAY_IDI("TrackLane", TIMELINE_SUBTITLE_TRACK)).boundingBox;
        if (lane.width > 0.f && lane.height >= 10.f) {
            float center = lane.y + lane.height * .5f;
            float distance = fabsf(mouse.y - center);
            if (mouse.x >= lane.x - 4.f && mouse.x <= lane.x + lane.width + 4.f &&
                distance <= lane.height * .5f + fmaxf(6.f, lane.height * .18f)) {
                best = distance; bestTrack = TIMELINE_SUBTITLE_TRACK;
            }
        }
    }
    for (int i = 0; i < gTimelineVideoTracks; i++) {
        int track = gTimelineVideoTrackIds[i];
        Clay_BoundingBox lane = Clay_GetElementData(CLAY_IDI("TrackLane", track)).boundingBox;
        if (lane.width <= 0.f || lane.height < 10.f) continue;
        float center = lane.y + lane.height * .5f;
        float distance = fabsf(mouse.y - center);
        if (mouse.x >= lane.x - 4.f && mouse.x <= lane.x + lane.width + 4.f &&
            distance <= lane.height * .5f + fmaxf(6.f, lane.height * .18f) && distance < best) {
            best = distance; bestTrack = track;
        }
    }
    for (int track = TIMELINE_MAX_VIDEO_TRACKS; track < TIMELINE_MAX_VIDEO_TRACKS + gTimelineAudioTracks; track++) {
        Clay_BoundingBox lane = Clay_GetElementData(CLAY_IDI("TrackLane", track)).boundingBox;
        if (lane.width <= 0.f || lane.height < 10.f) continue;
        float center = lane.y + lane.height * .5f;
        float distance = fabsf(mouse.y - center);
        if (mouse.x >= lane.x - 4.f && mouse.x <= lane.x + lane.width + 4.f &&
            distance <= lane.height * .5f + fmaxf(6.f, lane.height * .18f) && distance < best) {
            best = distance; bestTrack = track;
        }
    }
    return bestTrack;
}

/* Keep the currently targeted row until the pointer has clearly crossed its
   edge. This is the small hysteresis that stops a dragged clip/media item from
   flipping between adjacent tracks while the pointer rests on their boundary. */
static int TimelineTrackUnderPointerForDrag(void) {
    /* Outside an active drag this is an ordinary hover query; do not let idle
       pointer movement seed a stale preferred lane for the next drag. */
    if ((gClipDragIndex < 0 || !gClipDragMoved) && gMediaDragIndex < 0)
        return TimelineTrackUnderPointer();
    Vector2 mouse = GetMousePosition();
    Clay_BoundingBox viewport = Clay_GetElementData(CLAY_ID("TrackViewport")).boundingBox;
    if (viewport.width > 0.f && !CheckCollisionPointRec(mouse,
        (Rectangle){viewport.x, viewport.y, viewport.width, viewport.height})) return -1;
    bool draggingSubtitle = gClipDragIndex >= 0 && gClipDragIndex < gTimelineClipCount &&
                            gTimelineClips[gClipDragIndex].isSubtitle;
    bool draggingAudio = (gClipDragIndex >= 0 && gClipDragIndex < gTimelineClipCount &&
                          TimelineTrackIsAudio(gClipDragTrack)) ||
                         (gMediaDragIndex >= 0 && gMediaDragIndex < gImportedCount &&
                          strcmp(gImported[gMediaDragIndex].kind, "audio") == 0);
    bool draggingVideo = (gClipDragIndex >= 0 && gClipDragIndex < gTimelineClipCount &&
                          !gTimelineClips[gClipDragIndex].isSubtitle && TimelineTrackIsVideo(gClipDragTrack)) ||
                         (gMediaDragIndex >= 0 && gMediaDragIndex < gImportedCount &&
                          strcmp(gImported[gMediaDragIndex].kind, "audio") != 0);
    int preferred = gTimelineDragTargetTrack;
    if (preferred >= 0 && preferred <= TIMELINE_SUBTITLE_TRACK &&
        ((draggingSubtitle && preferred == TIMELINE_SUBTITLE_TRACK) ||
         (!draggingSubtitle && preferred < TIMELINE_SUBTITLE_TRACK &&
          (!draggingAudio || TimelineTrackIsAudio(preferred)) &&
          (!draggingVideo || TimelineTrackIsVideo(preferred))))) {
        Clay_BoundingBox lane = Clay_GetElementData(CLAY_IDI("TrackLane", preferred)).boundingBox;
        if (lane.width > 0.f && lane.height >= 10.f &&
            mouse.x >= lane.x - 4.f && mouse.x <= lane.x + lane.width + 4.f &&
            mouse.y >= lane.y - 4.f && mouse.y <= lane.y + lane.height + 4.f)
            return preferred;
    }
    int next = TimelineTrackUnderPointer();
    if (draggingSubtitle) return TimelineHasSubtitles() ? TIMELINE_SUBTITLE_TRACK : -1;
    /* Keep the media kind on its own family of lanes. In particular, an audio
       asset dropped over V1 should reveal and target A1 instead of being
       silently rejected because the audio row was hidden at drag start. */
    if (draggingAudio && TimelineTrackIsVideo(next))
        next = (gClipDragIndex >= 0 && TimelineTrackIsAudio(gClipDragTrack))
            ? gClipDragTrack : TIMELINE_MAX_VIDEO_TRACKS;
    else if (draggingVideo && TimelineTrackIsAudio(next))
        next = (gClipDragIndex >= 0 && TimelineTrackIsVideo(gClipDragTrack))
            ? gClipDragTrack : 0;
    else if (next < 0 && draggingAudio) {
        Clay_BoundingBox audioViewport = Clay_GetElementData(CLAY_ID("TrackViewport")).boundingBox;
        if (audioViewport.width > 0.f && CheckCollisionPointRec(mouse,
            (Rectangle){audioViewport.x, audioViewport.y, audioViewport.width, audioViewport.height}))
            next = (gClipDragIndex >= 0 && TimelineTrackIsAudio(gClipDragTrack))
                ? gClipDragTrack : TIMELINE_MAX_VIDEO_TRACKS;
    }
    if (next >= 0) gTimelineDragTargetTrack = next;
    return next;
}

static void TimelineBuildSnapCache(void) {
    gTimelineSnapPointCount = 0;
    for (int i = 0; i < gTimelineClipCount && gTimelineSnapPointCount + 1 < MAX_TIMELINE_CLIPS * 2; i++) {
        if (gTimelineClips[i].isSubtitle) continue;
        gTimelineSnapPoints[gTimelineSnapPointCount++] = (TimelineSnapPoint){gTimelineClips[i].start, i};
        gTimelineSnapPoints[gTimelineSnapPointCount++] = (TimelineSnapPoint){gTimelineClips[i].start + gTimelineClips[i].duration, i};
    }
    gTimelineSnapCacheValid = true;
}

static void TimelinePrepareSnapCache(void) {
    if (gClipDragIndex < 0 && gMediaDragIndex < 0) {
        gTimelineSnapCacheValid = false;
    } else if (!gTimelineSnapCacheValid) {
        TimelineBuildSnapCache();
    }
}

static float TimelineSnapStart(float start, float duration, int targetTrack, int movingIndex,
                                float playhead, bool snapPlayhead, const char *excludeGroup,
                                bool *snapEngaged) {
    if (snapEngaged) *snapEngaged = false;
    if (!gTimelineSnap || targetTrack < 0 || targetTrack >= TIMELINE_MAX_VIDEO_TRACKS + TIMELINE_MAX_AUDIO_TRACKS)
        return fmaxf(0.f, start);

    /* New media drops use the backend's fixed 250ms insertion-snap threshold;
       clip moves use the zoom-aware threshold passed to timeline_move_clip. */
    float snapThreshold = gMediaDragIndex >= 0 ? .25f : Clampf(13.f / fmaxf(1.f, TimelinePps()), .18f, .75f);
    float bestDistance = snapThreshold, snapped = fmaxf(0.f, start);
    if (gClipDragIndex >= 0 || gMediaDragIndex >= 0) {
        if (!gTimelineSnapCacheValid) TimelineBuildSnapCache();
        for (int i = 0; i < gTimelineSnapPointCount; i++) {
            TimelineSnapPoint point = gTimelineSnapPoints[i];
            int index = point.clipIndex;
            if (index < 0 || index >= gTimelineClipCount || index == movingIndex ||
                gTimelineClips[index].track == targetTrack || gTimelineClips[index].isSubtitle ||
                (movingIndex >= 0 && movingIndex < gTimelineClipCount &&
                 ((gTimelineClips[movingIndex].linkedId[0] &&
                   strcmp(gTimelineClips[index].id, gTimelineClips[movingIndex].linkedId) == 0) ||
                  (gTimelineClips[index].linkedId[0] &&
                   strcmp(gTimelineClips[index].linkedId, gTimelineClips[movingIndex].id) == 0))) ||
                (excludeGroup && *excludeGroup && strcmp(gTimelineClips[index].groupId, excludeGroup) == 0)) continue;
            float distance = fabsf(point.time - start);
            if (distance < bestDistance) {
                bestDistance = distance; snapped = fmaxf(0.f, point.time);
                if (snapEngaged) *snapEngaged = true;
            }
            float endAligned = point.time - duration;
            distance = fabsf(endAligned - start);
            if (distance < bestDistance) {
                bestDistance = distance; snapped = fmaxf(0.f, endAligned);
                if (snapEngaged) *snapEngaged = true;
            }
        }
        if (snapPlayhead) {
            for (int edge = 0; edge < 2; edge++) {
                float value = playhead - (edge ? duration : 0.f);
                float distance = fabsf(value - start);
                if (distance < bestDistance) {
                    bestDistance = distance; snapped = fmaxf(0.f, value);
                    if (snapEngaged) *snapEngaged = true;
                }
            }
        }
        return snapped;
    }

    for (int n = -1; n < gTimelineClipCount; n++) {
        if (n == movingIndex || (n >= 0 && (gTimelineClips[n].track == targetTrack ||
            gTimelineClips[n].isSubtitle ||
            (movingIndex >= 0 && movingIndex < gTimelineClipCount &&
             ((gTimelineClips[movingIndex].linkedId[0] &&
               strcmp(gTimelineClips[n].id, gTimelineClips[movingIndex].linkedId) == 0) ||
              (gTimelineClips[n].linkedId[0] &&
               strcmp(gTimelineClips[n].linkedId, gTimelineClips[movingIndex].id) == 0))) ||
            (excludeGroup && *excludeGroup && strcmp(gTimelineClips[n].groupId, excludeGroup) == 0)))) continue;
        float candidates[2]; int count = 0;
        if (n < 0) { if (snapPlayhead) candidates[count++] = playhead; }
        else { candidates[count++] = gTimelineClips[n].start; candidates[count++] = gTimelineClips[n].start + gTimelineClips[n].duration; }
        for (int c = 0; c < count; c++) for (int edge = 0; edge < 2; edge++) {
            float value = candidates[c] - (edge ? duration : 0.f);
            float distance = fabsf(value - start);
            if (distance < bestDistance) {
                bestDistance = distance; snapped = fmaxf(0.f, value);
                if (snapEngaged) *snapEngaged = true;
            }
        }
    }
    return snapped;
}

/* Mirrors Rust's shared video-storyline magnetic insertion. V1-V6 are one
   sequence; audio lanes remain independent. Existing cross-track overlaps are
   retained as intentional overlays while uncovered gaps are projected closed. */
static inline bool TimelineSameMagneticLane(int a, int b) {
    return (a >= 0 && a < TIMELINE_MAX_VIDEO_TRACKS &&
            b >= 0 && b < TIMELINE_MAX_VIDEO_TRACKS) || a == b;
}

static float TimelineMagneticStart(float start, float duration, int targetTrack, int movingIndex,
                                   const char *excludeGroup) {
    (void)duration; (void)movingIndex; (void)excludeGroup;
    /* Magnetic placement is disabled: clips stay exactly where they are dropped
       (the separate snap-to-edges toggle is unaffected). */
    return fmaxf(0.f, start);
#if 0
    if (targetTrack < 0 || targetTrack >= TIMELINE_MAX_VIDEO_TRACKS + TIMELINE_MAX_AUDIO_TRACKS)
        return fmaxf(0.f, start);

    int order[MAX_TIMELINE_CLIPS];
    float projectedStart[MAX_TIMELINE_CLIPS];
    int count = 0;
    for (int i = 0; i < gTimelineClipCount && count < MAX_TIMELINE_CLIPS; i++) {
        const TimelineClipUi *clip = &gTimelineClips[i];
        bool moving = i == movingIndex || (excludeGroup && *excludeGroup &&
            clip->groupId[0] && strcmp(clip->groupId, excludeGroup) == 0);
        if (moving || !TimelineSameMagneticLane(clip->track, targetTrack) || clip->isSubtitle) continue;
        int insert = count;
        while (insert > 0) {
            const TimelineClipUi *previous = &gTimelineClips[order[insert - 1]];
            if (previous->start < clip->start - .0001f ||
                (fabsf(previous->start - clip->start) <= .0001f &&
                 strcmp(previous->id, clip->id) <= 0)) break;
            order[insert] = order[insert - 1];
            insert--;
        }
        order[insert] = i;
        count++;
    }
    if (count == 0 && targetTrack < TIMELINE_MAX_VIDEO_TRACKS &&
        (movingIndex < 0 || !gTimelineClips[movingIndex].isTitle)) {
        /* Mirrors Rust: nothing else is in the shared video sequence, so the
           dragged unit is its head and snaps to 0:00 on V1 and on every higher
           layer. Group members keep their offsets relative to the earliest one. */
        if (movingIndex < 0) return 0.f;
        float head = gTimelineClips[movingIndex].start;
        if (excludeGroup && *excludeGroup) {
            for (int i = 0; i < gTimelineClipCount; i++) {
                const TimelineClipUi *c = &gTimelineClips[i];
                if (c->groupId[0] && strcmp(c->groupId, excludeGroup) == 0 &&
                    c->track < TIMELINE_MAX_VIDEO_TRACKS && !c->isTitle && c->start < head)
                    head = c->start;
            }
        }
        return fmaxf(0.f, gTimelineClips[movingIndex].start - head);
    }
    if (count == 0 || start <= gTimelineClips[order[0]].start + .0001f)
        return fmaxf(0.f, start);

    float cursor = gTimelineClips[order[0]].start + gTimelineClips[order[0]].duration;
    projectedStart[0] = gTimelineClips[order[0]].start;
    for (int n = 1; n < count; n++) {
        const TimelineClipUi *clip = &gTimelineClips[order[n]];
        projectedStart[n] = fmaxf(clip->start, cursor);
        cursor = fmaxf(cursor, projectedStart[n] + clip->duration);
    }
    if (targetTrack < TIMELINE_MAX_VIDEO_TRACKS) {
        for (int n = 0; n < count; n++) {
            const TimelineClipUi *clip = &gTimelineClips[order[n]];
            if (clip->track != targetTrack && start > projectedStart[n] + .0001f &&
                start < projectedStart[n] + clip->duration - .0001f)
                return fmaxf(0.f, start); /* explicit cross-row overlay */
        }
    }

    float bestStart = fmaxf(0.f, start);
    float bestDistance = fabsf(bestStart - projectedStart[0]);
    for (int n = 0; n < count; n++) {
        const TimelineClipUi *clip = &gTimelineClips[order[n]];
        float clipStart = projectedStart[n];
        float cutBefore = clipStart;
        float cutAfter = clipStart + clip->duration;
        float beforeDistance = fabsf(cutBefore - start);
        float afterDistance = fabsf(cutAfter - start);
        if (beforeDistance < bestDistance - .00001f ||
            (fabsf(beforeDistance - bestDistance) <= .00001f && cutBefore < bestStart)) {
            bestDistance = beforeDistance;
            bestStart = cutBefore;
        }
        if (afterDistance < bestDistance - .00001f ||
            (fabsf(afterDistance - bestDistance) <= .00001f && cutAfter < bestStart)) {
            bestDistance = afterDistance;
            bestStart = cutAfter;
        }
    }
    return fmaxf(0.f, bestStart);
#endif
}

static const char *TimelineTrackLabel(int track) {
    static const char *labels[] = {"V1", "V2", "V3", "V4", "V5", "V6", "A1", "A2", "A3", "A4", "A5", "A6"};
    if (track == TIMELINE_SUBTITLE_TRACK) return "SUB";
    int last = TIMELINE_MAX_VIDEO_TRACKS + TIMELINE_MAX_AUDIO_TRACKS - 1;
    return labels[track < 0 ? 0 : track > last ? last : track];
}

static void TimelineClipLane(int track, float height);

static void TimelineTrackRow(int track, float height) {
    Clay_ElementId row = CLAY_IDI("TrackRow", track);
    /* One flat lane colour: no alternating shades. */
    Color bgRaylib = (Color){25, 26, 29, 255};
    /* FIX: Clay's backgroundColor is a Clay_Color (floats), not a raylib Color (unsigned char). */
    Clay_Color bg = (Clay_Color){(float)bgRaylib.r, (float)bgRaylib.g, (float)bgRaylib.b, (float)bgRaylib.a};
    CLAY(row, {.layout = {.sizing = {GROW, FIX(height)}, .childAlignment = AL_Y}, .backgroundColor = bg,
               .clip = {.horizontal = true, .vertical = true},
               .border = {.color = RGB(41, 42, 46), .width = {.bottom = 1}}}) {
        CLAY_AUTO_ID({.layout = {.sizing = {FIX(60), FIT}, .padding = {16, 0, 0, 0}, .childGap = 5, .childAlignment = AL_Y}}) {
            Icon(track == TIMELINE_SUBTITLE_TRACK ? I_TEXT :
                 TimelineTrackIsVideo(track) ? I_FILM : I_NOTE, 14, C_MUTED);
            TxMedium(TimelineTrackLabel(track), 13, C_MUTED);
        }
        TimelineClipLane(track, height);
    }
}

static float TimelineDuration(void) {
    float duration = 0.f;
    for (int i = 0; i < gTimelineClipCount; i++)
        duration = fmaxf(duration, gTimelineClips[i].start + gTimelineClips[i].duration);
    return duration > 0.f ? duration : 9.f;
}

static void TimelineEnsurePlayheadVisible(void) {
    Clay_BoundingBox ruler = Clay_GetElementData(CLAY_ID("Ruler")).boundingBox;
    if (ruler.width <= 1.f) return;
    float pps = fmaxf(1.f, TimelinePps());
    float margin = fminf(48.f, ruler.width * .12f);
    float left = ruler.x + margin;
    float right = ruler.x + ruler.width - margin;
    float playheadX = ruler.x + gTimelinePan + gPlayhead * pps;
    if (playheadX < left) gTimelinePan += left - playheadX;
    else if (playheadX > right) gTimelinePan -= playheadX - right;
    float minPan = fminf(0.f, ruler.width - TimelineDuration() * pps);
    gTimelinePan = fmaxf(minPan, fminf(0.f, gTimelinePan));
}

static void TimelineShiftUiKeyframes(TimelineClipUi *clip, float delta) {
    if (!clip || fabsf(delta) <= 0.00001f) return;
    for (int k = 0; k < clip->keyframeCount; k++) clip->keyframes[k].time += delta;
}

static void TimelineUpdateTrimDrag(void) {
    if (gClipTrimIndex < 0 || gClipTrimIndex >= gTimelineClipCount) return;
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        /* Recover cleanly if the window lost mouse capture mid-gesture. */
        PlutoTimelineCall("{\"command\":\"timeline_get\"}");
        gClipTrimIndex = -1;
        return;
    }

    int index = gClipTrimIndex;
    TimelineClipUi *clip = &gTimelineClips[index];
    Vector2 mouse = GetMousePosition();
    float delta = (mouse.x - gClipTrimMouseX) / fmaxf(1.f, gClipTrimPixelsPerSecond);
    float nextStart = gClipTrimOrigStart;
    float nextEnd = gClipTrimOrigEnd;
    /* A still image (including generated black/white/adjustment media) has no
       finite source tail. Its source frame is held for the full timeline span. */
    bool holdFrame = clip->isAdjustment || strcmp(clip->kind, "image") == 0;

    if (gClipTrimEdge < 0) {
        float minimumStart = holdFrame ? 0.f : fmaxf(0.f, gClipTrimOrigStart - gClipTrimOrigOffset);
        /* Expanding the left edge restores source frames, but never overlaps
           the previous clip on this lane. */
        for (int j = 0; j < gTimelineClipCount; j++) {
            if (clip->isSubtitle || j == index || gTimelineClips[j].isSubtitle ||
                gTimelineClips[j].track != clip->track) continue;
            if (clip->groupId[0] && strcmp(gTimelineClips[j].groupId, clip->groupId) == 0) continue;
            float otherEnd = gTimelineClips[j].start + gTimelineClips[j].duration;
            if (otherEnd <= gClipTrimOrigStart + 0.001f && otherEnd > minimumStart)
                minimumStart = otherEnd;
        }
        nextStart = fmaxf(minimumStart,
                          fminf(gClipTrimOrigEnd - 0.05f, gClipTrimOrigStart + delta));
    } else {
        float maximumEnd = holdFrame ? 1.0e9f : (gClipTrimSourceDuration > 0.f
            ? gClipTrimOrigStart + fmaxf(0.f, gClipTrimSourceDuration - gClipTrimOrigOffset)
            : gClipTrimOrigEnd + 3600.f);
        /* Expanding the right edge restores source frames, but never overlaps
           the next clip on this lane. */
        for (int j = 0; j < gTimelineClipCount; j++) {
            if (clip->isSubtitle || j == index || gTimelineClips[j].isSubtitle ||
                gTimelineClips[j].track != clip->track) continue;
            if (clip->groupId[0] && strcmp(gTimelineClips[j].groupId, clip->groupId) == 0) continue;
            if (gTimelineClips[j].start >= gClipTrimOrigEnd - 0.001f &&
                gTimelineClips[j].start < maximumEnd)
                maximumEnd = gTimelineClips[j].start;
        }
        nextEnd = fmaxf(gClipTrimOrigStart + 0.05f,
                        fminf(maximumEnd, gClipTrimOrigEnd + delta));
    }

    float previousStart = clip->start;
    TimelineShiftUiKeyframes(clip, nextStart - previousStart);
    clip->start = nextStart;
    clip->duration = fmaxf(0.05f, nextEnd - nextStart);
    clip->sourceOffset = holdFrame ? 0.f : fmaxf(0.f, gClipTrimOrigOffset + nextStart - gClipTrimOrigStart);

    /* The Rust timeline trims linked picture/audio clips as one operation.
       Mirror that relationship during the local drag preview as well. */
    if (clip->linkedId[0]) {
        for (int j = 0; j < gTimelineClipCount; j++) {
            TimelineClipUi *linked = &gTimelineClips[j];
            if (j == index || strcmp(linked->id, clip->linkedId) != 0) continue;
            TimelineShiftUiKeyframes(linked, nextStart - linked->start);
            linked->start = nextStart;
            linked->duration = clip->duration;
            linked->sourceOffset = clip->sourceOffset;
            break;
        }
    }

    gPreviewDirty = true;
    gPreviewDebounce = 0.f;
    gResize = 1;

    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        bool changed = fabsf(nextStart - gClipTrimOrigStart) > 0.0005f ||
                       fabsf(nextEnd - gClipTrimOrigEnd) > 0.0005f;
        if (changed && !PlutoTimelineTrim(index, nextStart, nextEnd))
            PlutoTimelineCall("{\"command\":\"timeline_get\"}");
        gClipTrimIndex = -1;
    }
}

static int TimelineKeyframeHit(int clipIndex, Clay_BoundingBox bounds, Vector2 mouse) {
    if (clipIndex < 0 || clipIndex >= gTimelineClipCount || bounds.width <= 0.f) return -1;
    if (!CheckCollisionPointRec(mouse, (Rectangle){bounds.x, bounds.y, bounds.width, bounds.height})) return -1;
    TimelineClipUi *clip = &gTimelineClips[clipIndex];
    Clay_BoundingBox ruler = Clay_GetElementData(CLAY_ID("Ruler")).boundingBox;
    Clay_BoundingBox lane = Clay_GetElementData(CLAY_IDI("TrackLane", clip->track)).boundingBox;
    int bestKey = -1;
    float bestDistance = FLT_MAX;
    for (int k = 0; k < clip->keyframeCount; k++) {
        float time = clip->keyframes[k].time;
        if (time < clip->start - .001f || time > clip->start + clip->duration + .001f) continue;
        /* Keyframe diamonds follow timeline time, not the clip card's minimum
           visual width. At the widest zoom-out, short clips are expanded for
           readability; stretching their keys across that extra width detached
           them from the red playhead. */
        float originX = ruler.width > 0.f ? ruler.x : lane.x;
        float x = (ruler.width > 0.f || lane.width > 0.f) ? originX + gTimelinePan + time * TimelinePps()
                                   : bounds.x + (time - clip->start) * TimelinePps();
        float y = bounds.y + bounds.height * .5f;
        float distance = fabsf(mouse.x - x);
        float bestDy = FLT_MAX;
        unsigned tabMask = TimelineKeyframeTabMask(&clip->keyframes[k]);
        for (int tab = 0; tab < KF_TAB_COUNT; tab++)
            if (tabMask & (1u << tab))
                bestDy = fminf(bestDy, fabsf(mouse.y - (y + TimelineKeyframeTabOffsetY(tab))));
        if (distance <= 10.f && bestDy <= 10.f && distance < bestDistance) {
            bestKey = k;
            bestDistance = distance;
        }
    }
    return bestKey;
}

static int TimelineKeyframeAtTime(int clipIndex, float time, float tolerance) {
    if (clipIndex < 0 || clipIndex >= gTimelineClipCount) return -1;
    TimelineClipUi *clip = &gTimelineClips[clipIndex];
    int best = -1;
    float bestDistance = tolerance;
    for (int k = 0; k < clip->keyframeCount; k++) {
        float distance = fabsf(clip->keyframes[k].time - time);
        if (distance <= bestDistance) { best = k; bestDistance = distance; }
    }
    return best;
}

static Rectangle TimelineInterpolationMenuBounds(void);

static int TimelineKeyframeAtPlayhead(int clipIndex) {
    float tolerance = .5f / (float)fmaxf(1, gPreviewFps) + .001f;
    return TimelineKeyframeAtTime(clipIndex, gPlayhead, tolerance);
}

static int CurrentKeyframeTab(void) { return gRightTab >= 0 && gRightTab < KF_TAB_COUNT ? gRightTab : KF_TAB_TRANSFORM; }
/* Keyframe at the playhead that belongs to the inspector tab currently open. */
static int TimelineKeyframeAtPlayheadForTab(int clipIndex, int tab) {
    if (clipIndex < 0 || clipIndex >= gTimelineClipCount) return -1;
    TimelineClipUi *clip = &gTimelineClips[clipIndex];
    float tolerance = .5f / (float)fmaxf(1, gPreviewFps) + .001f;
    int best = -1; float bestDistance = tolerance;
    for (int k = 0; k < clip->keyframeCount; k++) {
        if (!(TimelineKeyframeTabMask(&clip->keyframes[k]) & (1u << tab))) continue;
        float distance = fabsf(clip->keyframes[k].time - gPlayhead);
        if (distance <= bestDistance) { best = k; bestDistance = distance; }
    }
    return best;
}

static int TimelineSelectedKeyframeIndex(int clipIndex) {
    if (gSelectedKeyframeClip != clipIndex || gSelectedKeyframeTime < 0.f) return -1;
    return TimelineKeyframeAtTime(clipIndex, gSelectedKeyframeTime, .00005f);
}

static bool TimelineKeyframeToolbarButton(Clay_ElementId id, int icon, float size) {
    Bs b = Interact(id);
    /* The toolbar's keyframe action stays neutral grey, matching the previous /
       next controls. Cyan is reserved for keyframes placed on timeline clips. */
    Clay_Color iconColor = Mix(RGB(143, 147, 158), C_TEXT, b.hover * .62f);
    CLAY(id, {.layout = {.sizing = {FIX(size), FIX(30)}, .childAlignment = AL_C}}) {
        Icon(icon, (icon == I_KF_MINUS_NEXT || icon == I_KF_PLUS_NEXT) ? 22.f : 15.5f, iconColor);
    }
    if (icon == I_KF_MINUS_NEXT || icon == I_KF_PLUS_NEXT) {
        Clay_BoundingBox bb = Clay_GetElementData(id).boundingBox;
        Rectangle bounds = {bb.x, bb.y, bb.width, bb.height};
        Vector2 mouse = GetMousePosition();
        bool over = CheckCollisionPointRec(mouse, bounds);
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            gKeyframeTogglePressArmed = over && !gCurveTimelineScrubbing && !gCurveGraphScrubbing;
        /* Keep the normal Clay button release path as well as the explicit
           press/release hitbox. This prevents the keyframe toggle from losing
           clicks when the timeline layout or pointer state updates mid-press. */
        bool clicked = b.clicked ||
            (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && gKeyframeTogglePressArmed && over);
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) || !IsMouseButtonDown(MOUSE_BUTTON_LEFT))
            gKeyframeTogglePressArmed = false;
        return clicked;
    }
    return b.clicked;
}

/* Toolbar icons use a restrained hover tint only. The animated left-to-right
   sheen is deliberately reserved for the Stella application logo. */
static bool TimelineToolIconButton(Clay_ElementId id, int icon, float box, float iconSize,
                                   Clay_Color base, bool selected, float radius, int shineSlot) {
    (void)shineSlot;
    Bs b = Interact(id);
    Clay_Color iconColor = Mix(base, C_TEXT, b.hover);
    Clay_Color background = selected
        ? Mix(C_SEL, RGB(90, 95, 106), b.press * .6f)
        : RGBA(255, 255, 255, 14 * b.hover + 56 * b.press);
    CLAY(id, {.layout = {.sizing = {FIX(box), FIX(box)}, .childAlignment = AL_C},
              .backgroundColor = background, .cornerRadius = CLAY_CORNER_RADIUS(radius)}) {
        CLAY_AUTO_ID({.layout = {.sizing = {FIX(iconSize), FIX(iconSize)}},
                      .custom = {.customData = NC(K_TOOL_ICON, iconColor, iconColor, iconColor, -1.f, 0, icon)}}) {}
    }
    return b.clicked;
}

static const char *gBlendModeNames[] = {
    "Normal", "Multiply", "Darken", "Lighten", "Screen", "Overlay", "Soft Light",
    "Hard Light", "Difference", "Exclusion", "Add", "Subtract", "Color Dodge",
    "Color Burn", "Linear Dodge", "Linear Burn"
};
static const char *gBlendModeValues[] = {
    "normal", "multiply", "darken", "lighten", "screen", "overlay", "softLight",
    "hardLight", "difference", "exclusion", "add", "subtract", "colorDodge",
    "colorBurn", "linearDodge", "linearBurn"
};
#define STELLA_BLEND_MODE_COUNT 16
static bool gBlendModeMenuOpen;
static Rectangle gBlendModePickerBounds;
static int gBlendModeSelected;
static const float gCurvePresetPoints[][4] = {
    {.3333f, .3333f, .6667f, .6667f}, {.42f, 0.f, 1.f, 1.f},
    {0.f, 0.f, .58f, 1.f}, {.42f, 0.f, .58f, 1.f}, {.25f, .1f, .25f, 1.f}
};


static int TimelineBlendModeIndex(const char *value) {
    if (!value || !value[0]) return 0;
    for (int i = 0; i < STELLA_BLEND_MODE_COUNT; i++) {
        if (strcmp(value, gBlendModeValues[i]) == 0 || strcmp(value, gBlendModeNames[i]) == 0)
            return i;
    }
    return 0;
}

static Rectangle TimelineBlendModeMenuBounds(void) {
    float width = 166.f;
    float height = 8.f + STELLA_BLEND_MODE_COUNT * 25.f;
    float x = gBlendModePickerBounds.x;
    float y = gBlendModePickerBounds.y + gBlendModePickerBounds.height + 4.f;
    if (y + height > GetScreenHeight() - 8.f)
        y = gBlendModePickerBounds.y - height - 4.f;
    x = fmaxf(8.f, fminf(x, GetScreenWidth() - width - 8.f));
    y = fmaxf(8.f, fminf(y, GetScreenHeight() - height - 8.f));
    return (Rectangle){x, y, width, height};
}

static void TimelineBlendModeLogic(void) {
    if (gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) {
        gBlendModeMenuOpen = false;
        gBlendModeSelected = 0;
        return;
    }
    gBlendModeSelected = TimelineBlendModeIndex(gTimelineClips[gTimelineSelected].blendMode);
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) return;
    Vector2 mouse = GetMousePosition();
    Rectangle menu = TimelineBlendModeMenuBounds();
    if (gBlendModeMenuOpen && CheckCollisionPointRec(mouse, menu)) {
        int row = (int)((mouse.y - menu.y - 4.f) / 25.f);
        if (row >= 0 && row < STELLA_BLEND_MODE_COUNT) {
            gBlendModeSelected = row;
            snprintf(gTimelineClips[gTimelineSelected].blendMode,
                     sizeof(gTimelineClips[gTimelineSelected].blendMode), "%s", gBlendModeValues[row]);
            PlutoTimelineSetStringProperty("props.blendMode", gBlendModeValues[row]);
            gPreviewDirty = true;
            gPreviewDebounce = 0.f;
        }
        gBlendModeMenuOpen = false;
        return;
    }
    if (CheckCollisionPointRec(mouse, gBlendModePickerBounds)) {
        gBlendModeMenuOpen = !gBlendModeMenuOpen;
        return;
    }
    gBlendModeMenuOpen = false;
}

static void DrawTimelineBlendModeMenu(void) {
    if (!gBlendModeMenuOpen || gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return;
    Rectangle menu = TimelineBlendModeMenuBounds();
    Vector2 mouse = GetMousePosition();
    FillRR((Rectangle){menu.x + 1.f, menu.y + 3.f, menu.width, menu.height}, 9.f, (Color){0, 0, 0, 100});
    FillRR(menu, 9.f, (Color){24, 25, 29, 252});
    StrokeRR(menu, 9.f, 1.f, (Color){54, 57, 65, 255});
    for (int i = 0; i < STELLA_BLEND_MODE_COUNT; i++) {
        Rectangle row = {menu.x + 4.f, menu.y + 4.f + i * 25.f, menu.width - 8.f, 25.f};
        bool over = CheckCollisionPointRec(mouse, row);
        if (over || i == gBlendModeSelected)
            FillRR(row, 5.f, i == gBlendModeSelected ? (Color){49, 53, 63, 255} : (Color){39, 41, 48, 255});
        const float labelSize = 14.5f;
        float labelWidth = TxtW(0, gBlendModeNames[i], labelSize);
        int labelPx = PxOf(0, (float)(int)(labelSize + 2.25f));
        float labelDrawSize = (float)labelPx / fmaxf(1.f, gDpiScale);
        float labelHeight = MeasureTextEx(FontPx(0, labelPx), gBlendModeNames[i], labelDrawSize, 0.f).y;
        TxtAt(0, gBlendModeNames[i], row.x + (row.width - labelWidth) * .5f,
              row.y + (row.height - labelHeight) * .5f, labelSize,
              i == gBlendModeSelected ? (Color){242, 243, 247, 255} : (Color){204, 207, 215, 255});
        if (i == gBlendModeSelected)
            TxtAt(0, "✓", row.x + row.width - 18.f, row.y + 4.f, 13.f, (Color){222, 225, 233, 255});
    }
}

static Rectangle TimelineCurvePopupBounds(void) {
    Clay_BoundingBox dock = Clay_GetElementData(CLAY_ID("GraphDock")).boundingBox;
    if (dock.width > 1.f && dock.height > 1.f)
        return (Rectangle){dock.x, dock.y, dock.width, dock.height};
    return (Rectangle){0.f, 0.f, 0.f, 0.f};
}

static Rectangle TimelineCurveTimelineRect(Rectangle panel) {
    float presetWidth = fmaxf(250.f, fminf(270.f, panel.width * .18f));
    float maxChannelsWidth = fmaxf(220.f, panel.width - presetWidth - 340.f);
    float width = gCurveTimelinePaneWidth > 0.f
        ? Clampf(gCurveTimelinePaneWidth, 220.f, fmaxf(220.f, maxChannelsWidth))
        : fminf(300.f, fmaxf(250.f, panel.width * .20f));
    return (Rectangle){panel.x + 12.f, panel.y + 58.f, width, fmaxf(42.f, panel.height - 72.f)};
}

static Rectangle TimelineCurveSplitterRect(Rectangle panel, Rectangle timeline) {
    (void)panel;
    return (Rectangle){timeline.x + timeline.width + 1.f, timeline.y, 12.f, timeline.height};
}

static Rectangle TimelineCurveGraphRect(Rectangle panel) {
    Rectangle timeline = TimelineCurveTimelineRect(panel);
    float presetWidth = fmaxf(250.f, fminf(270.f, panel.width * .18f));
    float x = timeline.x + timeline.width + 14.f;
    float width = panel.x + panel.width - 12.f - presetWidth - 12.f - x;
    width = fmaxf(140.f, width);
    return (Rectangle){x, panel.y + 38.f, width, fmaxf(60.f, panel.height - 66.f)};
}

static Rectangle TimelineCurveZoomRect(Rectangle panel, Rectangle graph) {
    return (Rectangle){graph.x + 24.f, panel.y + panel.height - 14.f, fmaxf(50.f, graph.width - 52.f), 3.f};
}

static Rectangle TimelineCurveParametersRect(Rectangle panel, Rectangle graph) {
    (void)graph;
    return TimelineCurveTimelineRect(panel);
}

static Vector2 TimelineCurvePresetsOrigin(Rectangle panel, Rectangle graph) {
    float presetWidth = fmaxf(250.f, fminf(270.f, panel.width * .18f));
    (void)graph;
    return (Vector2){panel.x + panel.width - presetWidth + 12.f, panel.y + 46.f};
}

#define CURVE_PRESET_TILE_SIZE 42.f
#define CURVE_PRESET_STEP 48.f
#define CURVE_CUSTOM_START_Y 100.f
#define CURVE_CUSTOM_ROW_STEP 48.f
#define CURVE_CUSTOM_PRESET_MAX 32
#define CURVE_CUSTOM_PRESET_COLUMNS 4
#define CURVE_CUSTOM_PRESET_VISIBLE_ROWS 3
static int gCurveCustomCount;
static float gCurveCustomPoints[CURVE_CUSTOM_PRESET_MAX][4];
static const char *gCurveValuePaths[6] = {
    "props.transform.position.x", "props.transform.position.y",
    "props.transform.scale.w", "props.transform.scale.h",
    "props.transform.rotation", "props.transform.opacity"
};
#define CURVE_MAX_CHANNELS 128
typedef struct { char path[128], label[72]; int legacyField; } TimelineCurveChannelUi;
static TimelineCurveChannelUi gCurveChannels[CURVE_MAX_CHANNELS];
static int gCurveChannelCount, gCurveGraphChannel;
static int gCurveParameterScroll;

static const char *TimelineCurveCanonicalPath(const char *path) {
    return path && strncmp(path, "props.", 6) == 0 ? path + 6 : (path ? path : "");
}

static void TimelineCurveChannelLabel(const char *path, char *label, size_t capacity) {
    const char *canonical = TimelineCurveCanonicalPath(path);
    const char *shortPath = canonical;
    if (strncmp(shortPath, "transform.", 10) == 0) shortPath += 10;
    if (strcmp(shortPath, "position.x") == 0 || strcmp(shortPath, "x") == 0) {
        snprintf(label, capacity, "Position X");
        return;
    }
    if (strcmp(shortPath, "position.y") == 0 || strcmp(shortPath, "y") == 0) {
        snprintf(label, capacity, "Position Y");
        return;
    }
    if (strcmp(shortPath, "scale.w") == 0 || strcmp(shortPath, "scaleW") == 0) {
        snprintf(label, capacity, "Scale X");
        return;
    }
    if (strcmp(shortPath, "scale.h") == 0 || strcmp(shortPath, "scaleH") == 0) {
        snprintf(label, capacity, "Scale Y");
        return;
    }
    if (strcmp(shortPath, "rotation") == 0) {
        snprintf(label, capacity, "Rotation");
        return;
    }
    if (strcmp(shortPath, "opacity") == 0) {
        snprintf(label, capacity, "Opacity");
        return;
    }
    const char *parts = canonical;
    const char *root = strpbrk(parts, ".");
    if (root && (strncmp(parts, "colors.", 7) == 0 || strncmp(parts, "effects.", 8) == 0 ||
                 strncmp(parts, "text.", 5) == 0 || strncmp(parts, "transform.", 10) == 0))
        parts = root + 1;
    size_t used = 0;
    while (*parts && used + 1 < capacity) {
        const char *end = strchr(parts, '.');
        size_t partLength = end ? (size_t)(end - parts) : strlen(parts);
        if (partLength) {
            if (used && used + 4 < capacity) {
                memcpy(label + used, " · ", 4);
                used += 3;
            }
            char previous = 0;
            bool capitalizeNext = true;
            for (size_t i = 0; i < partLength && used + 2 < capacity; i++) {
                char ch = parts[i];
                if (ch == '_' || ch == '-') {
                    if (used && label[used - 1] != ' ') label[used++] = ' ';
                    capitalizeNext = true;
                    previous = ' ';
                    continue;
                }
                bool upper = ch >= 'A' && ch <= 'Z';
                bool previousLower = previous >= 'a' && previous <= 'z';
                if (upper && previousLower && used + 2 < capacity) {
                    label[used++] = ' ';
                    capitalizeNext = true;
                }
                if (capitalizeNext && ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
                else if (!capitalizeNext && ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a');
                label[used++] = ch;
                capitalizeNext = false;
                previous = parts[i];
            }
        }
        if (!end) break;
        parts = end + 1;
    }
    label[used < capacity ? used : capacity - 1] = 0;
    if (!label[0]) snprintf(label, capacity, "Property");
}

static int TimelineCurveChannelFind(const char *path) {
    const char *canonical = TimelineCurveCanonicalPath(path);
    for (int i = 0; i < gCurveChannelCount; i++)
        if (strcmp(gCurveChannels[i].path, canonical) == 0) return i;
    return -1;
}

static bool TimelineCurveChannelIsTransform(const char *path) {
    const char *canonical = TimelineCurveCanonicalPath(path);
    if (!canonical) return false;
    for (int field = 0; field < 6; field++)
        if (strcmp(canonical, TimelineCurveCanonicalPath(gCurveValuePaths[field])) == 0) return true;
    return false;
}

static void TimelineCurveChannelAdd(const char *path, int legacyField) {
    if (!TimelineCurveChannelIsTransform(path) || gCurveChannelCount >= CURVE_MAX_CHANNELS ||
        TimelineCurveChannelFind(path) >= 0) return;
    TimelineCurveChannelUi *channel = &gCurveChannels[gCurveChannelCount++];
    memset(channel, 0, sizeof(*channel));
    snprintf(channel->path, sizeof(channel->path), "%s", TimelineCurveCanonicalPath(path));
    channel->legacyField = legacyField;
    static const char *legacyLabels[6] = {
        "Position X", "Position Y", "Scale X", "Scale Y", "Rotation", "Opacity"
    };
    if (legacyField >= 0 && legacyField < 6)
        snprintf(channel->label, sizeof(channel->label), "%s", legacyLabels[legacyField]);
    else TimelineCurveChannelLabel(path, channel->label, sizeof(channel->label));
}

static bool TimelineCurveLegacyChannelEdited(const TimelineClipUi *clip, int field) {
    if (!clip || field < 0 || field >= 6) return false;
    bool found = false;
    float minimum = FLT_MAX, maximum = -FLT_MAX;
    unsigned bit = 1u << field;
    for (int key = 0; key < clip->keyframeCount; key++) {
        if (!(clip->keyframes[key].valueMask & bit)) continue;
        float value = clip->keyframes[key].value[field];
        if (!isfinite(value)) continue;
        found = true;
        minimum = fminf(minimum, value);
        maximum = fmaxf(maximum, value);
    }
    if (!found) return false;
    float tolerance = field == 5 ? 0.25f : field == 4 ? 0.05f :
        (field == 2 || field == 3) ? 0.10f : fmaxf(0.25f, fabsf(clip->baseTransform[field]) * .00001f);
    return maximum - minimum > tolerance || fabsf(minimum - clip->baseTransform[field]) > tolerance ||
           fabsf(maximum - clip->baseTransform[field]) > tolerance;
}

static bool TimelineCurvePropertyChannelEdited(const TimelineClipUi *clip, const char *path) {
    int field = -1;
    const char *canonical = TimelineCurveCanonicalPath(path);
    for (int candidate = 0; candidate < 6; candidate++)
        if (strcmp(canonical, TimelineCurveCanonicalPath(gCurveValuePaths[candidate])) == 0) {
            field = candidate;
            break;
        }
    if (field < 0) return false;
    float minimum = FLT_MAX, maximum = -FLT_MAX;
    for (int key = 0; key < clip->keyframeCount; key++)
        for (int property = 0; property < clip->keyframes[key].propertyCount; property++) {
            const TimelineKeyframePropertyUi *value = &clip->keyframes[key].properties[property];
            if (strcmp(TimelineCurveCanonicalPath(value->path), canonical) != 0 || !isfinite(value->value)) continue;
            minimum = fminf(minimum, value->value);
            maximum = fmaxf(maximum, value->value);
        }
    if (minimum == FLT_MAX) return false;
    const float baseline = clip->baseTransform[field];
    const float tolerance = field == 5 ? .25f : field == 4 ? .05f :
        (field == 2 || field == 3) ? .10f : fmaxf(.25f, fabsf(baseline) * .00001f);
    return maximum - minimum > tolerance || fabsf(minimum - baseline) > tolerance ||
           fabsf(maximum - baseline) > tolerance;
}

static void TimelineCurveChannelsBuild(const TimelineClipUi *clip) {
    char selectedPath[128] = {0};
    if (gCurveGraphChannel >= 0 && gCurveGraphChannel < gCurveChannelCount)
        snprintf(selectedPath, sizeof(selectedPath), "%s", gCurveChannels[gCurveGraphChannel].path);
    gCurveChannelCount = 0;
    if (!clip) return;
    for (int field = 0; field < 6; field++)
        if (TimelineCurveLegacyChannelEdited(clip, field)) TimelineCurveChannelAdd(gCurveValuePaths[field], field);
    for (int key = 0; key < clip->keyframeCount; key++)
        for (int property = 0; property < clip->keyframes[key].propertyCount; property++)
            if (TimelineCurvePropertyChannelEdited(clip, clip->keyframes[key].properties[property].path))
                TimelineCurveChannelAdd(clip->keyframes[key].properties[property].path, -1);
    int selected = TimelineCurveChannelFind(selectedPath);
    if (selected >= 0) gCurveGraphChannel = selected;
    else gCurveGraphChannel = gCurveChannelCount > 0 ? 0 : -1;
}

static int TimelineCurveActiveField(void) {
    return gCurveGraphChannel >= 0 && gCurveGraphChannel < gCurveChannelCount ? gCurveGraphChannel : -1;
}

static const char *TimelineCurveFieldName(int field) {
    return field >= 0 && field < gCurveChannelCount ? gCurveChannels[field].label : "";
}

static const char *TimelineCurveFieldPath(int field) {
    return field >= 0 && field < gCurveChannelCount ? gCurveChannels[field].path : "";
}

static bool TimelineCurveChannelIsDiscrete(int field) {
    const char *path = TimelineCurveFieldPath(field);
    const char *last = strrchr(path, '.');
    last = last ? last + 1 : path;
    return strcmp(last, "enabled") == 0 || strcmp(path, "text.color") == 0 ||
        strcmp(path, "text.align") == 0 || strcmp(path, "text.fontFamily") == 0 ||
        strcmp(path, "text.bold") == 0 || strcmp(path, "text.italic") == 0 ||
        strcmp(path, "text.underline") == 0 || strcmp(path, "text.outline") == 0 ||
        strcmp(path, "text.shadow") == 0 || strcmp(path, "text.background") == 0 ||
        strcmp(path, "text.autoFit") == 0;
}

static Color TimelineCurveFieldColor(int field) {
    (void)field;
    return (Color){205, 208, 214, 255};
}

static bool TimelineCurveChannelValue(const TimelineKeyframeUi *key, int channelIndex, float *value) {
    if (!key || channelIndex < 0 || channelIndex >= gCurveChannelCount || !value) return false;
    const TimelineCurveChannelUi *channel = &gCurveChannels[channelIndex];
    if (channel->legacyField >= 0) {
        int field = channel->legacyField;
        if (!(key->valueMask & (1u << field)) || !isfinite(key->value[field])) return false;
        *value = key->value[field];
        return true;
    }
    for (int i = 0; i < key->propertyCount; i++) {
        if (strcmp(TimelineCurveCanonicalPath(key->properties[i].path), channel->path) != 0) continue;
        if (!isfinite(key->properties[i].value)) return false;
        *value = key->properties[i].value;
        return true;
    }
    return false;
}

static void TimelineCurveGraphRangeInvalidate(void);

static void TimelineCurveSelectField(int field) {
    if (field >= 0 && field < gCurveChannelCount && field != gCurveGraphChannel) {
        gCurveGraphChannel = field;
        TimelineCurveGraphRangeInvalidate();
    }
}

static void TimelineCurvePresetLoad(void) {
    static bool loaded;
    if (loaded) return;
    loaded = true;
#ifdef _WIN32
    wchar_t root[32768], folder[32768], path[32768], oldPath[32768];
    DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", root, (DWORD)(sizeof(root) / sizeof(root[0])));
    if (!size || size >= sizeof(root) / sizeof(root[0])) return;
    if (swprintf(folder, sizeof(folder) / sizeof(folder[0]), L"%ls\\Stella", root) < 0 ||
        swprintf(path, sizeof(path) / sizeof(path[0]), L"%ls\\curve-presets.txt", folder) < 0 ||
        swprintf(oldPath, sizeof(oldPath) / sizeof(oldPath[0]), L"%ls\\curve-preset.txt", folder) < 0) return;
    CreateDirectoryW(folder, NULL);
    FILE *file = _wfopen(path, L"r");
    if (!file) file = _wfopen(oldPath, L"r");
    if (!file) return;
    char line[192];
    while (gCurveCustomCount < CURVE_CUSTOM_PRESET_MAX && fgets(line, sizeof(line), file)) {
        float *points = gCurveCustomPoints[gCurveCustomCount];
        if (sscanf(line, "%f , %f , %f , %f", &points[0], &points[1], &points[2], &points[3]) != 4) continue;
        bool valid = true;
        for (int i = 0; i < 4; i++) if (!isfinite(points[i])) valid = false;
        if (!valid) continue;
        points[0] = fmaxf(0.f, fminf(1.f, points[0]));
        points[2] = fmaxf(0.f, fminf(1.f, points[2]));
        points[1] = fmaxf(-1.f, fminf(2.f, points[1]));
        points[3] = fmaxf(-1.f, fminf(2.f, points[3]));
        gCurveCustomCount++;
    }
    fclose(file);
#endif
}

static void TimelineCurvePresetSave(void) {
#ifdef _WIN32
    wchar_t root[32768], folder[32768], path[32768];
    DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", root, (DWORD)(sizeof(root) / sizeof(root[0])));
    if (!size || size >= sizeof(root) / sizeof(root[0])) return;
    if (swprintf(folder, sizeof(folder) / sizeof(folder[0]), L"%ls\\Stella", root) < 0 ||
        swprintf(path, sizeof(path) / sizeof(path[0]), L"%ls\\curve-presets.txt", folder) < 0) return;
    CreateDirectoryW(folder, NULL);
    FILE *file = _wfopen(path, L"w");
    if (!file) return;
    for (int i = 0; i < gCurveCustomCount; i++)
        fprintf(file, "%.6f,%.6f,%.6f,%.6f\n", gCurveCustomPoints[i][0], gCurveCustomPoints[i][1],
                gCurveCustomPoints[i][2], gCurveCustomPoints[i][3]);
    fclose(file);
#endif
}

static void TimelineCurvePresetDelete(int index) {
    if (index < 0 || index >= gCurveCustomCount) return;
    for (int i = index; i + 1 < gCurveCustomCount; i++)
        memcpy(gCurveCustomPoints[i], gCurveCustomPoints[i + 1], sizeof(gCurveCustomPoints[i]));
    gCurveCustomCount--;
    if (gCurvePreset == index + 4) gCurvePreset = -1;
    else if (gCurvePreset > index + 4) gCurvePreset--;
    int rowsWithAdd = gCurveCustomCount > 0
        ? (gCurveCustomCount + CURVE_CUSTOM_PRESET_COLUMNS) / CURVE_CUSTOM_PRESET_COLUMNS : 0;
    int maxScroll = rowsWithAdd - CURVE_CUSTOM_PRESET_VISIBLE_ROWS;
    if (maxScroll < 0) maxScroll = 0;
    if (gCurveCustomScroll > maxScroll) gCurveCustomScroll = maxScroll;
    gCurvePresetContextIndex = -1;
    TimelineCurvePresetSave();
}

static int TimelineCurveDataKeyIndex(void) {
    if (gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return -1;
    TimelineClipUi *clip = &gTimelineClips[gTimelineSelected];
    int key = TimelineSelectedKeyframeIndex(gTimelineSelected);
    if (key < 0 || key >= clip->keyframeCount) return -1;
    /* The last key has no outgoing segment, so edit the segment before it. */
    if (key == clip->keyframeCount - 1 && key > 0) key--;
    return key;
}

static void TimelineCurveSelectKey(void) {
    TimelineCurvePresetLoad();
    if (gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return;
    TimelineClipUi *clip = &gTimelineClips[gTimelineSelected];
    snprintf(gCurveBoundClipId, sizeof(gCurveBoundClipId), "%s", clip->id);
    if (clip->keyframeCount <= 0) {
        gCurveBoundKeyTime = -1.f;
        gCurvePreset = -1;
        return;
    }
    int selected = TimelineSelectedKeyframeIndex(gTimelineSelected);
    if (selected < 0) {
        selected = 0;
        float best = FLT_MAX;
        for (int i = 0; i < clip->keyframeCount; i++) {
            float distance = fabsf(clip->keyframes[i].time - gPlayhead);
            if (distance < best) { best = distance; selected = i; }
        }
        gSelectedKeyframeClip = gTimelineSelected;
        gSelectedKeyframeTime = clip->keyframes[selected].time;
    }
    int curveKey = selected == clip->keyframeCount - 1 && selected > 0 ? selected - 1 : selected;
    memcpy(gCurvePoints, clip->keyframes[curveKey].curve, sizeof(gCurvePoints));
    gCurvePreset = -1;
    for (int i = 0; i < 4; i++) {
        bool same = true;
        for (int p = 0; p < 4; p++) if (fabsf(gCurvePoints[p] - gCurvePresetPoints[i][p]) > .015f) same = false;
        if (same) { gCurvePreset = i; break; }
    }
    for (int i = 0; i < gCurveCustomCount; i++) {
        bool same = true;
        for (int p = 0; p < 4; p++) if (fabsf(gCurvePoints[p] - gCurveCustomPoints[i][p]) > .015f) same = false;
        if (same) { gCurvePreset = i + 4; break; }
    }
    snprintf(gCurveBoundClipId, sizeof(gCurveBoundClipId), "%s", clip->id);
    gCurveBoundKeyTime = gSelectedKeyframeTime;
}

static void TimelineCurveApply(bool live) {
    if (gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return;
    int key = TimelineCurveDataKeyIndex();
    if (key < 0) return;
    TimelineClipUi *clip = &gTimelineClips[gTimelineSelected];
    memcpy(clip->keyframes[key].curve, gCurvePoints, sizeof(gCurvePoints));
    (void)PlutoTimelineSetKeyframeCurve(clip->keyframes[key].time, gCurvePoints, live);
    TimelineCurveGraphRangeInvalidate();
}

static float TimelineCurveEase(float amount, const float curve[4]) {
    amount = fmaxf(0.f, fminf(1.f, amount));
    float lo = 0.f, hi = 1.f;
    for (int i = 0; i < 18; i++) {
        float t = (lo + hi) * .5f, u = 1.f - t;
        float x = 3.f * u * u * t * curve[0] + 3.f * u * t * t * curve[2] + t * t * t;
        if (x < amount) lo = t; else hi = t;
    }
    float t = (lo + hi) * .5f, u = 1.f - t;
    return 3.f * u * u * t * curve[1] + 3.f * u * t * t * curve[3] + t * t * t;
}

static float TimelineCurveZoomSpan(void) {
    return fmaxf(.75f, fminf(12.f, gCurveZoom));
}

static void TimelineCurveClampPan(void) {
    float span = TimelineCurveZoomSpan();
    /* Keep a visible edge of the curve in the viewport while panning so the
       hand tool can never lose the data off-screen. */
    float limit = fmaxf(0.f, .35f + (span - 1.f) * .5f);
    gCurvePanX = fmaxf(-limit, fminf(limit, gCurvePanX));
    gCurvePanY = fmaxf(-limit, fminf(limit, gCurvePanY));
}

static Vector2 TimelineCurveGraphPoint(Rectangle graph, float x, float y) {
    TimelineCurveClampPan();
    float span = TimelineCurveZoomSpan();
    return (Vector2){graph.x + graph.width * (.5f + (x - .5f) * span + gCurvePanX),
                     graph.y + graph.height * (.5f - (y - .5f) * span + gCurvePanY)};
}

static void TimelineCurveGraphRangeCompute(const TimelineClipUi *clip, float *minimum, float *maximum) {
    float lo = FLT_MAX, hi = -FLT_MAX;
    int channel = TimelineCurveActiveField();
    int previous = -1;
    float previousValue = 0.f;
    for (int i = 0; i < clip->keyframeCount; i++) {
        const TimelineKeyframeUi *key = &clip->keyframes[i];
        float currentValue = 0.f;
        if (!TimelineCurveChannelValue(key, channel, &currentValue)) continue;
        lo = fminf(lo, currentValue);
        hi = fmaxf(hi, currentValue);
        if (previous >= 0) {
            const TimelineKeyframeUi *prior = &clip->keyframes[previous];
            float delta = currentValue - previousValue;
            /* Include temporal-Bezier overshoot in the fitted range so a fast
               ease cannot slam the value curve into the graph's top/bottom. */
            for (int sample = 1; sample < 32; sample++) {
                float t = sample / 32.f;
                float value = previousValue + delta * TimelineCurveEase(t, prior->curve);
                lo = fminf(lo, value);
                hi = fmaxf(hi, value);
            }
        }
        previous = i;
        previousValue = currentValue;
    }
    if (lo == FLT_MAX) { lo = 0.f; hi = 1.f; }
    float padding = (hi - lo) > .0001f ? (hi - lo) * .14f : fmaxf(1.f, fabsf(lo) * .1f);
    *minimum = lo - padding;
    *maximum = hi + padding;
}

static void TimelineCurveGraphRangeInvalidate(void) {
    gCurveGraphRangeValid = false;
}

static void TimelineCurveGraphRange(const TimelineClipUi *clip, float *minimum, float *maximum) {
    if (!clip || !minimum || !maximum) return;
    const int channel = TimelineCurveActiveField();
    if (!gCurveGraphRangeValid || gCurveGraphRangeChannel != channel ||
        strcmp(gCurveGraphRangeClipId, clip->id) != 0) {
        TimelineCurveGraphRangeCompute(clip, &gCurveGraphRangeMin, &gCurveGraphRangeMax);
        snprintf(gCurveGraphRangeClipId, sizeof(gCurveGraphRangeClipId), "%s", clip->id);
        gCurveGraphRangeChannel = channel;
        gCurveGraphRangeValid = true;
    }
    *minimum = gCurveGraphRangeMin;
    *maximum = gCurveGraphRangeMax;
}

static int TimelineCurveFindFrame(const TimelineClipUi *clip, float at) {
    for (int i = 0; i < clip->keyframeCount; i++)
        if (fabsf(clip->keyframes[i].time - at) < .00005f) return i;
    return -1;
}

static void TimelineCurveGraphDrawSeries(const TimelineClipUi *clip, Rectangle graph, int field,
                                         float minimum, float maximum, Color color) {
    int first = -1, previous = -1;
    float firstValue = 0.f, previousValue = 0.f;
    float duration = fmaxf(.001f, clip->duration);
    float left = clip->start;
    for (int i = 0; i < clip->keyframeCount; i++) {
        const TimelineKeyframeUi *key = &clip->keyframes[i];
        float value = 0.f;
        if (!TimelineCurveChannelValue(key, field, &value)) continue;
        if (first < 0) {
            first = previous = i;
            firstValue = previousValue = value;
            float y = (value - minimum) / (maximum - minimum);
            Vector2 a = TimelineCurveGraphPoint(graph, 0.f, y);
            Vector2 b = TimelineCurveGraphPoint(graph, (key->time - left) / duration, y);
            DrawLineEx(a, b, 2.f, color);
        } else {
            const TimelineKeyframeUi *aKey = &clip->keyframes[previous];
            float x0 = (aKey->time - left) / duration, x1 = (key->time - left) / duration;
            float y0 = (previousValue - minimum) / (maximum - minimum);
            float y1 = (value - minimum) / (maximum - minimum);
            Vector2 prior = TimelineCurveGraphPoint(graph, x0, y0);
            if (TimelineCurveChannelIsDiscrete(field)) {
                Vector2 horizontal = TimelineCurveGraphPoint(graph, x1, y0);
                DrawLineEx(prior, horizontal, 2.f, color);
                Vector2 vertical = TimelineCurveGraphPoint(graph, x1, y1);
                DrawLineEx(horizontal, vertical, 2.f, color);
            } else {
                for (int sample = 1; sample <= 28; sample++) {
                    float amount = sample / 28.f;
                    float eased = TimelineCurveEase(amount, aKey->curve);
                    Vector2 next = TimelineCurveGraphPoint(graph, x0 + (x1 - x0) * amount,
                        (previousValue + (value - previousValue) * eased - minimum) / (maximum - minimum));
                    DrawLineEx(prior, next, 2.f, color);
                    prior = next;
                }
            }
            previous = i;
            previousValue = value;
        }
    }
    if (first >= 0) {
        const TimelineKeyframeUi *last = &clip->keyframes[previous];
        float y = (previousValue - minimum) / (maximum - minimum);
        Vector2 a = TimelineCurveGraphPoint(graph, (last->time - left) / duration, y);
        Vector2 b = TimelineCurveGraphPoint(graph, 1.f, y);
        DrawLineEx(a, b, 2.f, color);
    }
    (void)firstValue;
}

static bool TimelineCurveGraphNearestKey(const TimelineClipUi *clip, Rectangle graph, Vector2 mouse,
                                         float minimum, float maximum, int *keyOut, int *fieldOut) {
    float best = 17.f;
    int bestKey = -1, bestField = -1;
    float duration = fmaxf(.001f, clip->duration);
    int field = TimelineCurveActiveField();
    for (int key = 0; key < clip->keyframeCount; key++) {
        float value = 0.f;
        if (!TimelineCurveChannelValue(&clip->keyframes[key], field, &value)) continue;
        float x = (clip->keyframes[key].time - clip->start) / duration;
        float y = (value - minimum) / (maximum - minimum);
        Vector2 point = TimelineCurveGraphPoint(graph, x, y);
        if (!CheckCollisionPointRec(point, graph)) continue;
        float distance = hypotf(mouse.x - point.x, mouse.y - point.y);
        if (distance < best) {
            best = distance; bestKey = key; bestField = field;
        }
    }
    if (bestKey < 0) return false;
    *keyOut = bestKey;
    *fieldOut = bestField;
    return true;
}

static bool TimelineCurveGraphSetValue(float at, int field, float value) {
    if (field < 0 || field >= gCurveChannelCount || gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return false;
    if (TimelineCurveChannelIsDiscrete(field)) value = value >= 0.5f ? 1.f : 0.f;
    char escapedPath[256], updates[512];
    PlutoJsonEscape(TimelineCurveFieldPath(field), escapedPath, sizeof(escapedPath));
    snprintf(updates, sizeof(updates), "[{\"path\":\"%s\",\"value\":%.6f}]", escapedPath, value);
    if (!PlutoTimelineSetPropertiesAtJsonMode(updates, at, true)) return false;
    TimelineClipUi *clip = &gTimelineClips[gTimelineSelected];
    int key = TimelineCurveFindFrame(clip, at);
    if (key >= 0) {
        TimelineCurveChannelUi *channel = &gCurveChannels[field];
        if (channel->legacyField >= 0) {
            clip->keyframes[key].value[channel->legacyField] = value;
            /* Reflect transform key edits in the inspector while the drag is
               active; the fast backend path deliberately skips full hydration. */
            PlutoApplyKeyframeValues();
        } else for (int i = 0; i < clip->keyframes[key].propertyCount; i++)
            if (strcmp(TimelineCurveCanonicalPath(clip->keyframes[key].properties[i].path), channel->path) == 0)
                clip->keyframes[key].properties[i].value = value;
    }
    return true;
}

static void TimelineCurveLogic(void) {
    if (!STELLA_GRAPH_EDITOR_ENABLED) {
        /* Retain the editor code, but prevent stale state from reserving space,
           intercepting input, or showing the panel while it is disabled. */
        gCurveEditorOpen = false;
        gCurvePopupRect = (Rectangle){0, 0, 0, 0};
        gCurveButtonBounds = (Rectangle){0, 0, 0, 0};
        gCurvePresetContextIndex = -1;
        gCurveDragValueField = -1;
        gCurveHandPanning = false;
        gCurveTimelineScrubbing = false;
        gCurveGraphScrubbing = false;
        gCurvePaneResizing = false;
        gCurveDragPointerReady = false;
        return;
    }
    if (gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) {
        gCurveEditorOpen = false;
        gCurveDragValueField = -1;
        gCurveHandPanning = false;
        gCurveTimelineScrubbing = false;
        gCurveGraphScrubbing = false;
        gCurvePaneResizing = false;
        gCurveDragPointerReady = false;
        gTimelineScrubbing = false;
        return;
    }
    TimelineCurvePresetLoad();
    Vector2 mouse = (GetMousePosition)();
    Rectangle panel = TimelineCurvePopupBounds();
    gCurvePopupRect = gCurveEditorOpen ? panel : (Rectangle){0,0,0,0};
    Rectangle button = gCurveButtonBounds;
    bool shortcutToggle = gShiftDown && IsKeyPressed(KEY_G) && !StellaKeyboardInputCaptured();
    if ((IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, button)) || shortcutToggle) {
        gCurveEditorOpen = !gCurveEditorOpen;
        if (gCurveEditorOpen) {
            TimelineCurveSelectKey();
            TimelineCurveGraphRangeInvalidate();
        }
        else {
            gCurvePresetContextIndex = -1;
            gCurveTimelineScrubbing = false;
            gCurveGraphScrubbing = false;
            gTimelineScrubbing = false;
            gCurveDragValueField = -1;
            gCurveDragPointerReady = false;
        }
        return;
    }
    if (!gCurveEditorOpen) return;
    if (panel.width <= 1.f || panel.height <= 1.f) return;
    TimelineClipUi *clip = &gTimelineClips[gTimelineSelected];
    bool selectedKeyValid = TimelineSelectedKeyframeIndex(gTimelineSelected) >= 0;
    if (strcmp(gCurveBoundClipId, clip->id) != 0 ||
        (selectedKeyValid && fabsf(gCurveBoundKeyTime - gSelectedKeyframeTime) > .001f))
        TimelineCurveSelectKey();
    TimelineCurveChannelsBuild(clip);

    Rectangle close = {panel.x + panel.width - 30.f, panel.y + 5.f, 22.f, 22.f};
    Rectangle graph = TimelineCurveGraphRect(panel);
    Rectangle timeline = TimelineCurveTimelineRect(panel);
    Rectangle splitter = TimelineCurveSplitterRect(panel, timeline);
    if (CheckCollisionPointRec(mouse, splitter)) gResize = 1;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, close)) {
        gCurveEditorOpen = false; gCurveDragValueField = -1;
        gCurvePresetContextIndex = -1;
        gCurveTimelineScrubbing = false;
        gCurveGraphScrubbing = false;
        gCurvePaneResizing = false;
        gCurveDragPointerReady = false;
        gTimelineScrubbing = false;
        return;
    }

    if (!gCurvePaneResizing && IsMouseButtonPressed(MOUSE_BUTTON_LEFT) &&
        CheckCollisionPointRec(mouse, splitter)) {
        gCurvePaneResizing = true;
        gCurveTimelineScrubbing = false;
        gCurveGraphScrubbing = false;
        gCurveHandPanning = false;
        gCurveDragValueField = -1;
    }
    if (gCurvePaneResizing) {
        gResize = 1;
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float presetWidth = fmaxf(250.f, fminf(270.f, panel.width * .18f));
            float maxWidth = fmaxf(220.f, panel.width - presetWidth - 340.f);
            gCurveTimelinePaneWidth = Clampf(mouse.x - timeline.x - 6.f, 220.f, maxWidth);
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) gCurvePaneResizing = false;
        return;
    }

    Rectangle parameters = TimelineCurveParametersRect(panel, graph);
    int visibleParameterRows = (int)floorf(parameters.height / 34.f);
    if (visibleParameterRows < 1) visibleParameterRows = 1;
    int maxParameterScroll = gCurveChannelCount > visibleParameterRows ? gCurveChannelCount - visibleParameterRows : 0;
    float parameterWheel = GetMouseWheelMove();
    if (!gCtrlDown && CheckCollisionPointRec(mouse, parameters) && fabsf(parameterWheel) > .01f)
        gCurveParameterScroll = (int)fmaxf(0.f, fminf((float)maxParameterScroll, (float)gCurveParameterScroll - parameterWheel));
    gCurveParameterScroll = (int)fmaxf(0.f, fminf((float)maxParameterScroll, (float)gCurveParameterScroll));
    for (int rowIndex = 0; rowIndex < visibleParameterRows; rowIndex++) {
        int field = gCurveParameterScroll + rowIndex;
        if (field >= gCurveChannelCount) break;
        int parameterRow = rowIndex;
        Rectangle row = {parameters.x, parameters.y + parameterRow * 34.f, parameters.width, 32.f};
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, row)) {
            TimelineCurveSelectField(field);
            gCurvePanX = gCurvePanY = 0.f;
            gCurveZoom = 1.f;
            gCurvePresetContextIndex = -1;
            return;
        }
        parameterRow++;
    }

    Vector2 presetsOrigin = TimelineCurvePresetsOrigin(panel, graph);
    const float presetX = presetsOrigin.x, presetY = presetsOrigin.y;
    for (int i = 0; i < 4; i++) {
        Rectangle tile = {presetX + i * CURVE_PRESET_STEP, presetY, CURVE_PRESET_TILE_SIZE, CURVE_PRESET_TILE_SIZE};
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, tile)) {
            memcpy(gCurvePoints, gCurvePresetPoints[i], sizeof(gCurvePoints));
            gCurvePreset = i;
            gCurvePresetContextIndex = -1;
            TimelineCurveApply(false);
            return;
        }
    }
    Rectangle customArea = {presetX, panel.y + CURVE_CUSTOM_START_Y, 190.f,
                            CURVE_CUSTOM_PRESET_VISIBLE_ROWS * CURVE_CUSTOM_ROW_STEP - 4.f};
    int customRowsWithAdd = gCurveCustomCount > 0
        ? (gCurveCustomCount + CURVE_CUSTOM_PRESET_COLUMNS) / CURVE_CUSTOM_PRESET_COLUMNS : 0;
    int maxScroll = customRowsWithAdd > CURVE_CUSTOM_PRESET_VISIBLE_ROWS
        ? customRowsWithAdd - CURVE_CUSTOM_PRESET_VISIBLE_ROWS : 0;
    gCurveCustomScroll = (int)fmaxf(0.f, fminf((float)maxScroll, (float)gCurveCustomScroll));
    float curveWheel = GetMouseWheelMove();
    if (gCtrlDown && fabsf(curveWheel) > .01f && CheckCollisionPointRec(mouse, graph)) {
        const float oldZoom = TimelineCurveZoomSpan();
        const float newZoom = fmaxf(.75f, fminf(12.f, oldZoom * powf(1.15f, curveWheel)));
        float sx = (mouse.x - graph.x) / graph.width;
        float sy = (mouse.y - graph.y) / graph.height;
        float anchorX = ((sx - .5f - gCurvePanX) / oldZoom) + .5f;
        float anchorY = ((.5f + gCurvePanY - sy) / oldZoom) + .5f;
        gCurveZoom = newZoom;
        gCurvePanX = sx - .5f - (anchorX - .5f) * newZoom;
        gCurvePanY = sy - .5f + (anchorY - .5f) * newZoom;
        TimelineCurveClampPan();
    } else if (!gCtrlDown && CheckCollisionPointRec(mouse, customArea) && fabsf(curveWheel) > .01f) {
        gCurveCustomScroll = (int)fmaxf(0.f, fminf((float)maxScroll, (float)gCurveCustomScroll - curveWheel));
    }
    int firstCustom = gCurveCustomScroll * CURVE_CUSTOM_PRESET_COLUMNS;
    int plusSlot = gCurveCustomCount - firstCustom;
    Rectangle plus = gCurveCustomCount == 0
        ? (Rectangle){presetX + CURVE_PRESET_STEP * 4.f, presetY, CURVE_PRESET_TILE_SIZE, CURVE_PRESET_TILE_SIZE}
        : (plusSlot >= 0 && plusSlot < CURVE_CUSTOM_PRESET_COLUMNS * CURVE_CUSTOM_PRESET_VISIBLE_ROWS
            ? (Rectangle){presetX + (plusSlot % CURVE_CUSTOM_PRESET_COLUMNS) * CURVE_PRESET_STEP,
                          panel.y + CURVE_CUSTOM_START_Y + (plusSlot / CURVE_CUSTOM_PRESET_COLUMNS) * CURVE_CUSTOM_ROW_STEP,
                          CURVE_PRESET_TILE_SIZE, CURVE_PRESET_TILE_SIZE}
            : (Rectangle){-1000.f, -1000.f, 1.f, 1.f});
    int contextTile = -1;
    for (int visible = 0; visible < CURVE_CUSTOM_PRESET_COLUMNS * CURVE_CUSTOM_PRESET_VISIBLE_ROWS; visible++) {
        int index = firstCustom + visible;
        if (index >= gCurveCustomCount) break;
        Rectangle tile = {presetX + (visible % CURVE_CUSTOM_PRESET_COLUMNS) * CURVE_PRESET_STEP,
                          panel.y + CURVE_CUSTOM_START_Y + (visible / CURVE_CUSTOM_PRESET_COLUMNS) * CURVE_CUSTOM_ROW_STEP,
                          CURVE_PRESET_TILE_SIZE, CURVE_PRESET_TILE_SIZE};
        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && CheckCollisionPointRec(mouse, tile)) {
            gCurvePresetContextIndex = index;
            float menuX = fminf(tile.x, panel.x + panel.width - 90.f);
            float menuY = tile.y + tile.height + 2.f;
            if (menuY + 27.f > panel.y + panel.height - 4.f) menuY = tile.y - 29.f;
            gCurvePresetContextRect = (Rectangle){menuX, menuY, 82.f, 27.f};
            contextTile = index;
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, tile)) {
            memcpy(gCurvePoints, gCurveCustomPoints[index], sizeof(gCurvePoints));
            gCurvePreset = index + 4;
            gCurvePresetContextIndex = -1;
            TimelineCurveApply(false);
            return;
        }
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, plus)) {
        if (gCurveCustomCount < CURVE_CUSTOM_PRESET_MAX) {
            memcpy(gCurveCustomPoints[gCurveCustomCount], gCurvePoints, sizeof(gCurvePoints));
            gCurvePreset = gCurveCustomCount + 4;
            gCurveCustomCount++;
            int rowsWithAdd = (gCurveCustomCount + CURVE_CUSTOM_PRESET_COLUMNS) / CURVE_CUSTOM_PRESET_COLUMNS;
            int scrollToAdd = rowsWithAdd > CURVE_CUSTOM_PRESET_VISIBLE_ROWS
                ? rowsWithAdd - CURVE_CUSTOM_PRESET_VISIBLE_ROWS : 0;
            if (gCurveCustomScroll < scrollToAdd) gCurveCustomScroll = scrollToAdd;
            TimelineCurvePresetSave();
        }
        gCurvePresetContextIndex = -1;
        return;
    }
    Rectangle deleteItem = gCurvePresetContextRect;
    if (gCurvePresetContextIndex >= 0) {
        if (IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE)) {
            TimelineCurvePresetDelete(gCurvePresetContextIndex);
            return;
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, deleteItem)) {
            TimelineCurvePresetDelete(gCurvePresetContextIndex);
            return;
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !CheckCollisionPointRec(mouse, deleteItem) &&
            !CheckCollisionPointRec(mouse, panel) && contextTile < 0) gCurvePresetContextIndex = -1;
    }

    Rectangle zoom = TimelineCurveZoomRect(panel, graph);
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, zoom))
        gCurveZoom = .75f + fmaxf(0.f, fminf(1.f, (mouse.x - zoom.x) / zoom.width)) * 11.25f;
    if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, (Rectangle){zoom.x - 7.f, zoom.y - 9.f, zoom.width + 14.f, 21.f}))
        gCurveZoom = .75f + fmaxf(0.f, fminf(1.f, (mouse.x - zoom.x) / zoom.width)) * 11.25f;
    TimelineCurveClampPan();

    float minimum, maximum;
    TimelineCurveGraphRange(clip, &minimum, &maximum);
    bool graphLeftPressed = IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mouse, graph);
    bool graphPointPressed = false;
    float graphPlayheadAmount = fmaxf(0.f, fminf(1.f, (gPlayhead - clip->start) / fmaxf(.001f, clip->duration)));
    float graphPlayheadX = TimelineCurveGraphPoint(graph, graphPlayheadAmount, .5f).x;
    Rectangle graphPlayheadHandle = {graphPlayheadX - 8.f, graph.y - 2.f, 16.f, 11.f};
    bool graphPlayheadPressed = graphLeftPressed && CheckCollisionPointRec(mouse, graphPlayheadHandle);
    if (graphPlayheadPressed) {
        graphPointPressed = true;
        gCurveGraphScrubbing = true;
        gCurveTimelineScrubbing = false;
        gTimelineScrubbing = true;
        gCurveDragValueField = -1;
    } else if (graphLeftPressed) {
        int key = -1, field = -1;
        if (TimelineCurveGraphNearestKey(clip, graph, mouse, minimum, maximum, &key, &field)) {
            graphPointPressed = true;
            gCurveDragValueField = field;
            gCurveDragValueTime = clip->keyframes[key].time;
            gCurveDragMin = minimum;
            gCurveDragMax = maximum;
            float value = 0.f;
            (void)TimelineCurveChannelValue(&clip->keyframes[key], field, &value);
            float nx = (clip->keyframes[key].time - clip->start) / fmaxf(.001f, clip->duration);
            float ny = (value - minimum) / fmaxf(.0001f, maximum - minimum);
            Vector2 point = TimelineCurveGraphPoint(graph, nx, ny);
            gCurveDragPointerOffset = (Vector2){mouse.x - point.x, mouse.y - point.y};
            gCurveDragSmoothedPointer = mouse;
            gCurveDragPointerReady = true;
            gSelectedKeyframeClip = gTimelineSelected;
            gSelectedKeyframeTime = gCurveDragValueTime;
            TimelineCurveSelectKey();
        }
    }
    bool panPressed = (gTimelineTool == 1 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) || IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE);
    if (!graphPointPressed && !gCurveGraphScrubbing && CheckCollisionPointRec(mouse, graph) && panPressed) {
        gCurveHandPanning = true;
        gCurvePanMiddle = IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE);
        gCurvePanMouse = mouse;
        gCurvePanStartX = gCurvePanX;
        gCurvePanStartY = gCurvePanY;
        gCurveDragValueField = -1;
        gCurveDragPointerReady = false;
    }
    if (gCurveHandPanning && IsMouseButtonDown(gCurvePanMiddle ? MOUSE_BUTTON_MIDDLE : MOUSE_BUTTON_LEFT)) {
        const float panSensitivity = .28f / TimelineCurveZoomSpan();
        gCurvePanX = gCurvePanStartX + (mouse.x - gCurvePanMouse.x) / graph.width * panSensitivity;
        gCurvePanY = gCurvePanStartY + (mouse.y - gCurvePanMouse.y) / graph.height * panSensitivity;
        TimelineCurveClampPan();
    }
    if (gCurveHandPanning && IsMouseButtonReleased(gCurvePanMiddle ? MOUSE_BUTTON_MIDDLE : MOUSE_BUTTON_LEFT))
        gCurveHandPanning = false;

    if (graphLeftPressed && !graphPointPressed && !gCurveGraphScrubbing && gTimelineTool != 1) {
        gCurveGraphScrubbing = true;
        gCurveTimelineScrubbing = false;
        gTimelineScrubbing = true;
        gCurveDragValueField = -1;
    }
    if (gCurveGraphScrubbing) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            float span = TimelineCurveZoomSpan();
            float amount = (((mouse.x - graph.x) / fmaxf(1.f, graph.width) - .5f - gCurvePanX) / span) + .5f;
            amount = fmaxf(0.f, fminf(1.f, amount));
            float frameRate = (float)fmaxf(1, gPreviewFps);
            float nextPlayhead = roundf((clip->start + amount * fmaxf(.001f, clip->duration)) * frameRate) / frameRate;
            nextPlayhead = fmaxf(clip->start, fminf(clip->start + clip->duration, nextPlayhead));
            if (fabsf(nextPlayhead - gPlayhead) > .0001f) {
                gPlayhead = nextPlayhead;
                TimelineEnsurePlayheadVisible();
                gPreviewDirty = true;
            }
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            gCurveGraphScrubbing = false;
            gTimelineScrubbing = false;
            gPreviewDirty = true;
            gPreviewDebounce = 1.f;
        }
    }
    bool curvePointDrag = gCurveDragValueField >= 0 &&
        (IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonReleased(MOUSE_BUTTON_LEFT));
    if (curvePointDrag) {
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) || !gCurveDragPointerReady) {
            gCurveDragSmoothedPointer = mouse;
            gCurveDragPointerReady = true;
        } else {
            float dt = fmaxf(.001f, fminf(.05f, gDt));
            float smooth = 1.f - expf(-32.f * dt);
            gCurveDragSmoothedPointer.x += (mouse.x - gCurveDragSmoothedPointer.x) * smooth;
            gCurveDragSmoothedPointer.y += (mouse.y - gCurveDragSmoothedPointer.y) * smooth;
        }
        float pointX = gCurveDragSmoothedPointer.x - gCurveDragPointerOffset.x;
        /* Keep vertical value edits directly under the pointer. Smoothing the
           value axis made small graph drags appear to do nothing; time motion
           remains smoothed to avoid jitter. Screen-up maps to a larger value. */
        float pointY = mouse.y - gCurveDragPointerOffset.y;
        pointX = fmaxf(graph.x, fminf(graph.x + graph.width, pointX));
        pointY = fmaxf(graph.y, fminf(graph.y + graph.height, pointY));
        float span = TimelineCurveZoomSpan();
        float nx = (((pointX - graph.x) / graph.width - .5f - gCurvePanX) / span) + .5f;
        float ny = (((graph.y + graph.height * .5f - pointY) / graph.height + gCurvePanY) / span) + .5f;
        nx = fmaxf(0.f, fminf(1.f, nx));
        ny = fmaxf(0.f, fminf(1.f, ny));
        float targetTime = clip->start + nx * fmaxf(.001f, clip->duration);
        int key = TimelineCurveFindFrame(clip, gCurveDragValueTime);
        if (key >= 0) {
            float oldTime = clip->keyframes[key].time;
            /* Preserve order while crossing another keyframe without quantizing
               to frames. A tiny sub-pixel gap avoids duplicate timestamps and
               keeps both keyframe identities stable during resorting. */
            float direction = targetTime >= oldTime ? 1.f : -1.f;
            for (int other = 0; other < clip->keyframeCount; other++) {
                if (other == key) continue;
                float otherTime = clip->keyframes[other].time;
                if (fabsf(targetTime - otherTime) < .0002f)
                    targetTime = otherTime + direction * .0002f;
            }
            targetTime = fmaxf(clip->start, fminf(clip->start + clip->duration, targetTime));
            if (fabsf(targetTime - oldTime) > .00005f &&
                PlutoTimelineMoveKeyframe(gTimelineSelected, oldTime, targetTime, true)) {
                gCurveDragValueTime = targetTime;
                gSelectedKeyframeTime = targetTime;
                gCurveBoundKeyTime = targetTime;
            }
            float value = gCurveDragMin + ny * (gCurveDragMax - gCurveDragMin);
            key = TimelineCurveFindFrame(clip, gCurveDragValueTime);
            float currentValue = 0.f;
            if (key >= 0 && TimelineCurveChannelValue(&clip->keyframes[key], gCurveDragValueField, &currentValue) &&
                fabsf(value - currentValue) > .01f)
                (void)TimelineCurveGraphSetValue(gCurveDragValueTime, gCurveDragValueField, value);
        }
    }
    if (gCurveDragValueField >= 0 && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        gCurveDragValueField = -1;
        gCurveDragValueTime = -1.f;
        gCurveDragPointerReady = false;
        PlutoTimelineEndPropertyEdit();
    }
}

static void DrawTimelineCurvePopup(void) {
    if (!gCurveEditorOpen || gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return;
    TimelineCurvePresetLoad();
    const TimelineClipUi *clip = &gTimelineClips[gTimelineSelected];
    Rectangle p = TimelineCurvePopupBounds(), timeline = TimelineCurveTimelineRect(p), graph = TimelineCurveGraphRect(p);
    if (p.width <= 1.f || p.height <= 1.f) return;
    TimelineCurveChannelsBuild(clip);
    Rectangle parameters = TimelineCurveParametersRect(p, graph);
    Vector2 presets = TimelineCurvePresetsOrigin(p, graph);
    Vector2 mouse = (GetMousePosition)();
    Color white = {236, 238, 243, 255}, muted = {165, 169, 179, 255};
    gCurvePopupRect = p;

    FillRR(p, 14.f, (Color){22, 23, 27, 255});
    DrawRectangleLinesEx(p, 1.f, (Color){47, 50, 58, 255});
    TxtAt(0, "Graph Editor", p.x + 14.f, p.y + 10.f, 13.f, white);
    char clipTitle[96];
    snprintf(clipTitle, sizeof(clipTitle), "%s", clip->label[0] ? clip->label : "Selected media");
    float clipTitleMax = p.width - 150.f;
    while (strlen(clipTitle) > 8 && TxtW(0, clipTitle, 11.f) > clipTitleMax)
        clipTitle[strlen(clipTitle) - 1] = 0;
    if (clip->label[0] && strlen(clipTitle) < strlen(clip->label) && strlen(clipTitle) > 3) {
        size_t titleLength = strlen(clipTitle);
        clipTitle[titleLength - 3] = '.';
        clipTitle[titleLength - 2] = '.';
        clipTitle[titleLength - 1] = '.';
        clipTitle[titleLength] = 0;
    }
    TxtAt(0, clipTitle, p.x + 108.f, p.y + 11.f, 11.f, muted);
    Rectangle close = {p.x + p.width - 29.f, p.y + 4.f, 22.f, 22.f};
    if (CheckCollisionPointRec(mouse, close)) FillRR(close, 6.f, (Color){52, 54, 62, 255});
    DrawIcon(I_CLOSE, (Rectangle){close.x + 5.f, close.y + 5.f, 12.f, 12.f}, muted, 0.f);

    FillRR(timeline, 7.f, (Color){18, 19, 23, 255});
    StrokeRR(timeline, 7.f, 1.f, (Color){43, 46, 53, 255});
    Rectangle splitter = TimelineCurveSplitterRect(p, timeline);
    DrawLineEx((Vector2){splitter.x + splitter.width * .5f, splitter.y + 2.f},
               (Vector2){splitter.x + splitter.width * .5f, splitter.y + splitter.height - 2.f},
               1.f, (Color){48, 50, 57, 255});
    if (CheckCollisionPointRec(mouse, splitter) || gCurvePaneResizing)
        FillRR((Rectangle){splitter.x + splitter.width * .5f - 1.f, splitter.y + splitter.height * .5f - 18.f,
                           2.f, 36.f}, 1.f, (Color){154, 159, 173, 255});
    DrawLineEx((Vector2){presets.x - 8.f, p.y + 8.f},
               (Vector2){presets.x - 8.f, p.y + p.height - 8.f}, 1.f, (Color){48, 50, 57, 255});
    FillRR(graph, 8.f, (Color){17, 18, 22, 255});
    for (int i = 1; i < 8; i++) {
        float x = graph.x + graph.width * i / 8.f, y = graph.y + graph.height * i / 8.f;
        Color grid = (i == 4) ? (Color){68, 71, 80, 255} : (Color){42, 44, 51, 255};
        DrawLineEx((Vector2){x, graph.y + 1.f}, (Vector2){x, graph.y + graph.height - 1.f}, 1.f, grid);
        DrawLineEx((Vector2){graph.x + 1.f, y}, (Vector2){graph.x + graph.width - 1.f, y}, 1.f, grid);
    }
    float minimum, maximum;
    TimelineCurveGraphRange(clip, &minimum, &maximum);
    int field = TimelineCurveActiveField();
    Color curveColor = TimelineCurveFieldColor(field);
    BeginScissorMode((int)graph.x, (int)graph.y, (int)graph.width, (int)graph.height);
    float playheadAmount = fmaxf(0.f, fminf(1.f, (gPlayhead - clip->start) / fmaxf(.001f, clip->duration)));
    float graphPlayheadX = TimelineCurveGraphPoint(graph, playheadAmount, .5f).x;
    DrawTimelinePlayhead(graphPlayheadX, graph.y, graph.height - 4.f);
    if (field >= 0 && field < gCurveChannelCount) {
        TimelineCurveGraphDrawSeries(clip, graph, field, minimum, maximum, curveColor);
        for (int i = 0; i < clip->keyframeCount; i++) {
            const TimelineKeyframeUi *key = &clip->keyframes[i];
            float value = 0.f;
            if (!TimelineCurveChannelValue(key, field, &value)) continue;
            float nx = (key->time - clip->start) / fmaxf(.001f, clip->duration);
            float ny = (value - minimum) / (maximum - minimum);
            Vector2 point = TimelineCurveGraphPoint(graph, nx, ny);
            bool selected = gSelectedKeyframeClip == gTimelineSelected && fabsf(gSelectedKeyframeTime - key->time) < .001f;
            DrawCircleV(point, selected ? 12.f : 10.f, (Color){91, 94, 103, 255});
            DrawCircleV(point, selected ? 7.f : 5.7f,
                        selected ? (Color){248, 249, 251, 255} : (Color){196, 199, 206, 255});
        }
    } else {
        const char *hint = "Add a keyframe to show animated properties";
        float width = TxtW(0, hint, 12.f);
        TxtAt(0, hint, graph.x + (graph.width - width) * .5f,
              graph.y + graph.height * .5f - 7.f, 12.f, muted);
    }
    EndScissorMode();

    TxtAt(0, "Parameters", parameters.x, parameters.y - 22.f, 14.f, muted);
    int visibleParameterRows = (int)floorf(parameters.height / 34.f);
    if (visibleParameterRows < 1) visibleParameterRows = 1;
    int maxParameterScroll = gCurveChannelCount > visibleParameterRows ? gCurveChannelCount - visibleParameterRows : 0;
    gCurveParameterScroll = (int)fmaxf(0.f, fminf((float)maxParameterScroll, (float)gCurveParameterScroll));
    BeginScissorMode((int)parameters.x, (int)parameters.y, (int)parameters.width, (int)parameters.height);
    for (int rowIndex = 0; rowIndex < visibleParameterRows; rowIndex++) {
        int f = gCurveParameterScroll + rowIndex;
        if (f >= gCurveChannelCount) break;
        int parameterRow = rowIndex;
        Rectangle row = {parameters.x, parameters.y + parameterRow * 34.f, parameters.width, 32.f};
        int selectedField = TimelineCurveActiveField();
        bool active = f == selectedField;
        bool hover = CheckCollisionPointRec(mouse, row);
        if (active || hover) FillRR(row, 6.f, active ? (Color){47, 50, 59, 255} : (Color){34, 36, 42, 255});
        DrawCircleV((Vector2){row.x + 12.f, row.y + row.height * .5f}, 4.5f, TimelineCurveFieldColor(f));
        TxtAt(0, TimelineCurveFieldName(f), row.x + 27.f, row.y + 7.f, 13.5f, active ? white : muted);
    }
    EndScissorMode();
    if (gCurveChannelCount == 0)
        TxtAt(0, "No keyed values yet", parameters.x + 5.f, parameters.y + 8.f, 13.f, muted);
    if (maxParameterScroll > 0) {
        Rectangle track = {parameters.x + parameters.width - 3.f, parameters.y, 2.f, parameters.height};
        float thumbHeight = fmaxf(16.f, track.height * visibleParameterRows / gCurveChannelCount);
        float thumbY = track.y + (track.height - thumbHeight) * gCurveParameterScroll / maxParameterScroll;
        FillRR(track, 1.f, (Color){65, 68, 77, 255});
        FillRR((Rectangle){track.x, thumbY, track.width, thumbHeight}, 1.f, (Color){158, 162, 173, 255});
    }

    TxtAt(0, "Presets", presets.x, p.y + 10.f, 14.f, muted);
    for (int i = 0; i < 4; i++) {
        Rectangle r = {presets.x + i * CURVE_PRESET_STEP, presets.y, CURVE_PRESET_TILE_SIZE, CURVE_PRESET_TILE_SIZE};
        bool over = CheckCollisionPointRec(mouse, r);
        FillRR(r, 7.f, (gCurvePreset == i || over) ? (Color){54, 57, 66, 255} : (Color){37, 39, 45, 255});
        Rectangle mini = {r.x + 6.f, r.y + 7.f, r.width - 12.f, r.height - 14.f};
        Vector2 a = {mini.x, mini.y + mini.height}, d = {mini.x + mini.width, mini.y};
        Vector2 b = {mini.x + gCurvePresetPoints[i][0] * mini.width, mini.y + mini.height - gCurvePresetPoints[i][1] * mini.height};
        Vector2 c = {mini.x + gCurvePresetPoints[i][2] * mini.width, mini.y + mini.height - gCurvePresetPoints[i][3] * mini.height};
        DrawLineEx(a, d, 1.f, (Color){82, 85, 95, 255});
        CubicStroke(a, b, c, d, 2.f, (gCurvePreset == i) ? (Color){226, 228, 233, 255} : (Color){180, 184, 192, 255});
    }
    Rectangle customArea = {presets.x, p.y + CURVE_CUSTOM_START_Y, 190.f,
                            CURVE_CUSTOM_PRESET_VISIBLE_ROWS * CURVE_CUSTOM_ROW_STEP - 4.f};
    if (gCurveCustomCount == 0) {
        Rectangle plus = {presets.x + CURVE_PRESET_STEP * 4.f, presets.y, CURVE_PRESET_TILE_SIZE, CURVE_PRESET_TILE_SIZE};
        FillRR(plus, 7.f, CheckCollisionPointRec(mouse, plus) ? (Color){58, 60, 69, 255} : (Color){40, 42, 48, 255});
        DrawIcon(I_PLUS, (Rectangle){plus.x + 12.f, plus.y + 12.f, 18.f, 18.f}, (Color){211, 213, 220, 255}, 1.f);
    }
    int rowsWithAdd = gCurveCustomCount > 0
        ? (gCurveCustomCount + CURVE_CUSTOM_PRESET_COLUMNS) / CURVE_CUSTOM_PRESET_COLUMNS : 0;
    int maxScroll = rowsWithAdd > CURVE_CUSTOM_PRESET_VISIBLE_ROWS
        ? rowsWithAdd - CURVE_CUSTOM_PRESET_VISIBLE_ROWS : 0;
    gCurveCustomScroll = (int)fmaxf(0.f, fminf((float)maxScroll, (float)gCurveCustomScroll));
    int firstCustom = gCurveCustomScroll * CURVE_CUSTOM_PRESET_COLUMNS;
    for (int visible = 0; visible < CURVE_CUSTOM_PRESET_COLUMNS * CURVE_CUSTOM_PRESET_VISIBLE_ROWS; visible++) {
        int index = firstCustom + visible;
        if (index >= gCurveCustomCount) break;
        Rectangle r = {presets.x + (visible % CURVE_CUSTOM_PRESET_COLUMNS) * CURVE_PRESET_STEP,
                       p.y + CURVE_CUSTOM_START_Y + (visible / CURVE_CUSTOM_PRESET_COLUMNS) * CURVE_CUSTOM_ROW_STEP,
                       CURVE_PRESET_TILE_SIZE, CURVE_PRESET_TILE_SIZE};
        bool over = CheckCollisionPointRec(mouse, r);
        FillRR(r, 7.f, (gCurvePreset == index + 4 || over) ? (Color){54, 57, 66, 255} : (Color){37, 39, 45, 255});
        Rectangle mini = {r.x + 6.f, r.y + 7.f, r.width - 12.f, r.height - 14.f};
        Vector2 a = {mini.x, mini.y + mini.height}, d = {mini.x + mini.width, mini.y};
        Vector2 b = {mini.x + gCurveCustomPoints[index][0] * mini.width, mini.y + mini.height - gCurveCustomPoints[index][1] * mini.height};
        Vector2 c = {mini.x + gCurveCustomPoints[index][2] * mini.width, mini.y + mini.height - gCurveCustomPoints[index][3] * mini.height};
        DrawLineEx(a, d, 1.f, (Color){82, 85, 95, 255});
        CubicStroke(a, b, c, d, 2.f, (gCurvePreset == index + 4) ? (Color){226, 228, 233, 255} : (Color){180, 184, 192, 255});
    }
    if (gCurveCustomCount > 0) {
        int plusSlot = gCurveCustomCount - firstCustom;
        if (plusSlot >= 0 && plusSlot < CURVE_CUSTOM_PRESET_COLUMNS * CURVE_CUSTOM_PRESET_VISIBLE_ROWS) {
            Rectangle plus = {presets.x + (plusSlot % CURVE_CUSTOM_PRESET_COLUMNS) * CURVE_PRESET_STEP,
                              p.y + CURVE_CUSTOM_START_Y + (plusSlot / CURVE_CUSTOM_PRESET_COLUMNS) * CURVE_CUSTOM_ROW_STEP,
                              CURVE_PRESET_TILE_SIZE, CURVE_PRESET_TILE_SIZE};
            FillRR(plus, 7.f, CheckCollisionPointRec(mouse, plus) ? (Color){58, 60, 69, 255} : (Color){40, 42, 48, 255});
            DrawIcon(I_PLUS, (Rectangle){plus.x + 12.f, plus.y + 12.f, 18.f, 18.f}, (Color){211, 213, 220, 255}, 1.f);
        }
    }
    if (maxScroll > 0) {
        float trackX = customArea.x + customArea.width - 3.f;
        FillRR((Rectangle){trackX, customArea.y, 2.f, customArea.height}, 1.f, (Color){65, 68, 77, 255});
        float thumbH = customArea.height * CURVE_CUSTOM_PRESET_VISIBLE_ROWS / rowsWithAdd;
        float thumbY = customArea.y + (customArea.height - thumbH) * gCurveCustomScroll / maxScroll;
        FillRR((Rectangle){trackX, thumbY, 2.f, thumbH}, 1.f, (Color){158, 162, 173, 255});
    }
    if (gCurvePresetContextIndex >= 0) {
        Rectangle menu = gCurvePresetContextRect;
        FillRR(menu, 6.f, (Color){43, 45, 52, 255});
        StrokeRR(menu, 6.f, 1.f, (Color){92, 96, 106, 255});
        TxtAt(0, "Delete preset", menu.x + 8.f, menu.y + 5.f, 12.f,
              CheckCollisionPointRec(mouse, menu) ? (Color){255, 160, 160, 255} : white);
    }

    Rectangle zoom = TimelineCurveZoomRect(p, graph);
    FillRR(zoom, 2.f, (Color){75, 77, 85, 255});
    float t = (gCurveZoom - .75f) / 11.25f;
    DrawCircleV((Vector2){zoom.x + t * zoom.width, zoom.y + 1.5f}, 5.f, (Color){211, 213, 220, 255});
    DrawIcon(I_ZOOM_OUT, (Rectangle){graph.x + 3.f, zoom.y - 7.f, 14.f, 14.f}, muted, 0.f);
    DrawIcon(I_ZOOM_IN, (Rectangle){zoom.x + zoom.width + 7.f, zoom.y - 7.f, 14.f, 14.f}, muted, 0.f);
}
static bool TimelineKeyframeAtPointer(Vector2 mouse) {
    for (int i = 0; i < gTimelineClipCount; i++) {
        if (!gTimelineClipDeclared[i]) continue;
        Clay_BoundingBox bounds = Clay_GetElementData(CLAY_IDI("TimelineClip", i)).boundingBox;
        if (TimelineKeyframeHit(i, bounds, mouse) >= 0) return true;
    }
    return false;
}

/* Add an edit at the playhead without requiring a second click on a clip.
   Snapshot clip IDs because each split refreshes/reorders the Rust timeline. */
/* Plain K and the toolbar action split only the primary selected clip.
   If it is linked to source audio, timeline-core treats that pair as one edit
   unit and splits the partner automatically. Shift+K uses the all-layer path. */
static int TimelineCutSelectedAtPlayhead(void) {
    if (gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return 0;
    TimelineClipUi *clip = &gTimelineClips[gTimelineSelected];
    if (gPlayhead <= clip->start + .001f ||
        gPlayhead >= clip->start + clip->duration - .001f) return 0;
    return PlutoTimelineSplit(gTimelineSelected, gPlayhead) ? 1 : 0;
}

static int TimelineCutAtPlayhead(bool includeVideo, bool includeAudio) {
    char splitIds[MAX_TIMELINE_CLIPS][64];
    int splitCount = 0;
    for (int i = 0; i < gTimelineClipCount && splitCount < MAX_TIMELINE_CLIPS; i++) {
        const TimelineClipUi *clip = &gTimelineClips[i];
        bool isVideo = TimelineTrackIsVideo(clip->track);
        bool isAudio = TimelineTrackIsAudio(clip->track);
        if ((!isVideo || !includeVideo) && (!isAudio || !includeAudio)) continue;
        /* The video half of a linked pair already splits its audio partner. */
        if (includeVideo && includeAudio && isAudio && clip->linkedId[0]) continue;
        if (gPlayhead <= clip->start + .001f ||
            gPlayhead >= clip->start + clip->duration - .001f) continue;
        snprintf(splitIds[splitCount++], sizeof(splitIds[0]), "%s", clip->id);
    }

    int splitDone = 0;
    for (int n = 0; n < splitCount; n++) {
        for (int i = 0; i < gTimelineClipCount; i++) {
            TimelineClipUi *clip = &gTimelineClips[i];
            if (strcmp(clip->id, splitIds[n]) != 0) continue;
            bool isVideo = TimelineTrackIsVideo(clip->track);
            bool isAudio = TimelineTrackIsAudio(clip->track);
            if ((!isVideo || !includeVideo) && (!isAudio || !includeAudio)) break;
            if (gPlayhead > clip->start + .001f &&
                gPlayhead < clip->start + clip->duration - .001f &&
                PlutoTimelineSplit(i, gPlayhead)) splitDone++;
            break;
        }
    }
    return splitDone;
}

static int TimelineClipStartCompare(const void *left, const void *right) {
    int a = *(const int *)left, b = *(const int *)right;
    float delta = gTimelineClips[a].start - gTimelineClips[b].start;
    if (delta < -0.000001f) return -1;
    if (delta > 0.000001f) return 1;
    return a < b ? -1 : a > b ? 1 : 0;
}

static void TimelineClipLane(int track, float height) {
    Clay_ElementId laneId = CLAY_IDI("TrackLane", track);
    Clay_BoundingBox lane = Clay_GetElementData(laneId).boundingBox;
    /* Collapsing/brand-new rows can be only a few pixels tall. Keep their Clay
       node alive for layout animation, but defer clip sorting and hit targets
       until the row is large enough to interact with. */
    if (lane.height < 10.f) {
        CLAY(laneId, {.layout = {.sizing = {GROW, FIX(height)}, .childGap = 0},
                      .clip = {.horizontal = true, .vertical = true}}) {}
        return;
    }
    float pps = TimelinePps();
    if (gTimelineTool == 2 && Clay_PointerOver(laneId)) gCross = true;
    bool transitionPressed = false;
    int order[MAX_TIMELINE_CLIPS], count = 0;
    for (int i = 0; i < gTimelineClipCount; i++) {
        bool belongs = track == TIMELINE_SUBTITLE_TRACK ? gTimelineClips[i].isSubtitle :
            (!gTimelineClips[i].isSubtitle && gTimelineClips[i].track == track);
        if (belongs) order[count++] = i;
    }
    /* qsort avoids the old insertion-sort O(n^2) cost when large timelines
       are edited or redrawn. The index tie-break keeps ordering deterministic. */
    if (count > 1) qsort(order, (size_t)count, sizeof(order[0]), TimelineClipStartCompare);

    /* Mirror Clay's horizontal flow when tiny clips hit the readable 46px
       minimum. Transition badges use these displayed edges, not compressed
       timeline time positions, so they stay centered at low zoom. */
    float visualLeft[MAX_TIMELINE_CLIPS] = {0};
    float visualWidth[MAX_TIMELINE_CLIPS] = {0};
    float visualPixelsPerSecond[MAX_TIMELINE_CLIPS] = {0};
    float visualCursor = 0.f;
    for (int n = 0; n < count; n++) {
        int i = order[n];
        float x = gTimelinePan + TimelineDisplayStart(i) * pps;
        float width = fmaxf(46.f, gTimelineClips[i].duration * pps);
        visualPixelsPerSecond[i] = width / fmaxf(.001f, gTimelineClips[i].duration);
        if (lane.width > 0.f && x >= lane.width) break; /* sorted: every later clip is also off-screen */
        if (x + width <= 0.f) continue;
        float left = fmaxf(0.f, x);
        float placed = fmaxf(visualCursor, left);
        if (x < 0.f) width = fmaxf(1.f, width + x);
        visualLeft[i] = lane.x + placed;
        visualWidth[i] = width;
        visualCursor = placed + width;
    }

    if (TimelineTrackIsVideo(track)) {
        for (int n = 0; n + 1 < count && gTransitionButtonCount < 64; n++) {
            int left = order[n], right = order[n + 1];
            float end = gTimelineClips[left].start + gTimelineClips[left].duration;
            if (fabsf(end - gTimelineClips[right].start) > .04f) continue;
            if (visualWidth[left] <= 0.f || visualWidth[right] <= 0.f) continue;
            float leftEdge = visualLeft[left];
            float rightEdge = visualLeft[right];
            /* The backend's transition interval ends at the incoming clip's
               start, so the marker must use that same edit edge (not the
               midpoint of a small visible gap/overlap). */
            float joinX = rightEdge;
            float spanSeconds = StellaTransitionEffectiveDuration(
                gTimelineClips[left].transitionDuration,
                gTimelineClips[left].duration,
                gTimelineClips[right].duration);
            float spanPixels = fmaxf(2.f, spanSeconds * visualPixelsPerSecond[left]);
            bool applied = gTimelineClips[left].transitionType[0] &&
                           strcmp(gTimelineClips[left].transitionType, "none") != 0 && spanSeconds > .001f;
            /* The renderer reveals the incoming clip over [cut-duration, cut].
               Draw that exact one-sided interval instead of centering a badge
               over the edit point, which falsely suggested a longer duration. */
            float spanStart = fmaxf(lane.x, fmaxf(leftEdge, joinX - spanPixels));
            float spanEnd = fminf(lane.x + lane.width, joinX);
            Rectangle durationRect = {spanStart,
                                      lane.y + 3.f,
                                      fmaxf(0.f, spanEnd - spanStart),
                                      fmaxf(0.f, lane.height - 6.f)};
            /* The badge is always a 24px circle centred on the cut. Hit-test the real
               circle (not its bounding square) so the corners still behave as the
               clip edge. The duration bar is a separate, clickable region. */
            Rectangle badge = {joinX - 12.f, lane.y + (lane.height - 24.f) * .5f, 24.f, 24.f};
            Vector2 transitionMouse = GetMousePosition();
            float badgeDx = transitionMouse.x - (badge.x + 12.f);
            float badgeDy = transitionMouse.y - (badge.y + 12.f);
            bool overBadge = badgeDx * badgeDx + badgeDy * badgeDy <= 12.f * 12.f;
            bool overBar = applied && durationRect.width > 2.f &&
                           CheckCollisionPointRec(transitionMouse, durationRect);
            bool hovered = overBadge || overBar;
            if (hovered) gOverTransitionButton = true;   /* no trim/resize cursor here */
            if (overBar && !overBadge) gHand = true;     /* badge itself keeps the normal arrow */
            gTransitionButtons[gTransitionButtonCount++] = (TransitionButton){badge, durationRect, left, applied};
            if (hovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                transitionPressed = true;
                gRightTab = 2;
                PlutoTimelineSelect(left);
            }
        }
    }

    CLAY(laneId, {.layout = {.sizing = {GROW, FIX(height)}, .childGap = 0},
                  .clip = {.horizontal = true, .vertical = true}}) {
        int mediaTarget = TimelineTrackUnderPointerForDrag();
        if (gMediaDragIndex >= 0 && IsMouseButtonDown(MOUSE_BUTTON_LEFT) && mediaTarget >= 0 &&
            mediaTarget == track && track != TIMELINE_SUBTITLE_TRACK && gMediaDragIndex < gImportedCount) {
            ImportedMedia *media = &gImported[gMediaDragIndex];
            bool mediaIsAudio = strcmp(media->kind, "audio") == 0;
            if (mediaIsAudio == !TimelineTrackIsVideo(track)) {
                float rawStart = fmaxf(0.f, (GetMousePosition().x - lane.x - gTimelinePan) / pps);
                bool snapEngaged = false;
                float start = TimelineSnapStart(rawStart, media->duration, track, -1, gPlayhead, false, NULL, &snapEngaged);
                if (!snapEngaged) start = TimelineMagneticStart(start, media->duration, track, -1, NULL);
                int target = track;
                if (TimelineTrackIsVideo(target) && !TimelineVideoTrackIsVisible(target)) gTimelinePendingVideoTrack = target;
                if (TimelineTrackIsAudio(target) && target > gTimelinePendingAudioTrack) gTimelinePendingAudioTrack = target;
                Clay_BoundingBox targetBox = Clay_GetElementData(CLAY_IDI("TrackLane", target)).boundingBox;
                float x = targetBox.x + gTimelinePan + start * pps;
                float w = fmaxf(46.f, media->duration * pps);
                float left = fmaxf(targetBox.x, x), right = fminf(targetBox.x + targetBox.width, x + w);
                if (right > left) {
                    float h = fmaxf(1.f, targetBox.height - 8.f);
                    gMediaDropPreview = (Rectangle){left, targetBox.y + (targetBox.height - h) * .5f, right - left, h};
                    gMediaDropPreviewClip = -1;
                    gMediaDropPreviewMedia = gMediaDragIndex;
                    gMediaDropPreviewVisible = true;
                    gHand = true;
                }
            }
        }
        float cursor = 0.f;
        for (int n = 0; n < count; n++) {
            int i = order[n];
            float x = gTimelinePan + TimelineDisplayStart(i) * pps;
            float width = fmaxf(46.f, gTimelineClips[i].duration * pps);
            if (lane.width > 0.f && x >= lane.width) break; /* don't create Clay nodes for invisible clips */
            if (x + width <= 0.f) continue;
            float left = fmaxf(0.f, x);
            if (left > cursor) {
                CLAY_AUTO_ID({.layout = {.sizing = {CLAY_SIZING_FIXED(left - cursor), FIX(1)}}}) {}
                cursor = left;
            }
            if (x < 0.f) width = fmaxf(1.f, width + x);
            gTimelineClipDeclared[i] = true;
            Clay_ElementId clipId = CLAY_IDI("TimelineClip", i);
            Bs b = Interact(clipId);
            Clay_BoundingBox bb = Clay_GetElementData(clipId).boundingBox;
            Vector2 pointer = GetMousePosition();
            bool maskRibbonPressed = false;
            if (gTimelineClips[i].hasMask && bb.width >= 34.f && bb.height >= 24.f) {
                Rectangle maskRibbon = {bb.x + bb.width - 19.f, bb.y + 3.f, 12.f, 18.f};
                bool overMaskRibbon = CheckCollisionPointRec(pointer, maskRibbon);
                if (overMaskRibbon) gHand = true;
                if (overMaskRibbon && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                    bool nextVisible = !TimelineMaskOutlineVisible(gTimelineClips[i].id);
                    TimelineSetMaskOutlineVisible(gTimelineClips[i].id, nextVisible);
                    PlutoTimelineSelect(i);
                    if (strcmp(gPenClipId, gTimelineClips[i].id) == 0)
                        gPenMaskOutlineVisible = nextVisible;
                    maskRibbonPressed = true;
                    gPreviewDirty = true;
                }
            }
            bool keyframePressed = false;
            bool trimPressed = false;
            if (!maskRibbonPressed && !transitionPressed && gTimelineTool == 0 && !gTimelineScrubbing &&
                !gTimelineContextConsumedClick && gKeyframeDragClip < 0 &&
                Clay_PointerOver(clipId) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                int hitKeyframe = TimelineKeyframeHit(i, bb, pointer);
                if (hitKeyframe >= 0) {
                    keyframePressed = true;
                    PlutoTimelineSelect(i);
                    gKeyframeDragClip = i;
                    gKeyframeDragIndex = hitKeyframe;
                    gKeyframeDragTime = gTimelineClips[i].keyframes[hitKeyframe].time;
                    gSelectedKeyframeClip = i;
                    gSelectedKeyframeTime = gKeyframeDragTime;
                    Clay_BoundingBox ruler = Clay_GetElementData(CLAY_ID("Ruler")).boundingBox;
                    float originX = ruler.width > 0.f ? ruler.x : lane.x;
                    float markerX = originX + gTimelinePan + gKeyframeDragTime * pps;
                    gKeyframeDragPointerOffsetX = pointer.x - markerX;
                    gPreviewDirty = true;
                    gPreviewDebounce = 0.f;
                }
            }
            if (!maskRibbonPressed && !keyframePressed && gClipTrimIndex < 0 && gClipDragIndex < 0 &&
                !transitionPressed && gTimelineTool == 0 && !gTimelineScrubbing &&
                !gTimelineContextConsumedClick && Clay_PointerOver(clipId) &&
                IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                float clipLeft = lane.x + gTimelinePan + gTimelineClips[i].start * pps;
                float clipWidth = fmaxf(46.f, gTimelineClips[i].duration * pps);
                bool leftVisible = clipLeft >= lane.x - 0.5f;
                bool rightVisible = clipLeft + clipWidth <= lane.x + lane.width + 0.5f;
                float leftDistance = pointer.x - bb.x;
                float rightDistance = bb.x + bb.width - pointer.x;
                bool leftHit = leftVisible && leftDistance >= -1.f && leftDistance <= 9.f;
                bool rightHit = rightVisible && rightDistance >= -1.f && rightDistance <= 9.f;
                if (leftHit || rightHit) {
                    trimPressed = true;
                    memset(gTimelineMultiSelect, 0, sizeof(gTimelineMultiSelect));
                    gTimelineMultiSelect[i] = true;
                    gTimelineSelectionAnchor = i;
                    PlutoTimelineSelect(i);
                    gClipTrimIndex = i;
                    gClipTrimEdge = leftHit && (!rightHit || leftDistance <= rightDistance) ? -1 : 1;
                    gClipTrimOrigStart = gTimelineClips[i].start;
                    gClipTrimOrigEnd = gTimelineClips[i].start + gTimelineClips[i].duration;
                    gClipTrimOrigOffset = gTimelineClips[i].sourceOffset;
                    gClipTrimSourceDuration = gTimelineClips[i].sourceDuration;
                    gClipTrimMouseX = pointer.x;
                    gClipTrimPixelsPerSecond = fmaxf(1.f, clipWidth / fmaxf(0.05f, gTimelineClips[i].duration));
                }
            }
            if (gKeyframeDragClip == i && gKeyframeDragIndex >= 0 &&
                (IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonReleased(MOUSE_BUTTON_LEFT))) {
                /* Convert from the shared timeline origin, not the rendered
                   clip edge. At minimum zoom a short clip can be expanded to
                   46px (or displaced by flow layout), so bb.x is not a time
                   origin and would make dragged keys drift away from the
                   playhead. */
                Clay_BoundingBox ruler = Clay_GetElementData(CLAY_ID("Ruler")).boundingBox;
                float originX = ruler.width > 0.f ? ruler.x : lane.x;
                float rawTime = (ruler.width > 0.f || lane.width > 0.f)
                    ? (pointer.x - gKeyframeDragPointerOffsetX - originX - gTimelinePan) / fmaxf(0.001f, TimelinePps())
                    : gTimelineClips[i].start +
                        (pointer.x - gKeyframeDragPointerOffsetX - bb.x) / fmaxf(0.001f, TimelinePps());
                float frameRate = (float)fmaxf(1, gPreviewFps);
                float nextTime = roundf(rawTime * frameRate) / frameRate;
                nextTime = fmaxf(gTimelineClips[i].start,
                    fminf(gTimelineClips[i].start + gTimelineClips[i].duration, nextTime));
                if (fabsf(nextTime - gKeyframeDragTime) > 0.0005f) {
                    if (PlutoTimelineMoveKeyframe(i, gKeyframeDragTime, nextTime, true)) {
                        gKeyframeDragTime = nextTime;
                        gSelectedKeyframeClip = i;
                        gSelectedKeyframeTime = nextTime;
                        if (!PlutoTimelineHydrateInspectorAt(gPlayhead)) PlutoApplyKeyframeValues();
                        gPreviewDirty = true;
                        gPreviewDebounce = 0.f;
                    }
                }
                if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                    gKeyframeDragClip = -1;
                    gKeyframeDragIndex = -1;
                }
            }
            if (!maskRibbonPressed && !keyframePressed && !trimPressed && gClipTrimIndex < 0 && gKeyframeDragClip < 0 && !transitionPressed && !gTimelineScrubbing && !gTimelineContextConsumedClick &&
                Clay_PointerOver(clipId) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                gSelectedKeyframeClip = -1;
                gSelectedKeyframeTime = -1.f;
                if (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) {
                    gTimelineMultiSelect[i] = true;
                    gTimelineSelectionAnchor = i;
                } else {
                    memset(gTimelineMultiSelect, 0, sizeof(gTimelineMultiSelect));
                    gTimelineMultiSelect[i] = true;
                    gTimelineSelectionAnchor = i;
                }
                PlutoTimelineSelect(i);
                if (gTimelineTool == 0 || gTimelineTool == 1) {
                    gClipDragIndex = i;
                    gClipDragTrack = gTimelineClips[i].isSubtitle ? TIMELINE_SUBTITLE_TRACK : track;
                    gTimelineDragTargetTrack = track;
                    gClipDragOrigStart = gTimelineClips[i].start;
                    gClipDragPressMouse = pointer;
                    gClipDragMoved = false;
                    /* Short clips have a minimum visual width, so their drawn
                       left edge is not a reliable time origin. Dragging is based
                       on pointer delta from the clip's actual stored start. */
                    for (int j = 0; j < gTimelineClipCount; j++) {
                        gClipDragSnapshotStart[j] = gTimelineClips[j].start;
                        gClipDragSnapshotTrack[j] = gTimelineClips[j].track;
                    }
                }
            }
            if (gKeyframeDragClip < 0 && Clay_PointerOver(clipId) && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
                int hitKeyframe = TimelineKeyframeHit(i, bb, pointer);
                char clipIdCopy[64];
                snprintf(clipIdCopy, sizeof(clipIdCopy), "%s", gTimelineClips[i].id);
                float keyTime = hitKeyframe >= 0 ? gTimelineClips[i].keyframes[hitKeyframe].time : -1.f;
                if (!gTimelineMultiSelect[i]) {
                    memset(gTimelineMultiSelect, 0, sizeof(gTimelineMultiSelect));
                    gTimelineMultiSelect[i] = true;
                }
                PlutoTimelineSelect(i);
                if (hitKeyframe >= 0) {
                    int selectedClip = gTimelineSelected;
                    if (selectedClip < 0 || selectedClip >= gTimelineClipCount ||
                        strcmp(gTimelineClips[selectedClip].id, clipIdCopy) != 0) {
                        selectedClip = -1;
                        for (int j = 0; j < gTimelineClipCount; j++)
                            if (strcmp(gTimelineClips[j].id, clipIdCopy) == 0) { selectedClip = j; break; }
                    }
                    if (selectedClip >= 0) {
                        gSelectedKeyframeClip = selectedClip;
                        gSelectedKeyframeTime = keyTime;
                        snprintf(gKeyframeInterpolationClipId, sizeof(gKeyframeInterpolationClipId), "%s", clipIdCopy);
                        gKeyframeInterpolationTime = keyTime;
                        gKeyframeInterpolationMenuPos = (GetMousePosition)();
                        gKeyframeInterpolationMenuOpen = true;
                        gKeyframeInterpolationMenuRect = TimelineInterpolationMenuBounds();
                        gTimelineContextOpen = false;
                    }
                } else {
                    gSelectedKeyframeClip = -1;
                    gSelectedKeyframeTime = -1.f;
                    gTimelineContextClip = i;
                    gTimelineContextPos = (GetMousePosition)();
                    gTimelineContextOpen = true;
                }
            }
            if (gClipTrimIndex < 0 && gKeyframeDragClip < 0 && gClipDragIndex == i && (gTimelineTool == 0 || gTimelineTool == 1)) {
                Vector2 dragPointer = GetMousePosition();
                float dragDx = dragPointer.x - gClipDragPressMouse.x;
                float dragDy = dragPointer.y - gClipDragPressMouse.y;
                bool dragThresholdReached = hypotf(dragDx, dragDy) >= 4.f;
                if (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && lane.width > 0.f) {
                    if (dragThresholdReached) gClipDragMoved = true;
                    if (gClipDragMoved) {
                        int hoveredTrack = TimelineTrackUnderPointerForDrag();
                        bool subtitleClip = gTimelineClips[i].isSubtitle;
                        int requestedTrack = subtitleClip ? TIMELINE_SUBTITLE_TRACK :
                            (hoveredTrack >= 0 && TimelineTrackIsVideo(hoveredTrack) == TimelineTrackIsVideo(gClipDragTrack)
                                ? hoveredTrack : gClipDragTrack);
                        float rawStart = fmaxf(0.f, gClipDragOrigStart + dragDx / pps);
                        bool snapEngaged = false;
                        float start = TimelineSnapStart(rawStart, gTimelineClips[i].duration, requestedTrack, i, gPlayhead, true,
                                                        gTimelineClips[i].groupId[0] ? gTimelineClips[i].groupId : NULL, &snapEngaged);
                        if (!subtitleClip) {
                            float laneCut = TimelineMagneticStart(start, gTimelineClips[i].duration, requestedTrack, i,
                                                                 gTimelineClips[i].groupId[0] ? gTimelineClips[i].groupId : NULL);
                            /* Match Rust: keep a proximity snap only when it is also
                               a cut in the destination lane, preserving gapless rows. */
                            if (!snapEngaged || fabsf(laneCut - start) > .001f) start = laneCut;
                        }
                        int targetTrack = subtitleClip ? gTimelineClips[i].track : requestedTrack;
                        if (TimelineTrackIsAudio(targetTrack) && targetTrack > gTimelinePendingAudioTrack) gTimelinePendingAudioTrack = targetTrack;
                        int displayTrack = subtitleClip ? TIMELINE_SUBTITLE_TRACK : targetTrack;
                        Clay_BoundingBox targetBox = Clay_GetElementData(CLAY_IDI("TrackLane", displayTrack)).boundingBox;
                        float x = targetBox.x + gTimelinePan + start * pps;
                        float w = fmaxf(46.f, gTimelineClips[i].duration * pps);
                        float left = fmaxf(targetBox.x, x), right = fminf(targetBox.x + targetBox.width, x + w);
                        if (right > left) {
                            float h = fmaxf(1.f, targetBox.height - 8.f);
                            gMediaDropPreview = (Rectangle){left, targetBox.y + (targetBox.height - h) * .5f, right - left, h};
                            gMediaDropPreviewClip = i;
                            gMediaDropPreviewMedia = gTimelineClips[i].mediaIndex;
                            gMediaDropPreviewVisible = true;
                            gHand = true;
                        }
                    }
                } else if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                    if (dragThresholdReached) gClipDragMoved = true;
                    int hoveredTrack = TimelineTrackUnderPointerForDrag();
                    bool subtitleClip = gTimelineClips[i].isSubtitle;
                    int requestedTrack = subtitleClip ? TIMELINE_SUBTITLE_TRACK :
                        (hoveredTrack >= 0 && TimelineTrackIsVideo(hoveredTrack) == TimelineTrackIsVideo(gClipDragTrack)
                            ? hoveredTrack : gClipDragTrack);
                    int targetTrack = subtitleClip ? gTimelineClips[i].track : requestedTrack;
                    /* A click only selects. Dispatch a move only after an actual
                       drag threshold or a lane change; this prevents mouse-up
                       from accidentally magnetizing a clip to 0:00. */
                    bool intentionalDrag = gClipDragMoved || dragThresholdReached || targetTrack != gClipDragTrack;
                    if (intentionalDrag) {
                        float start = fmaxf(0.f, gClipDragOrigStart + dragDx / pps);
                        if (!PlutoTimelineMove(i, start, targetTrack)) {
                            gTimelineClips[i].start = gClipDragOrigStart;
                            gTimelineClips[i].track = gClipDragTrack;
                            PlutoTimelineCall("{\"command\":\"timeline_get\"}");
                        }
                    }
                    gClipDragIndex = -1;
                    gClipDragMoved = false;
                    gTimelinePendingVideoTrack = -1;
                    gTimelinePendingAudioTrack = -1;
                    gTimelineDragTargetTrack = -1;
                    gMediaDropPreviewVisible = false;
                    gMediaDropPreviewClip = -1;
                    gMediaDropPreviewMedia = -1;
                }
            }
            if (b.clicked && gTimelineTool == 2) {
                float rawCutAt = (GetMousePosition().x - lane.x - gTimelinePan) / pps;
                /* Blade cuts land on the active timeline frame grid. Without
                   this, pointer sub-pixels create fractional-frame segments;
                   those tiny timing differences become visible as seams and
                   make repeated cuts appear to creep along the timeline. */
                const float cutFrameRate = (float)fmaxf(1, gPreviewFps);
                const float cutFrameGuard = fmaxf(.0005f, .5f / cutFrameRate);
                float cutAt = roundf(rawCutAt * cutFrameRate) / cutFrameRate;
                bool insideClip = cutAt > gTimelineClips[i].start + cutFrameGuard &&
                    cutAt < gTimelineClips[i].start + gTimelineClips[i].duration - cutFrameGuard;
                double now = GetTime();
                /* A split changes the clip geometry underneath the pointer. On a
                   double-click the second press can therefore resolve to a nearby
                   timestamp even when the user clicked the exact same screen spot.
                   Compare a wider screen-space radius and the platform double-click
                   interval so one gesture can never create two adjacent cuts. */
                bool doubleClickRepeat = gTimelineTool == 2 && gLastPointerCutTrack == track &&
                    fabsf(cutAt - gLastPointerCutTime) < fmaxf(.06f, 8.f / fmaxf(1.f, pps)) &&
                    gLastPointerCutAt > 0.0 && now - gLastPointerCutAt < .52;
                if (insideClip && !doubleClickRepeat) {
                    PlutoTimelineSplit(i, cutAt);
                    if (gTimelineTool == 2) {
                        gLastPointerCutAt = now;
                        gLastPointerCutTime = cutAt;
                        gLastPointerCutTrack = track;
                    }
                }
            }
            float cardWidth = fmaxf(1.f, width);
            bool clipSelected = gTimelineSelected == i || gTimelineMultiSelect[i];
            bool clipMissing = TimelineClipNeedsRelink(&gTimelineClips[i]);
            if (Clay_PointerOver(clipId) && gTimelineTool == 0 && gClipTrimIndex < 0) {
                float leftDistance = pointer.x - bb.x;
                float rightDistance = bb.x + bb.width - pointer.x;
                if (!gOverTransitionButton &&
                    ((leftDistance >= -1.f && leftDistance <= 9.f) ||
                     (rightDistance >= -1.f && rightDistance <= 9.f))) gResize = 1;
            }
            CLAY(clipId, {.layout = {.sizing = {CLAY_SIZING_FIXED(cardWidth), FIX(fmaxf(1.f, lane.height - 8.f))}, .padding = {8, 5, 5, 0}, .childGap = 6, .childAlignment = {.y = CLAY_ALIGN_Y_TOP}},
                          .clip = {.horizontal = true, .vertical = true},
                          .custom = {.customData = NC(K_CLIP, RGB(112, 52, 140), RGB(78, 36, 108), C_CARD, 0, b.hover,
                                                     (i << 1) | (clipSelected ? 1 : 0))}}) {
                Clay_Color clipTextColor = clipMissing ? C_MUTED : C_TEXT;
                if (gTimelineClips[i].isSubtitle) {
                    Icon(I_NOTE, 13, clipTextColor);
                    if (cardWidth >= 72.f) Tx(gTimelineClips[i].label, 12, clipTextColor, 1);
                } else if (TimelineTrackIsVideo(gTimelineClips[i].track)) {
                    bool adjustment = gTimelineClips[i].isAdjustment;
                    Icon(adjustment ? I_SPARKLE : I_FILM, 13,
                         adjustment ? (Clay_Color){244, 167, 202, 255} : clipTextColor);
                    if (cardWidth >= 92.f)
                        Tx(adjustment ? "Adjustment Layer" : gTimelineClips[i].label, 13,
                           adjustment ? (Clay_Color){255, 210, 231, 255} : clipTextColor, 1);
                }
            }
            cursor = fmaxf(cursor, left + width);
        }
        HSPACE
    }
}

static bool TimelineSelectedVideoAudioPair(int *videoIndex, int *audioIndex) {
    int selected[2] = {-1, -1}, count = 0;
    for (int i = 0; i < gTimelineClipCount; i++) {
        if (gTimelineMultiSelect[i]) {
            if (count >= 2) return false;
            selected[count++] = i;
        }
    }
    if (count != 2) return false;
    int a = selected[0], b = selected[1];
    if (TimelineTrackIsVideo(gTimelineClips[a].track) && TimelineTrackIsAudio(gTimelineClips[b].track)) {
        *videoIndex = a; *audioIndex = b; return true;
    }
    if (TimelineTrackIsVideo(gTimelineClips[b].track) && TimelineTrackIsAudio(gTimelineClips[a].track)) {
        *videoIndex = b; *audioIndex = a; return true;
    }
    return false;
}

static bool TimelineUnlinkedAudioPairForClip(int clipIndex, int *videoIndex, int *audioIndex) {
    if (clipIndex < 0 || clipIndex >= gTimelineClipCount) return false;
    TimelineClipUi *selected = &gTimelineClips[clipIndex];
    int video = -1, audio = -1;
    if (TimelineTrackIsVideo(selected->track) && !selected->isSubtitle && selected->unlinkedFromClipId[0]) {
        video = clipIndex;
        for (int i = 0; i < gTimelineClipCount; i++) {
            TimelineClipUi *candidate = &gTimelineClips[i];
            if (!TimelineTrackIsAudio(candidate->track) || strcmp(candidate->kind, "audio") != 0) continue;
            if (strcmp(candidate->id, selected->unlinkedFromClipId) != 0 ||
                strcmp(candidate->unlinkedFromClipId, selected->id) != 0) continue;
            if (candidate->linkedId[0] || selected->linkedId[0]) continue;
            if (fabsf(candidate->start - selected->start) > .001f ||
                fabsf(candidate->duration - selected->duration) > .001f) continue;
            audio = i; break;
        }
    } else if (TimelineTrackIsAudio(selected->track) && strcmp(selected->kind, "audio") == 0 &&
               selected->unlinkedFromClipId[0]) {
        audio = clipIndex;
        for (int i = 0; i < gTimelineClipCount; i++) {
            TimelineClipUi *candidate = &gTimelineClips[i];
            if (!TimelineTrackIsVideo(candidate->track) || candidate->isSubtitle) continue;
            if (strcmp(candidate->id, selected->unlinkedFromClipId) != 0 ||
                strcmp(candidate->unlinkedFromClipId, selected->id) != 0) continue;
            if (candidate->linkedId[0] || selected->linkedId[0]) continue;
            if (fabsf(candidate->start - selected->start) > .001f ||
                fabsf(candidate->duration - selected->duration) > .001f) continue;
            video = i; break;
        }
    }
    if (video < 0 || audio < 0) return false;
    if (videoIndex) *videoIndex = video;
    if (audioIndex) *audioIndex = audio;
    return true;
}

static bool TimelineDetachedAudioPairForClip(int clipIndex, int *videoIndex, int *audioIndex) {
    if (clipIndex < 0 || clipIndex >= gTimelineClipCount) return false;
    TimelineClipUi *selected = &gTimelineClips[clipIndex];
    int video = -1, audio = -1;
    if (TimelineTrackIsVideo(selected->track)) {
        if (selected->hasAudio) return false;
        video = clipIndex;
        for (int i = 0; i < gTimelineClipCount; i++) {
            TimelineClipUi *candidate = &gTimelineClips[i];
            if (!TimelineTrackIsAudio(candidate->track) || strcmp(candidate->kind, "audio") != 0) continue;
            if (candidate->detachedFromVideoId[0] && strcmp(candidate->detachedFromVideoId, selected->id) != 0) continue;
            if (strcmp(candidate->path, selected->path) != 0 || !selected->path[0]) continue;
            if (fabsf(candidate->start - selected->start) > .001f ||
                fabsf(candidate->duration - selected->duration) > .001f ||
                fabsf(candidate->sourceOffset - selected->sourceOffset) > .001f) continue;
            if (candidate->linkedId[0] && strcmp(candidate->linkedId, selected->id) != 0) continue;
            if (selected->linkedId[0] && strcmp(selected->linkedId, candidate->id) != 0) continue;
            /* Older projects predate detachedFromVideoId. Their generated
               '<video label> Audio' name is a safe fallback for discovery. */
            if (!candidate->detachedFromVideoId[0]) {
                char expected[300]; snprintf(expected, sizeof(expected), "%.255s Audio", selected->label);
                if (strcmp(candidate->label, expected) != 0) continue;
            }
            audio = i; break;
        }
    } else if (TimelineTrackIsAudio(selected->track) && strcmp(selected->kind, "audio") == 0) {
        audio = clipIndex;
        for (int i = 0; i < gTimelineClipCount; i++) {
            TimelineClipUi *candidate = &gTimelineClips[i];
            if (!TimelineTrackIsVideo(candidate->track) || candidate->hasAudio) continue;
            if (selected->detachedFromVideoId[0] && strcmp(selected->detachedFromVideoId, candidate->id) != 0) continue;
            if (strcmp(candidate->path, selected->path) != 0 || !selected->path[0]) continue;
            if (fabsf(candidate->start - selected->start) > .001f ||
                fabsf(candidate->duration - selected->duration) > .001f ||
                fabsf(candidate->sourceOffset - selected->sourceOffset) > .001f) continue;
            if (selected->linkedId[0] && strcmp(selected->linkedId, candidate->id) != 0) continue;
            if (candidate->linkedId[0] && strcmp(candidate->linkedId, selected->id) != 0) continue;
            if (!selected->detachedFromVideoId[0]) {
                char expected[300]; snprintf(expected, sizeof(expected), "%.255s Audio", candidate->label);
                if (strcmp(selected->label, expected) != 0) continue;
            }
            video = i; break;
        }
    }
    if (video < 0 || audio < 0) return false;
    if (videoIndex) *videoIndex = video;
    if (audioIndex) *audioIndex = audio;
    return true;
}

static bool TimelineClipNeedsRelink(const TimelineClipUi *clip) {
    if (!clip || clip->isSubtitle || clip->isTitle || !clip->path[0]) return false;
    return !FileExists(clip->path);
}

static int TimelineContextActions(int actions[10]) {
    if (gTimelineContextClip < 0 || gTimelineContextClip >= gTimelineClipCount) return 0;
    TimelineClipUi *clip = &gTimelineClips[gTimelineContextClip];
    int count = 0;
    actions[count++] = clip->groupId[0] ? 1 : 0;
    if (!clip->isSubtitle && TimelineTrackIsVideo(clip->track) && clip->hasAudio) actions[count++] = 2;
    if (!clip->isSubtitle && clip->linkedId[0]) actions[count++] = 3;

    int detachedVideo = -1, detachedAudio = -1;
    int unlinkedVideo = -1, unlinkedAudio = -1;
    bool detachedPair = !clip->isSubtitle &&
        TimelineDetachedAudioPairForClip(gTimelineContextClip, &detachedVideo, &detachedAudio);
    bool rememberedUnlinkedPair = !clip->isSubtitle &&
        TimelineUnlinkedAudioPairForClip(gTimelineContextClip, &unlinkedVideo, &unlinkedAudio);
    if (rememberedUnlinkedPair) actions[count++] = 7;
    if (detachedPair) actions[count++] = 8;
    if (!rememberedUnlinkedPair && !detachedPair) {
        int videoIndex = -1, audioIndex = -1;
        if (!clip->isSubtitle && TimelineSelectedVideoAudioPair(&videoIndex, &audioIndex) &&
            !gTimelineClips[videoIndex].isSubtitle && !gTimelineClips[audioIndex].isSubtitle &&
            !gTimelineClips[videoIndex].linkedId[0] && !gTimelineClips[audioIndex].linkedId[0])
            actions[count++] = 5;
    }
    if (TimelineClipNeedsRelink(clip)) actions[count++] = 6;
    actions[count++] = 4;
    return count;
}

static const char *TimelineContextLabel(int action, int selectedCount) {
    switch (action) {
    case 0: return selectedCount > 1 ? TextFormat("Group %d clips", selectedCount) : "Group selected clips";
    case 1: return "Ungroup clips";
    case 2: return "Separate audio";
    case 3: return "Unlink audio";
    case 5: return "Link selected audio + video";
    case 6: return "Relink media…";
    case 7: return "Relink audio + video";
    case 8: return "Reattach original audio";
    default: return "Delete clip";
    }
}

static Rectangle TimelineContextBounds(void) {
    int actions[10], count = TimelineContextActions(actions);
    float width = 224.f, height = count * 30.f + 8.f;
    float x = gTimelineContextPos.x, y = gTimelineContextPos.y;
    if (x + width > GetScreenWidth() - 8.f) x = GetScreenWidth() - width - 8.f;
    if (y + height > GetScreenHeight() - 8.f) y = GetScreenHeight() - height - 8.f;
    if (x < 8.f) x = 8.f;
    if (y < 8.f) y = 8.f;
    return (Rectangle){x, y, width, height};
}

static const char *TimelineInterpolationLabel(int option) {
    static const char *labels[] = {"Linear", "Ease In", "Ease Out", "Ease In / Out", "Bezier"};
    return option >= 0 && option < (int)(sizeof(labels) / sizeof(labels[0])) ? labels[option] : "";
}

static const float *TimelineInterpolationCurve(int option) {
    static const float curves[][4] = {
        {.3333f, .3333f, .6667f, .6667f}, /* Linear */
        {.42f, 0.f, 1.f, 1.f},            /* Ease In */
        {0.f, 0.f, .58f, 1.f},            /* Ease Out */
        {.42f, 0.f, .58f, 1.f},           /* Ease In / Out */
        {.25f, .1f, .25f, 1.f}             /* Bezier */
    };
    return option >= 0 && option < (int)(sizeof(curves) / sizeof(curves[0])) ? curves[option] : NULL;
}

static Rectangle TimelineInterpolationMenuBounds(void) {
    const float width = 190.f, height = 28.f + 5.f * 29.f + 6.f;
    float x = gKeyframeInterpolationMenuPos.x, y = gKeyframeInterpolationMenuPos.y;
    if (x + width > GetScreenWidth() - 8.f) x = GetScreenWidth() - width - 8.f;
    if (y + height > GetScreenHeight() - 8.f) y = GetScreenHeight() - height - 8.f;
    if (x < 8.f) x = 8.f;
    if (y < 8.f) y = 8.f;
    return (Rectangle){x, y, width, height};
}

static void TimelineInterpolationApply(int option) {
    const float *curve = TimelineInterpolationCurve(option);
    if (!curve || !gKeyframeInterpolationClipId[0]) return;
    int clipIndex = -1;
    for (int i = 0; i < gTimelineClipCount; i++)
        if (strcmp(gTimelineClips[i].id, gKeyframeInterpolationClipId) == 0) { clipIndex = i; break; }
    if (clipIndex < 0) return;
    PlutoTimelineSelect(clipIndex);
    clipIndex = gTimelineSelected;
    if (clipIndex < 0 || clipIndex >= gTimelineClipCount) return;
    TimelineClipUi *clip = &gTimelineClips[clipIndex];
    int selectedKey = TimelineKeyframeAtTime(clipIndex, gKeyframeInterpolationTime, .0005f);
    if (selectedKey < 0) return;
    /* Curve data is stored on the start of each segment. Match the graph
       editor's existing behavior: the last key controls the segment before it. */
    int curveKey = selectedKey == clip->keyframeCount - 1 && selectedKey > 0 ? selectedKey - 1 : selectedKey;
    float curveTime = clip->keyframes[curveKey].time;
    memcpy(clip->keyframes[curveKey].curve, curve, sizeof(float) * 4);
    gSelectedKeyframeClip = clipIndex;
    gSelectedKeyframeTime = clip->keyframes[selectedKey].time;
    (void)PlutoTimelineSetKeyframeCurve(curveTime, curve, false);
    gPreviewDirty = true;
    gPreviewDebounce = 0.f;
}

static void TimelineKeyframeInterpolationMenuLogic(void) {
    if (!gKeyframeInterpolationMenuOpen) return;
    bool clipExists = false;
    for (int i = 0; i < gTimelineClipCount; i++)
        if (strcmp(gTimelineClips[i].id, gKeyframeInterpolationClipId) == 0 &&
            TimelineKeyframeAtTime(i, gKeyframeInterpolationTime, .0005f) >= 0) { clipExists = true; break; }
    if (!clipExists || IsKeyPressed(KEY_ESCAPE)) {
        gKeyframeInterpolationMenuOpen = false;
        gKeyframeInterpolationMenuRect = (Rectangle){0, 0, 0, 0};
        return;
    }
    Rectangle menu = TimelineInterpolationMenuBounds();
    gKeyframeInterpolationMenuRect = menu;
    Vector2 mouse = (GetMousePosition)();
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (CheckCollisionPointRec(mouse, menu)) {
            int row = mouse.y >= menu.y + 28.f ? (int)((mouse.y - menu.y - 28.f) / 29.f) : -1;
            if (row >= 0 && row < 5) TimelineInterpolationApply(row);
            gKeyframeInterpolationMenuShieldFrame = true;
            gKeyframeInterpolationMenuOpen = false;
        } else {
            gKeyframeInterpolationMenuOpen = false;
        }
    } else if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && !CheckCollisionPointRec(mouse, menu)) {
        gKeyframeInterpolationMenuOpen = false;
    }
    if (!gKeyframeInterpolationMenuOpen && !gKeyframeInterpolationMenuShieldFrame)
        gKeyframeInterpolationMenuRect = (Rectangle){0, 0, 0, 0};
}

static void DrawTimelineKeyframeInterpolationMenu(void) {
    if (!gKeyframeInterpolationMenuOpen) return;
    Rectangle menu = TimelineInterpolationMenuBounds();
    Vector2 mouse = (GetMousePosition)();
    gKeyframeInterpolationMenuRect = menu;
    if (CheckCollisionPointRec(mouse, menu)) gHand = true;
    FillRR(menu, 9.f, (Color){25, 26, 30, 252});
    StrokeRR(menu, 9.f, 1.f, (Color){65, 68, 77, 255});
    TxtAt(0, "Keyframe interpolation", menu.x + 10.f, menu.y + 7.f, 12.f, (Color){159, 163, 173, 255});
    for (int row = 0; row < 5; row++) {
        Rectangle item = {menu.x + 4.f, menu.y + 28.f + row * 29.f, menu.width - 8.f, 29.f};
        if (CheckCollisionPointRec(mouse, item)) FillRR(item, 6.f, (Color){43, 45, 52, 255});
        TxtAt(0, TimelineInterpolationLabel(row), item.x + 10.f, item.y + 7.f, 13.f, (Color){226, 228, 233, 255});
    }
}

static void TimelineContextLogic(void) {
    gTimelineContextConsumedClick = false;
    if (!gTimelineContextOpen) return;
    if (gTimelineContextClip < 0 || gTimelineContextClip >= gTimelineClipCount) { gTimelineContextOpen = false; return; }
    Rectangle menu = TimelineContextBounds();
    Vector2 mouse = GetMousePosition();
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (CheckCollisionPointRec(mouse, menu)) {
            int actions[10], count = TimelineContextActions(actions);
            int row = (int)((mouse.y - menu.y - 4.f) / 30.f);
            if (row >= 0 && row < count) {
                int action = actions[row];
                if (action == 0) {
                    int selected = 0; for (int i = 0; i < gTimelineClipCount; i++) selected += gTimelineMultiSelect[i] ? 1 : 0;
                    if (selected > 1) PlutoTimelineGroupSelected();
                } else if (action == 1) PlutoTimelineUngroup(gTimelineContextClip);
                else if (action == 2) PlutoTimelineSeparateAudio(gTimelineContextClip);
                else if (action == 3) PlutoTimelineUnlink(gTimelineContextClip);
                else if (action == 5) {
                    int videoIndex = -1, audioIndex = -1;
                    if (TimelineSelectedVideoAudioPair(&videoIndex, &audioIndex)) PlutoTimelineLinkAudio(videoIndex, audioIndex);
                } else if (action == 6) PlutoRequestRelinkClipFile(gTimelineContextClip);
                else if (action == 7) {
                    int videoIndex = -1, audioIndex = -1;
                    if (TimelineUnlinkedAudioPairForClip(gTimelineContextClip, &videoIndex, &audioIndex))
                        PlutoTimelineLinkAudio(videoIndex, audioIndex);
                } else if (action == 8) {
                    int videoIndex = -1, audioIndex = -1;
                    if (TimelineDetachedAudioPairForClip(gTimelineContextClip, &videoIndex, &audioIndex))
                        PlutoTimelineReattachAudio(videoIndex, audioIndex);
                } else if (action == 4) {
                    PlutoTimelineDelete(gTimelineContextClip);
                    memset(gTimelineMultiSelect, 0, sizeof(gTimelineMultiSelect));
                    gTimelineSelected = -1;
                }
            }
            gTimelineContextOpen = false;
            gTimelineContextConsumedClick = true;
        } else {
            gTimelineContextOpen = false;
        }
    } else if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && !CheckCollisionPointRec(mouse, menu)) {
        gTimelineContextOpen = false;
    }
}

static void DrawTimelineContextMenu(void) {
    if (!gTimelineContextOpen) return;
    int actions[10], count = TimelineContextActions(actions);
    Rectangle menu = TimelineContextBounds();
    Vector2 mouse = GetMousePosition();
    gTimelineContextRect = menu;
    if (CheckCollisionPointRec(mouse, menu)) gHand = true;
    FillRR(menu, 9.f, (Color){25, 26, 30, 250});
    StrokeRR(menu, 9.f, 1.f, (Color){54, 57, 65, 255});
    int selected = 0; for (int i = 0; i < gTimelineClipCount; i++) selected += gTimelineMultiSelect[i] ? 1 : 0;
    for (int row = 0; row < count; row++) {
        Rectangle item = {menu.x + 4.f, menu.y + 4.f + row * 30.f, menu.width - 8.f, 30.f};
        bool hover = CheckCollisionPointRec(mouse, item);
        if (hover) FillRR(item, 6.f, (Color){41, 43, 50, 255});
        bool disabled = actions[row] == 0 && selected < 2;
        Color text = disabled ? (Color){111, 114, 122, 255} : actions[row] == 4 ? (Color){233, 112, 118, 255} : (Color){224, 226, 231, 255};
        TxtAt(0, TimelineContextLabel(actions[row], selected), item.x + 11.f, item.y + 6.f, 13.f, text);
    }
}

static void Timeline(void) {
    gKeyframeInterpolationMenuShieldFrame = false;
    memset(gTimelineClipDeclared, 0, sizeof(gTimelineClipDeclared));
    TimelineTickClipMotion();
    gTransitionButtonCount = 0;
    TimelinePrepareSnapCache();
    TimelineKeyframeInterpolationMenuLogic();
    TimelineContextLogic();
    TimelineBlendModeLogic();
    TimelineCurveLogic();
    TimelineUpdateTrimDrag();
    gMediaDropPreviewVisible = false;
    gMediaDropPreviewClip = -1;
    gMediaDropPreviewMedia = -1;
    /* Lanes exposed for a drag must not outlive it: with no clip or media
       drag active, collapse any lanes that are empty again. */
    if (gClipDragIndex < 0 && gMediaDragIndex < 0) gTimelinePendingVideoTrack = -1;
    TimelineRebuildVisibleVideoTracks();
    TimelineExpandVideoTracksForDrag();
    TimelineRebuildVisibleAudioTracks();
    TimelineExpandAudioTracksForDrag();
    TimelineRebuildVisibleAudioTracks();
    float pps = TimelinePps();
    Vector2 mouse = GetMousePosition();
    Clay_BoundingBox timelineBounds = Clay_GetElementData(CLAY_ID("Timeline")).boundingBox;
    Clay_BoundingBox body = Clay_GetElementData(CLAY_ID("TimeBody")).boundingBox;
    Clay_BoundingBox ruler = Clay_GetElementData(CLAY_ID("Ruler")).boundingBox;
    Clay_BoundingBox trackViewport = Clay_GetElementData(CLAY_ID("TrackViewport")).boundingBox;

    /* Dragging near the viewport edges scrolls the timeline underneath the
       pointer. This keeps long media drops and clip moves from feeling like
       they hit an invisible horizontal wall. */
    if (((gClipDragIndex >= 0 && gClipDragMoved) || gMediaDragIndex >= 0) && IsMouseButtonDown(MOUSE_BUTTON_LEFT) &&
        trackViewport.width > 0.f && mouse.y >= trackViewport.y &&
        mouse.y <= trackViewport.y + trackViewport.height) {
        const float edgeZone = 38.f;
        float depth = 0.f;
        bool toEarlier = false;
        if (mouse.x < trackViewport.x + edgeZone) {
            depth = (trackViewport.x + edgeZone - mouse.x) / edgeZone;
            toEarlier = true;
        } else if (mouse.x > trackViewport.x + trackViewport.width - edgeZone) {
            depth = (mouse.x - (trackViewport.x + trackViewport.width - edgeZone)) / edgeZone;
        }
        if (depth > 0.f) {
            float pxPerSecond = 250.f + 1150.f * fminf(1.5f, depth);
            gTimelinePan += (toEarlier ? 1.f : -1.f) * pxPerSecond * gDt;
            if (toEarlier) gTimelinePan = fminf(0.f, gTimelinePan);
        }
    }

    float playheadX = ruler.x + gTimelinePan + gPlayhead * pps;
    bool grabbedPlayhead = mouse.y >= ruler.y && mouse.y <= body.y + body.height && fabsf(mouse.x - playheadX) <= 9.f;
    bool overKeyframe = TimelineKeyframeAtPointer(mouse);
    if (!overKeyframe && (Clay_PointerOver(CLAY_ID("Ruler")) || grabbedPlayhead) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) gTimelineScrubbing = true;
    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) gTimelineScrubbing = false;
    if (gTimelineScrubbing) {
        Clay_BoundingBox bb = Clay_GetElementData(CLAY_ID("Ruler")).boundingBox;
        if (bb.width > 0.f) {
            float seconds = fmaxf(0.f, (mouse.x - bb.x - gTimelinePan) / pps);
            { const float scrubFps = (float)fmaxf(1, gPreviewFps); gPlayhead = floorf(seconds * scrubFps + .5f) / scrubFps; }
            gPreviewDirty = true;
        }
    }

    if (gMediaDragIndex >= 0 && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        int targetTrack = TimelineTrackUnderPointerForDrag();
        if (targetTrack >= 0 && gMediaDragIndex < gImportedCount) {
            ImportedMedia *media = &gImported[gMediaDragIndex];
            bool audioTrack = targetTrack >= TIMELINE_MAX_VIDEO_TRACKS;
            if (audioTrack == (strcmp(media->kind, "audio") == 0)) {
                Clay_BoundingBox lane = Clay_GetElementData(CLAY_IDI("TrackLane", targetTrack)).boundingBox;
                float start = lane.width > 0.f ? fmaxf(0.f, (mouse.x - lane.x - gTimelinePan) / pps) : 0.f;
                /* Commit the raw drop time; timeline-core applies the same
                   snapping/magnetic rules already shown in the drag preview. */
                PlutoTimelineAddMedia(gMediaDragIndex, start, targetTrack);
            }
        }
        gMediaDragIndex = -1;
        gTimelinePendingVideoTrack = -1;
        gTimelinePendingAudioTrack = -1;
        gTimelineDragTargetTrack = -1;
    }

    /* Middle mouse is a temporary hand tool. It never changes the selected tool. */
    bool inTimelineBody = body.width > 0.f && CheckCollisionPointRec(mouse, (Rectangle){body.x, body.y, body.width, body.height});
    bool inTimelinePanel = timelineBounds.width > 0.f && CheckCollisionPointRec(mouse,
        (Rectangle){timelineBounds.x, timelineBounds.y, timelineBounds.width, timelineBounds.height});
    if (gCtrlDown && !StellaKeyboardInputCaptured() && inTimelineBody && fabsf(gWheelDelta) > .001f)
        gTimelineLaneHeight = fmaxf(TIMELINE_LANE_MIN, fminf(TIMELINE_LANE_MAX, gTimelineLaneHeight + gWheelDelta * 3.5f));
    if (gCtrlDown && !StellaKeyboardInputCaptured() && !gTimelinePlaying && inTimelinePanel) {
        bool zoomTrackIn = IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD);
        bool zoomTrackOut = IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT);
        if (zoomTrackIn) gTimelineLaneHeight = fminf(TIMELINE_LANE_MAX, gTimelineLaneHeight + 2.f);
        if (zoomTrackOut) gTimelineLaneHeight = fmaxf(TIMELINE_LANE_MIN, gTimelineLaneHeight - 2.f);
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE) && inTimelinePanel) {
        gTimelineMiddlePanning = true;
        gTimelinePanMouse = mouse.x;
        gTimelinePanMouseY = mouse.y;
        gTimelinePanOrig = gTimelinePan;
        gTimelineVerticalPanOrig = gTimelineVerticalScrollT;
    }
    if (gTimelineMiddlePanning && IsMouseButtonDown(MOUSE_BUTTON_MIDDLE)) {
        gTimelinePan = fminf(0.f, gTimelinePanOrig + mouse.x - gTimelinePanMouse);
        gTimelineVerticalScrollT = gTimelineVerticalPanOrig - (mouse.y - gTimelinePanMouseY);
        gHand = true;
    }
    if (gTimelineMiddlePanning && IsMouseButtonReleased(MOUSE_BUTTON_MIDDLE)) gTimelineMiddlePanning = false;

    if (gTimelineTool == 1) {
        bool overTimeline = Clay_PointerOver(CLAY_ID("Ruler")) || TimelineTrackUnderPointer() >= 0;
        bool overClip = false;
        for (int i = 0; i < gTimelineClipCount; i++) if (Clay_PointerOver(CLAY_IDI("TimelineClip", i))) { overClip = true; break; }
        if (overTimeline && !overClip && !gTimelineScrubbing && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            gTimelinePanning = true;
            gTimelinePanMouse = mouse.x;
            gTimelinePanMouseY = mouse.y;
            gTimelinePanOrig = gTimelinePan;
            gTimelineVerticalPanOrig = gTimelineVerticalScrollT;
        }
        if (gTimelinePanning && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            gTimelinePan = fminf(0.f, gTimelinePanOrig + mouse.x - gTimelinePanMouse);
            gTimelineVerticalScrollT = gTimelineVerticalPanOrig - (mouse.y - gTimelinePanMouseY);
            gHand = true;
        }
        if (gTimelinePanning && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) gTimelinePanning = false;
    }

    /* Video and audio rows independently expand/collapse. A1 is not mounted
       until audio enters the timeline or is separated from a video clip. */
    TimelineRebuildVisibleVideoTracks();
    TimelineExpandVideoTracksForDrag();
    TimelineRebuildVisibleVideoTracks();
    TimelineUpdateTrackVisibility();
    TimelineRebuildVisibleAudioTracks();
    TimelineExpandAudioTracksForDrag();
    TimelineRebuildVisibleAudioTracks();
    TimelineUpdateAudioTrackVisibility();
    gTimelineLaneHeight = fmaxf(TIMELINE_LANE_MIN, fminf(TIMELINE_LANE_MAX, gTimelineLaneHeight));
    float trackViewportHeight = fmaxf(1.f, gTimeH - 90.5f);
    float laneContentHeight = 0.f;
    if (TimelineHasSubtitles()) laneContentHeight += gTimelineLaneHeight + 2.25f;
    for (int i = 0; i < gTimelineVideoTracks; i++) {
        int track = gTimelineVideoTrackIds[i];
        float vis = gTimelineTrackVis[track];
        laneContentHeight += (gTimelineLaneHeight + 2.25f) * vis;
    }
    for (int i = 0; i < gTimelineAudioTracks; i++)
        laneContentHeight += (gTimelineLaneHeight + 2.25f) * gTimelineAudioTrackVis[i];
    gTimelineVerticalMax = fmaxf(0.f, laneContentHeight - trackViewportHeight);
    if (gShiftDown && !gCtrlDown && gWheelDelta != 0.f && inTimelineBody)
        gTimelineVerticalScrollT -= gWheelDelta * fmaxf(48.f, gTimelineLaneHeight * 1.25f);
    gTimelineVerticalScrollT = fmaxf(0.f, fminf(gTimelineVerticalMax, gTimelineVerticalScrollT));
    gTimelineVerticalScroll += (gTimelineVerticalScrollT - gTimelineVerticalScroll) * (1.f - expf(-22.f * gDt));
    if (fabsf(gTimelineVerticalScrollT - gTimelineVerticalScroll) < .25f)
        gTimelineVerticalScroll = gTimelineVerticalScrollT;
    gTimelineVerticalScroll = fmaxf(0.f, fminf(gTimelineVerticalMax, gTimelineVerticalScroll));

    CLAY(CLAY_ID("Timeline"), {.layout = {COLM, .sizing = {GROW, CLAY_SIZING_FIXED(gTimeH)}}, PANEL}) {
        CLAY(CLAY_ID("TlBar"), {.layout = {.sizing = {GROW, FIX(56)}, .padding = {14, 12, 0, 0}, .childGap = 4, .childAlignment = AL_Y}}) {
            if (TimelineToolIconButton(CLAY_ID("ToolPtr"), I_POINTER, 36, 18, C_TEXT, gTimelineTool == 0, 9, 0)) { StellaSetTimelineTool(0); }
            if (TimelineToolIconButton(CLAY_ID("ToolHand"), I_HAND, 36, 18.9f, C_DIM, gTimelineTool == 1, 9, 1)) { StellaSetTimelineTool(1); }
            if (TimelineToolIconButton(CLAY_ID("ToolCut"), I_BLADE, 36, 18.9f, C_DIM, gTimelineTool == 2, 9, 2)) { StellaSetTimelineTool(2); }
            if (TimelineToolIconButton(CLAY_ID("ToolPlayheadCut"), I_PLAYHEAD_CUT, 36, 18.9f, C_DIM, false, 9, 3)) {
                StellaSetTimelineTool(0);
                PlutoTimelineEndPropertyEdit();
                TimelineCutSelectedAtPlayhead();
            }
            if (TimelineToolIconButton(CLAY_ID("ToolText"), I_TEXT, 36, 18.9f, C_DIM, gTimelineTool == 3, 9, 4)) {
                StellaSetTimelineTool(3);
                gRightTab = 3;
                gScroll = gScrollT = 0.f;
            }
            if (TimelineToolIconButton(CLAY_ID("ToolPen"), I_PEN, 36, 18.9f, C_DIM, gTimelineTool == 4, 9, 5)) {
                StellaSetTimelineTool(4);
            }
            GAPX(8)
            CLAY_AUTO_ID({.layout = {.sizing = {FIX(1), FIX(20)}}, .backgroundColor = RGB(46, 48, 54)}) {}
            GAPX(8)
            if (TimelineToolIconButton(CLAY_ID("ToolDel"), I_TRASH, 36, 18.9f, C_DIM, false, 9, 6)) PlutoTimelineDelete(gTimelineSelected);
            GAPX(8)
            if (TimelineToolIconButton(CLAY_ID("Undo"), I_UNDO, 34, 16.8f, RGB(143, 146, 155), false, 8, 7)) TimelineHistoryAction(false);
            if (TimelineToolIconButton(CLAY_ID("Redo"), I_REDO, 34, 16.8f, RGB(143, 146, 155), false, 8, 8)) TimelineHistoryAction(true);
            HSPACE
            Clay_ElementId blendPickerId = CLAY_ID("BlendModePicker");
            Bs blendPickerState = Interact(blendPickerId);
            CLAY(blendPickerId, {.layout = {.sizing = {FIX(118), FIX(32)}, .padding = {8, 8, 0, 0}, .childGap = 6, .childAlignment = AL_Y},
                                 .backgroundColor = Mix(RGB(24, 25, 29), RGB(39, 41, 47), blendPickerState.hover),
                                 .cornerRadius = CLAY_CORNER_RADIUS(8),
                                 .border = {.color = RGB(52, 54, 61), .width = CLAY_BORDER_OUTSIDE(1)}}) {
                Tx(gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount ? gBlendModeNames[gBlendModeSelected] : "Blend mode", 12.5f,
                   gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount ? C_TEXT : C_MUTED, 0);
                HSPACE
                Icon(I_CHEV_DN, 12, C_MUTED);
            }
            Clay_BoundingBox blendPickerBox = Clay_GetElementData(blendPickerId).boundingBox;
            gBlendModePickerBounds = (Rectangle){blendPickerBox.x, blendPickerBox.y, blendPickerBox.width, blendPickerBox.height};
            if (gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) gBlendModeMenuOpen = false;
            int keyframeOnPlayhead = TimelineKeyframeAtPlayheadForTab(gTimelineSelected, CurrentKeyframeTab());
            CLAY(CLAY_ID("KfGroup"), {.layout = {.sizing = {FIT, FIX(32)}, .childGap = 8, .childAlignment = AL_Y}}) {
                if (TimelineKeyframeToolbarButton(CLAY_ID("KfPrev"), I_KF_PREV, 30) &&
                    gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount) {
                    float prev = -1.f;
                    TimelineClipUi *clip = &gTimelineClips[gTimelineSelected];
                    for (int i = 0; i < clip->keyframeCount; i++)
                        if (clip->keyframes[i].time < gPlayhead - .001f && (prev < 0.f || clip->keyframes[i].time > prev)) prev = clip->keyframes[i].time;
                    gPlayhead = prev >= 0.f ? prev : 0.f;
                    if (prev >= 0.f) {
                        gSelectedKeyframeClip = gTimelineSelected;
                        gSelectedKeyframeTime = prev;
                    } else {
                        gSelectedKeyframeClip = -1;
                        gSelectedKeyframeTime = -1.f;
                    }
                    gPreviewDirty = true; gPreviewDebounce = 0.f;
                }
            if (TimelineKeyframeToolbarButton(CLAY_ID("KfToggle"),
                            keyframeOnPlayhead >= 0 ? I_KF_MINUS_NEXT : I_KF_PLUS_NEXT, 32) && gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount) {
                    if (keyframeOnPlayhead >= 0) {
                        float at = gTimelineClips[gTimelineSelected].keyframes[keyframeOnPlayhead].time;
                        PlutoTimelineDeleteKeyframeTab(gTimelineSelected, at, CurrentKeyframeTab());
                        TimelineCurveGraphRangeInvalidate();
                    } else if (PlutoTimelineAddKeyframe(gPlayhead)) {
                        gSelectedKeyframeClip = gTimelineSelected;
                        gSelectedKeyframeTime = gPlayhead;
                        TimelineCurveGraphRangeInvalidate();
                    }
                }
                if (TimelineKeyframeToolbarButton(CLAY_ID("KfNext"), I_KF_NEXT, 30) &&
                    gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount) {
                    float next = -1.f;
                    TimelineClipUi *clip = &gTimelineClips[gTimelineSelected];
                    for (int i = 0; i < clip->keyframeCount; i++)
                        if (clip->keyframes[i].time > gPlayhead + .001f && (next < 0.f || clip->keyframes[i].time < next)) next = clip->keyframes[i].time;
                    gPlayhead = next >= 0.f ? next : TimelineDuration();
                    if (next >= 0.f) {
                        gSelectedKeyframeClip = gTimelineSelected;
                        gSelectedKeyframeTime = next;
                    } else {
                        gSelectedKeyframeClip = -1;
                        gSelectedKeyframeTime = -1.f;
                    }
                    gPreviewDirty = true; gPreviewDebounce = 0.f;
                }
            }
            if (STELLA_GRAPH_EDITOR_ENABLED) GAPX(14)
            if (STELLA_GRAPH_EDITOR_ENABLED && gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount) {
                (void)TimelineToolIconButton(CLAY_ID("CurveEditorToggle"), I_CURVE, 36, 17.f,
                    C_DIM, gCurveEditorOpen, 9, 0);
                Clay_BoundingBox curveButton = Clay_GetElementData(CLAY_ID("CurveEditorToggle")).boundingBox;
                gCurveButtonBounds = (Rectangle){curveButton.x, curveButton.y, curveButton.width, curveButton.height};
            } else {
                gCurveButtonBounds = (Rectangle){0, 0, 0, 0};
            }
            if (STELLA_GRAPH_EDITOR_ENABLED) GAPX(6)
            if (IconBtn(CLAY_ID("ZoomOut"), I_ZOOM_OUT, 28, 16, C_DIM, false, 8))
                TimelineZoomAroundPlayhead(gTimelineZoom / 1.15f);
            Clay_ElementId zid = CLAY_ID("ZoomSlider");
            Bs zb = Interact(zid);
            if (Clay_PointerOver(zid) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) gDragId = zid.id;
            if (gDragId == zid.id && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                Clay_BoundingBox bb = Clay_GetElementData(zid).boundingBox;
                float t = bb.width > 1.f ? (mouse.x - bb.x) / bb.width : 0.f;
                t = fmaxf(0.f, fminf(1.f, t));
                TimelineZoomAroundPlayhead(.35f + t * 3.65f);
            }
            CLAY(zid, {.layout = {.sizing = {FIX(125), FIX(20)}}, .custom = {.customData = NC(K_SLIDER, RGB(48, 50, 57), RGB(150, 152, 160), C_CARD, (gTimelineZoom - .35f) / 3.65f, zb.hover * 1.5f, 0)}}) {}
            if (IconBtn(CLAY_ID("ZoomIn"), I_ZOOM_IN, 28, 16, C_DIM, false, 8))
                TimelineZoomAroundPlayhead(gTimelineZoom * 1.15f);
            GAPX(6)
            CLAY_AUTO_ID({.layout = {.sizing = {FIX(1), FIX(20)}}, .backgroundColor = RGB(45, 47, 52)}) {}
            GAPX(6)
            Clay_ElementId mid = CLAY_ID("Snap");
            Bs mb = Interact(mid);
            if (mb.clicked) PlutoTimelineSnap(!gTimelineSnap);
            CLAY(mid, {.layout = {.sizing = {FIX(36), FIX(36)}, .childAlignment = AL_C},
                       .backgroundColor = gTimelineSnap ? BtnBg(RGB(38, 40, 47), RGB(46, 48, 56), mb) : BtnBg(RGB(30, 31, 36), RGB(42, 44, 50), mb),
                       .cornerRadius = CLAY_CORNER_RADIUS(10),
                       .border = {.color = gTimelineSnap ? RGB(96, 100, 112) : RGB(48, 50, 58), .width = CLAY_BORDER_OUTSIDE(1)}}) {
                Icon(I_MAGNET, 17, gTimelineSnap ? C_TEXT : C_ICON);
            }
        }
        CLAY(CLAY_ID("TimeBody"), {.layout = {.layoutDirection = CLAY_LEFT_TO_RIGHT, .sizing = {GROW, GROW}}}) {
                CLAY(CLAY_ID("TimeTrackColumn"), {.layout = {COLM, .sizing = {GROW, GROW}}}) {
                    CLAY(CLAY_ID("RulerRow"), {.layout = {.sizing = {GROW, FIX(30)}}}) {
                        GAPX(60)
                        CLAY(CLAY_ID("Ruler"), {.layout = {.sizing = {GROW, GROW}},
                                                 .custom = {.customData = NC(K_RULER, C_CARD, C_CARD, C_CARD, 0,
                                                                      fmaxf(0.f, gTimeH - 90.5f), 0)}}) {}
                    }
                    CLAY(CLAY_ID("TrackViewport"), {.layout = {COLM, .sizing = {GROW, GROW}},
                        .clip = {.horizontal = true, .vertical = true, .childOffset = {0, -gTimelineVerticalScroll}}}) {
                        if (TimelineHasSubtitles()) TimelineTrackRow(TIMELINE_SUBTITLE_TRACK, gTimelineLaneHeight);
                        for (int i = 0; i < gTimelineVideoTracks; i++) {
                            int track = gTimelineVideoTrackIds[i];
                            TimelineTrackRow(track, fmaxf(0.1f, gTimelineLaneHeight * gTimelineTrackVis[track]));
                        }
                        for (int track = 0; track < gTimelineAudioTracks; track++)
                            TimelineTrackRow(TIMELINE_MAX_VIDEO_TRACKS + track,
                                fmaxf(0.1f, gTimelineLaneHeight * gTimelineAudioTrackVis[track]));
                    }
                }
                CLAY(CLAY_ID("TrackHeightRail"), {.layout = {COLM, .sizing = {FIX(24), GROW}, .childAlignment = {.x = CLAY_ALIGN_X_CENTER}}}) {
                    CLAY_AUTO_ID({.layout = {.sizing = {FIX(1), FIX(30)}}}) {}
                    Clay_ElementId heightId = CLAY_ID("TrackHeightZoom");
                    Bs hb = Interact(heightId);
                    if (hb.hover > .01f || gDragId == heightId.id) gResize = 2;
                    if (Clay_PointerOver(heightId) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) gDragId = heightId.id;
                    if (gDragId == heightId.id && IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                        Clay_BoundingBox hbb = Clay_GetElementData(heightId).boundingBox;
                        float t = hbb.height > 20.f ? 1.f - (mouse.y - hbb.y - 10.f) / (hbb.height - 20.f) : 0.f;
                        t = fmaxf(0.f, fminf(1.f, t));
                        gTimelineLaneHeight = TIMELINE_LANE_MIN + t * (TIMELINE_LANE_MAX - TIMELINE_LANE_MIN);
                    }
                    float laneT = (gTimelineLaneHeight - TIMELINE_LANE_MIN) / (TIMELINE_LANE_MAX - TIMELINE_LANE_MIN);
                    CLAY(heightId, {.layout = {.sizing = {GROW, GROW}},
                        .custom = {.customData = NC(K_VSLIDER, RGB(38, 39, 45), RGB(154, 157, 166), C_CARD, laneT, hb.hover, 0)}}) {}
        }
    }
}
}
