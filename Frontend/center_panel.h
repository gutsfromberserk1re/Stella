/* Center panel: preview and transport controls. */
/* ------------------------------------------------------------------ */
/* UI: preview (center)                                                */
/* ------------------------------------------------------------------ */
static const char *Timecode(float seconds) {
    if (seconds < 0.f) seconds = 0.f;
    const int fps = gPreviewFps > 0 ? gPreviewFps : 30;
    int frame = (int)floorf(seconds * (float)fps + .5f);
    int whole = frame / fps, frames = frame % fps;
    return Fmt("%02d:%02d:%02d:%02d", whole / 3600, (whole / 60) % 60, whole % 60, frames);
}

static float PreviewClamp(float value, float low, float high) {
    return fmaxf(low, fminf(high, value));
}

/* Match the rectangle produced by the WGPU text-layout + clip transform.
   The inspector transform changes the displayed frame, not its local anchor. */
static Rectangle PlutoTextScreenRect(Rectangle frame) {
    float scaleX = PreviewClamp(gNum[2] / 100.f, .01f, 10.f);
    float scaleY = PreviewClamp(gNum[3] / 100.f, .01f, 10.f);
    float width = gTextBoxW * scaleX * frame.width;
    float height = gTextBoxH * scaleY * frame.height;
    float angle = gRot * DEG2RAD;
    float cs = fabsf(cosf(angle));
    float sn = fabsf(sinf(angle));
    float boundsW = cs * width + sn * height;
    float boundsH = sn * width + cs * height;
    float centerX = frame.x + (gTextPosX + gNum[0] / 1920.f) * frame.width;
    float centerY = frame.y + (gTextPosY + gNum[1] / 1080.f) * frame.height;
    return (Rectangle){centerX - boundsW * .5f, centerY - boundsH * .5f, boundsW, boundsH};
}

static void UpdateTextToolBox(Clay_ElementId previewFrameId) {
    Clay_BoundingBox bounds = Clay_GetElementData(previewFrameId).boundingBox;
    Rectangle frame = {bounds.x, bounds.y, bounds.width, bounds.height};
    Vector2 mouse = GetMousePosition();
    bool frameValid = frame.width > 1.f && frame.height > 1.f;
    /* Text-frame interaction and handles are exclusive to the Text tool.
       Select remains a timeline/clip-selection tool; it must not leave a title
       transform rectangle floating over the preview. */
    bool textToolActive = (gTimelineTool == 3);

    if (!textToolActive) {
        gTextBoxDragging = false;
        gTextBoxMoving = false;
        gTextBoxMoveChanged = false;
        gTextBoxScreenRectValid = false;
        return;
    }

    gTextBoxScreenRectValid = false;
    if (textToolActive && gTextTitleSelected && frameValid && !gTextBoxDragging) {
        gTextBoxScreenRect = PlutoTextScreenRect(frame);
        gTextBoxScreenRectValid = true;
    }

    bool overFrame = frameValid && CheckCollisionPointRec(mouse, frame);
    bool overSelectedTitle = textToolActive && gTextTitleSelected && gTextBoxScreenRectValid &&
                             CheckCollisionPointRec(mouse, gTextBoxScreenRect);
    if (gTimelineTool == 3 && overFrame) gCross = true;
    if (overSelectedTitle) gHand = true;

    /* A single click grabs a title; a second click enters inline editing.
       This behaviour is deliberately limited to the Text tool. */
    if (textToolActive && !gTextBoxDragging && !gTextBoxMoving &&
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && overFrame) {
        static double lastTitleBoxClickAt;
        static char lastTitleBoxClickId[64];
        static Vector2 lastTitleBoxClickPoint;
        if (overSelectedTitle) {
            const char *clipId = (gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount)
                ? gTimelineClips[gTimelineSelected].id : "";
            double now = GetTime();
            float clickDistance = hypotf(mouse.x - lastTitleBoxClickPoint.x,
                                         mouse.y - lastTitleBoxClickPoint.y);
            bool doubleClick = clipId[0] && strcmp(lastTitleBoxClickId, clipId) == 0 &&
                               lastTitleBoxClickAt > 0.0 && now - lastTitleBoxClickAt <= .42 &&
                               clickDistance <= 10.f;
            if (doubleClick) {
                PlutoTextBeginDraft();
                gRightTab = 3;
                gTextBoxMoving = false;
                lastTitleBoxClickAt = 0.0;
                lastTitleBoxClickId[0] = 0;
            } else {
                lastTitleBoxClickAt = now;
                lastTitleBoxClickPoint = mouse;
                snprintf(lastTitleBoxClickId, sizeof(lastTitleBoxClickId), "%s", clipId);
                /* When the content editor already has focus, keep the first click
                   as an edit click. Otherwise it begins a movable title gesture. */
                if (!gTextInputFocused && clipId[0]) {
                    Rectangle box = gTextBoxScreenRect;
                    /* Close any previous text-edit burst, then snapshot the
                       selected title before the first drag delta is applied. */
                    PlutoTextAutoUpdateFlush();
                    PlutoTimelineEndPropertyEdit();
                    PlutoTextAutoUpdateObserve();
                    gTextBoxMoving = true;
                    gTextBoxMoveOffset = (Vector2){
                        box.x + box.width * .5f - mouse.x,
                        box.y + box.height * .5f - mouse.y
                    };
                    gTextBoxMoveChanged = false;
                    gTextInputFocused = false;
                    gTextFocusStartedAt = 0.0;
                }
            }
        } else {
            gTextInputFocused = false;
            gTextFocusStartedAt = 0.0;
            if (gTimelineTool == 3) {
                lastTitleBoxClickAt = 0.0;
                lastTitleBoxClickId[0] = 0;
                /* Clicking empty preview space with the Text tool creates a frame. */
                gTextBoxMoving = false;
                gTextBoxDragging = true;
                gTextBoxDragStart = (Vector2){
                    PreviewClamp(mouse.x, frame.x, frame.x + frame.width),
                    PreviewClamp(mouse.y, frame.y, frame.y + frame.height)
                };
                gTextBoxDragRect = (Rectangle){gTextBoxDragStart.x, gTextBoxDragStart.y, 1.f, 1.f};
                gTextBoxScreenRectValid = false;
            }
        }
    }

    if (gTextBoxMoving) {
        gCross = true;
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float centerX = mouse.x + gTextBoxMoveOffset.x;
            float centerY = mouse.y + gTextBoxMoveOffset.y;
            /* The title's stored local anchor is offset by the clip Transform
               position. Subtract that offset so the overlay and rendered title
               remain aligned even when the clip itself has been moved. */
            /* Smart limit: the box may leave the frame until it is completely off screen, no further. */
            float lim[4]; PlutoTextPosLimits(lim);
            float nextX = PreviewClamp((centerX - frame.x) / frame.width - gNum[0] / 1920.f, lim[0], lim[1]);
            float nextY = PreviewClamp((centerY - frame.y) / frame.height - gNum[1] / 1080.f, lim[2], lim[3]);
            if (fabsf(nextX - gTextPosX) > .0002f || fabsf(nextY - gTextPosY) > .0002f) {
                gTextPosX = nextX;
                gTextPosY = nextY;
                gTextBoxMoveChanged = true;
                /* Keep the gesture local while the pointer is down. One timeline
                   update is committed on release, not one per preview frame. */
            }
        } else {
            gTextBoxMoving = false;
            if (gTextBoxMoveChanged) {
                /* Commit the final position once so Select-tool dragging creates
                   one clean undo step and cannot be overwritten by stale props. */
                (void)PlutoTextApply(false, false);
                PlutoTextAutoUpdateAcknowledge();
                gPreviewDirty = true;
                gPreviewDebounce = 0.f;
            }
            gTextBoxMoveChanged = false;
        }
        if (gTextTitleSelected && frameValid) {
            gTextBoxScreenRect = PlutoTextScreenRect(frame);
            gTextBoxScreenRectValid = true;
        }
    }

    if (gTextBoxDragging) {
        gCross = true;
        float endX = PreviewClamp(mouse.x, frame.x, frame.x + frame.width);
        float endY = PreviewClamp(mouse.y, frame.y, frame.y + frame.height);
        float left = fminf(gTextBoxDragStart.x, endX);
        float top = fminf(gTextBoxDragStart.y, endY);
        gTextBoxDragRect = (Rectangle){left, top,
            fabsf(endX - gTextBoxDragStart.x), fabsf(endY - gTextBoxDragStart.y)};

        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            Rectangle selection = gTextBoxDragRect;
            gTextBoxDragging = false;
            if (frameValid) {
                if (selection.width < 12.f) { selection.width = fminf(220.f, frame.width * .38f); selection.x = PreviewClamp(gTextBoxDragStart.x - selection.width * .5f, frame.x, frame.x + frame.width - selection.width); }
                if (selection.height < 12.f) { selection.height = fminf(100.f, frame.height * .24f); selection.y = PreviewClamp(gTextBoxDragStart.y - selection.height * .5f, frame.y, frame.y + frame.height - selection.height); }
                float x = (selection.x + selection.width * .5f - frame.x) / frame.width;
                float y = (selection.y + selection.height * .5f - frame.y) / frame.height;
                PlutoTextCreateBox(x, y, selection.width / frame.width, selection.height / frame.height);
            }
        }
    }
}
static bool PenMaskWritePoints(bool live) {
    if (gPenPointCount < 3 || gPenPointCount > STELLA_MASK_MAX_POINTS) return false;
    char properties[8192];
    size_t used = (size_t)snprintf(properties, sizeof(properties),
        "[{\"path\":\"props.mask.points\",\"value\":[");
    if (used >= sizeof(properties)) return false;
    for (int i = 0; i < gPenPointCount; i++) {
        int written = snprintf(properties + used, sizeof(properties) - used,
            "%s[%.6f,%.6f]", i ? "," : "", gPenPoints[i].x, gPenPoints[i].y);
        if (written < 0 || (size_t)written >= sizeof(properties) - used) return false;
        used += (size_t)written;
    }
    if (used + 3 >= sizeof(properties)) return false;
    properties[used++] = ']';
    properties[used++] = '}';
    properties[used++] = ']';
    properties[used] = 0;
    return live ? PlutoTimelineSetPropertiesLiveJson(properties)
                : PlutoTimelineSetPropertiesJson(properties);
}

static void PenFinishPreviewDrag(void) {
    if (gPenDragChanged && gTimelinePropertyEditOpen) PlutoTimelineEndPropertyEdit();
    gPenMaskDragWhole = false;
    gPenNodeDragActive = false;
    gPenNodeDragIndex = -1;
    gPenDragChanged = false;
}

static int PenMaskNearestNode(Vector2 mouse, Rectangle frame, float maxDistance) {
    int nearest = -1;
    float nearestDistance = maxDistance;
    for (int i = 0; i < gPenPointCount; i++) {
        Vector2 point = {frame.x + gPenPoints[i].x * frame.width,
                         frame.y + gPenPoints[i].y * frame.height};
        float distance = hypotf(mouse.x - point.x, mouse.y - point.y);
        if (distance <= nearestDistance) {
            nearestDistance = distance;
            nearest = i;
        }
    }
    return nearest;
}

static bool PenMaskContainsPoint(Vector2 mouse, Rectangle frame) {
    if (gPenPointCount < 3 || !gPenPathClosed) return false;
    bool inside = false;
    for (int i = 0, j = gPenPointCount - 1; i < gPenPointCount; j = i++) {
        Vector2 a = {frame.x + gPenPoints[j].x * frame.width,
                     frame.y + gPenPoints[j].y * frame.height};
        Vector2 b = {frame.x + gPenPoints[i].x * frame.width,
                     frame.y + gPenPoints[i].y * frame.height};
        float dx = b.x - a.x, dy = b.y - a.y;
        float lengthSq = dx * dx + dy * dy;
        float t = lengthSq > 0.0001f
            ? PreviewClamp(((mouse.x - a.x) * dx + (mouse.y - a.y) * dy) / lengthSq, 0.f, 1.f)
            : 0.f;
        float edgeDistance = hypotf(mouse.x - (a.x + t * dx), mouse.y - (a.y + t * dy));
        if (edgeDistance <= 8.f) return true;
        if (((a.y > mouse.y) != (b.y > mouse.y)) &&
            (mouse.x < (b.x - a.x) * (mouse.y - a.y) / ((b.y - a.y) + 0.000001f) + a.x))
            inside = !inside;
    }
    return inside;
}

static void PenToolReset(bool disableAppliedMask) {
    if (gPenMaskDragWhole || gPenNodeDragActive) PenFinishPreviewDrag();
    if (disableAppliedMask && gPenMaskEnabled && gTimelineSelected >= 0 &&
        gTimelineSelected < gTimelineClipCount && gPenClipId[0] &&
        strcmp(gPenClipId, gTimelineClips[gTimelineSelected].id) == 0) {
        PlutoTimelineSetBoolProperty("props.mask.enabled", false);
        gPreviewDirty = true;
    }
    gPenPointCount = 0;
    gPenPathClosed = false;
    gPenMaskEnabled = false;
    gPenClipId[0] = 0;
}

static void UpdatePenToolPath(Clay_ElementId previewFrameId) {
    Clay_BoundingBox bounds = Clay_GetElementData(previewFrameId).boundingBox;
    Rectangle frame = {bounds.x, bounds.y, bounds.width, bounds.height};
    if (frame.width < 2.f || frame.height < 2.f) return;

    if (gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount) {
        const char *selectedId = gTimelineClips[gTimelineSelected].id;
        if (gPenClipId[0] && strcmp(gPenClipId, selectedId) != 0) {
            PenFinishPreviewDrag();
            PenToolReset(false);
        }
        if (!gPenClipId[0]) snprintf(gPenClipId, sizeof(gPenClipId), "%s", selectedId);
    } else if (gPenClipId[0]) {
        /* An empty timeline selection must not leave the previous clip's
           editing outline floating over whichever media is now in preview. */
        PenFinishPreviewDrag();
        PenToolReset(false);
    }

    Vector2 mouse = GetMousePosition();
    bool overFrame = CheckCollisionPointRec(mouse, frame);
    bool penActive = gTimelineTool == 4;
    bool temporaryNodeTool = penActive && gCtrlDown;
    bool validVideoClip = gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount &&
                          gTimelineClips[gTimelineSelected].track < TIMELINE_MAX_VIDEO_TRACKS;
    bool playheadOnSelectedClip = validVideoClip &&
        gPlayhead >= gTimelineClips[gTimelineSelected].start - 0.0001f &&
        gPlayhead < gTimelineClips[gTimelineSelected].start + gTimelineClips[gTimelineSelected].duration - 0.0001f;
    /* A mask belongs to one clip frame. If the playhead is outside that clip,
       keep the saved mask but hide all its edit handles and preview outline. */

    if (IsKeyPressed(KEY_ESCAPE) && (penActive || gPenMaskDragWhole || gPenNodeDragActive)) {
        PenToolReset(true);
        return;
    }

    /* Ctrl is a temporary node tool while Pen remains selected. A drag begun
       on a vertex continues until mouse release or Ctrl is released. */
    if (gPenNodeDragActive) {
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) || !gCtrlDown || !playheadOnSelectedClip) {
            PenFinishPreviewDrag();
            return;
        }
        Vector2 next = {
            PreviewClamp((mouse.x - frame.x) / frame.width, 0.f, 1.f),
            PreviewClamp((mouse.y - frame.y) / frame.height, 0.f, 1.f)
        };
        Vector2 *point = &gPenPoints[gPenNodeDragIndex];
        if (fabsf(point->x - next.x) > 0.00001f || fabsf(point->y - next.y) > 0.00001f) {
            *point = next;
            if (PenMaskWritePoints(true)) gPenDragChanged = true;
        }
        gHand = true;
        return;
    }

    /* Select tool moves the closed mask as one object from its fill or edge. */
    if (gPenMaskDragWhole) {
        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT) || !playheadOnSelectedClip) {
            PenFinishPreviewDrag();
            return;
        }
        float dx = (mouse.x - gPenDragLastMouse.x) / frame.width;
        float dy = (mouse.y - gPenDragLastMouse.y) / frame.height;
        float minX = 1.f, minY = 1.f, maxX = 0.f, maxY = 0.f;
        for (int i = 0; i < gPenPointCount; i++) {
            minX = fminf(minX, gPenPoints[i].x); maxX = fmaxf(maxX, gPenPoints[i].x);
            minY = fminf(minY, gPenPoints[i].y); maxY = fmaxf(maxY, gPenPoints[i].y);
        }
        dx = PreviewClamp(dx, -minX, 1.f - maxX);
        dy = PreviewClamp(dy, -minY, 1.f - maxY);
        if (fabsf(dx) > 0.000001f || fabsf(dy) > 0.000001f) {
            for (int i = 0; i < gPenPointCount; i++) {
                gPenPoints[i].x += dx;
                gPenPoints[i].y += dy;
            }
            if (PenMaskWritePoints(true)) gPenDragChanged = true;
        }
        gPenDragLastMouse = mouse;
        gHand = true;
        return;
    }

    if (penActive && temporaryNodeTool) {
        int hoveredNode = overFrame && playheadOnSelectedClip && gPenMaskEnabled && gPenPathClosed && gPenMaskOutlineVisible
            ? PenMaskNearestNode(mouse, frame, 12.f) : -1;
        if (hoveredNode >= 0) gHand = true;
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && hoveredNode >= 0 && validVideoClip) {
            gPenNodeDragActive = true;
            gPenNodeDragIndex = hoveredNode;
            gPenDragLastMouse = mouse;
            gPenDragChanged = false;
        }
        return; /* Ctrl+Pen never adds a new vertex. */
    }

    if (gTimelineTool == 0 && playheadOnSelectedClip && gPenMaskEnabled && gPenPathClosed && gPenMaskOutlineVisible && overFrame) {
        bool overMask = PenMaskContainsPoint(mouse, frame);
        if (overMask) gHand = true;
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && overMask && validVideoClip) {
            gPenMaskDragWhole = true;
            gPenDragLastMouse = mouse;
            gPenDragChanged = false;
            gHand = true;
        }
    }

    if (!penActive) return;
    if (overFrame) gCross = true;
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && overFrame) {
        PenToolReset(true);
        return;
    }
    if (!IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || !overFrame) return;
    if (!playheadOnSelectedClip) {
        snprintf(gBackendMessage, sizeof(gBackendMessage), "Move the playhead inside the selected video clip to edit its mask");
        return;
    }
    if (gPenPathClosed) PenToolReset(false);
    Vector2 normalized = {
        PreviewClamp((mouse.x - frame.x) / frame.width, 0.f, 1.f),
        PreviewClamp((mouse.y - frame.y) / frame.height, 0.f, 1.f)
    };
    if (gPenPointCount >= 3) {
        Vector2 first = {frame.x + gPenPoints[0].x * frame.width, frame.y + gPenPoints[0].y * frame.height};
        if (hypotf(mouse.x - first.x, mouse.y - first.y) <= 13.f) {
            gPenPathClosed = true;
            gPenMaskEnabled = true;
            snprintf(gPenClipId, sizeof(gPenClipId), "%s", gTimelineClips[gTimelineSelected].id);
            gPenMaskOutlineVisible = true;
            TimelineSetMaskOutlineVisible(gPenClipId, true);
            char updates[12288];
            size_t used = (size_t)snprintf(updates, sizeof(updates), "[{\"path\":\"props.mask.enabled\",\"value\":true},{\"path\":\"props.mask.points\",\"value\":[");
            for (int i = 0; i < gPenPointCount && used < sizeof(updates); i++) {
                used += (size_t)snprintf(updates + used, sizeof(updates) - used,
                    "%s[%.6f,%.6f]", i ? "," : "", gPenPoints[i].x, gPenPoints[i].y);
            }
            if (used + 3 < sizeof(updates)) {
                updates[used++] = ']'; updates[used++] = '}'; updates[used++] = ']'; updates[used] = 0;
                PlutoTimelineSetPropertiesJson(updates);
                gPreviewDirty = true;
            }
            return;
        }
    }
    if (gPenPointCount < STELLA_MASK_MAX_POINTS) {
        gPenPoints[gPenPointCount++] = normalized;
    }
}

static void CenterPanel(void) {
    static const int resolutions[] = {240, 480, 720, 1080};
    Clay_BoundingBox qb = Clay_GetElementData(CLAY_ID("PreviewQuality")).boundingBox;
    gPreviewQualityRect = (Rectangle){qb.x, qb.y, qb.width, qb.height};
    Clay_BoundingBox fb = Clay_GetElementData(CLAY_ID("PreviewFps")).boundingBox;
    gPreviewFpsRect = (Rectangle){fb.x, fb.y, fb.width, fb.height};
    Rectangle menu = {gPreviewQualityRect.x, gPreviewQualityRect.y - 4 * 32.f - 6.f, 96.f, 4 * 32.f};
    Rectangle fpsMenu = {gPreviewFpsRect.x + gPreviewFpsRect.width - 88.f, gPreviewFpsRect.y - 3 * 32.f - 6.f, 88.f, 3 * 32.f};
    if (gPreviewMenuOpen && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        Vector2 mouse = GetMousePosition();
        if (mouse.x >= menu.x && mouse.x <= menu.x + menu.width && mouse.y >= menu.y && mouse.y <= menu.y + menu.height) {
            int option = (int)((mouse.y - menu.y) / 32.f);
            if (option >= 0 && option < 4) { gPreviewRes = resolutions[option]; gPreviewDirty = true; }
            gPreviewMenuOpen = false;
        } else if (!(mouse.x >= gPreviewQualityRect.x && mouse.x <= gPreviewQualityRect.x + gPreviewQualityRect.width &&
                     mouse.y >= gPreviewQualityRect.y && mouse.y <= gPreviewQualityRect.y + gPreviewQualityRect.height)) gPreviewMenuOpen = false;
    }
    if (gPreviewFpsMenuOpen && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        Vector2 mouse = GetMousePosition();
        if (mouse.x >= fpsMenu.x && mouse.x <= fpsMenu.x + fpsMenu.width && mouse.y >= fpsMenu.y && mouse.y <= fpsMenu.y + fpsMenu.height) {
            static const int rates[] = {24, 30, 60};
            int option = (int)((mouse.y - fpsMenu.y) / 32.f);
            if (option >= 0 && option < 3) { gPreviewFps = rates[option]; gPreviewDirty = true; }
            gPreviewFpsMenuOpen = false;
        } else if (!(mouse.x >= gPreviewFpsRect.x && mouse.x <= gPreviewFpsRect.x + gPreviewFpsRect.width &&
                     mouse.y >= gPreviewFpsRect.y && mouse.y <= gPreviewFpsRect.y + gPreviewFpsRect.height)) gPreviewFpsMenuOpen = false;
    }
    gPreviewMenuT = EaseIO(AnimLin(CLAY_ID("PreviewMenuAnim").id, gPreviewMenuOpen ? 1.f : 0.f, .16f));
    gPreviewFpsMenuT = EaseIO(AnimLin(CLAY_ID("PreviewFpsMenuAnim").id, gPreviewFpsMenuOpen ? 1.f : 0.f, .16f));
    Clay_BoundingBox pb = Clay_GetElementData(CLAY_ID("PreviewArea")).boundingBox;
    float aw = pb.width - 28, ah = pb.height - 28;
    if (aw < 60 || ah < 60) { aw = 640; ah = 360; }
    float pw, ph;
    if (aw / ah > 16.f / 9.f) { ph = ah; pw = ah * 16.f / 9.f; } else { pw = aw; ph = aw * 9.f / 16.f; }

    CLAY(CLAY_ID("Center"), {.layout = {COLM, .sizing = {GROW, GROW}}, PANEL}) {
        CLAY(CLAY_ID("PreviewArea"), {.layout = {.sizing = {GROW, GROW}, .padding = CLAY_PADDING_ALL(14), .childAlignment = AL_C},
                                      .clip = {.horizontal = true, .vertical = true}}) {
            CLAY(CLAY_ID("PreviewFrame"), {.layout = {.sizing = {FIX(pw), FIX(ph)}},
                                           .custom = {.customData = NC(K_PREVIEW, C_BG, C_BG, C_BG, 0, 0, 0)}}) {}
        }
        Clay_ElementId previewFrameId = CLAY_ID("PreviewFrame");
        UpdateTextToolBox(previewFrameId);
        UpdatePenToolPath(previewFrameId);
        CLAY(CLAY_ID("Transport"), {.layout = {.sizing = {GROW, FIX(56)}, .padding = {14, 14, 0, 4}, .childAlignment = AL_Y}}) {
            CLAY(CLAY_ID("TimeL"), {.layout = {.sizing = {GROW, FIT}, .childGap = 7, .childAlignment = AL_Y}}) {
                Tx(Timecode(gPlayhead), 15, C_TEXT, 1);
                Tx("/", 14, C_MUTED, 0);
                Tx(Timecode(TimelineDuration()), 14, C_MUTED, 0);
            }
            CLAY(CLAY_ID("TransC"), {.layout = {.sizing = {FIT, FIT}, .childGap = 12, .childAlignment = AL_Y}}) {
                if (IconBtn(CLAY_ID("SkipB"), I_SKIP_B, 32, 16, C_DIM, false, 16)) { gPlayhead = 0.f; gPreviewDirty = true; }
                if (IconBtn(CLAY_ID("PrevF"), I_CHEV_L, 28, 14, C_DIM, false, 14)) { gPlayhead = fmaxf(0.f, gPlayhead - 1.f / (float)fmaxf(1, gPreviewFps)); gPreviewDirty = true; }
                Clay_ElementId pid = CLAY_ID("Play");
                Bs b = Interact(pid);
                if (b.clicked) PlutoTogglePlayback();
                float sz = 44.f + 3.f * b.hover - 3.f * b.press;
                CLAY(pid, {.layout = {.sizing = {FIX(50), FIX(50)}, .childAlignment = AL_C}}) {
                    CLAY_AUTO_ID({.layout = {.sizing = {FIX(sz), FIX(sz)}, .childAlignment = AL_C},
                                  .backgroundColor = Dark(RGB(244, 244, 247), b.press * .12f), .cornerRadius = CLAY_CORNER_RADIUS(sz / 2)}) {
                        Icon(gTimelinePlaying ? I_PAUSE : I_PLAY, 18, RGB(12, 12, 14));
                    }
                }
                if (IconBtn(CLAY_ID("NextF"), I_CHEV_R, 28, 14, C_DIM, false, 14)) { gPlayhead = fminf(TimelineDuration(), gPlayhead + 1.f / (float)fmaxf(1, gPreviewFps)); gPreviewDirty = true; }
                if (IconBtn(CLAY_ID("SkipF"), I_SKIP_F, 32, 16, C_DIM, false, 16)) { gPlayhead = TimelineDuration(); gPreviewDirty = true; }
            }
            CLAY(CLAY_ID("TransR"), {.layout = {.sizing = {GROW, FIT}, .childGap = 10, .childAlignment = {.x = CLAY_ALIGN_X_RIGHT, .y = CLAY_ALIGN_Y_CENTER}}}) {
                Clay_ElementId previewQuality = CLAY_ID("PreviewQuality");
                Bs q = Interact(previewQuality);
                if (q.clicked) { gPreviewMenuOpen = !gPreviewMenuOpen; gPreviewFpsMenuOpen = false; }
                CLAY(previewQuality, {.layout = {.sizing = {FIT, FIX(35)}, .padding = {12, 12, 0, 0}, .childGap = 6, .childAlignment = AL_Y},
                                      .backgroundColor = Mix(RGB(30, 31, 36), RGB(44, 46, 52), q.hover * .75f),
                                      .cornerRadius = CLAY_CORNER_RADIUS(9),
                                      .border = {.color = Mix(RGB(42, 44, 50), RGB(72, 76, 86), q.hover * .75f), .width = CLAY_BORDER_OUTSIDE(1)}}) {
                    Tx(Fmt("%dp", gPreviewRes), 15, C_TEXT, 0);
                    Icon(I_CHEV_DN, 14, C_MUTED);
                }
                Clay_ElementId previewFps = CLAY_ID("PreviewFps");
                Bs f = Interact(previewFps);
                if (f.clicked) { gPreviewFpsMenuOpen = !gPreviewFpsMenuOpen; gPreviewMenuOpen = false; }
                CLAY(previewFps, {.layout = {.sizing = {FIT, FIX(35)}, .padding = {12, 12, 0, 0}, .childGap = 6, .childAlignment = AL_Y},
                                  .backgroundColor = Mix(RGB(30, 31, 36), RGB(44, 46, 52), f.hover * .75f),
                                  .cornerRadius = CLAY_CORNER_RADIUS(9),
                                  .border = {.color = Mix(RGB(42, 44, 50), RGB(72, 76, 86), f.hover * .75f), .width = CLAY_BORDER_OUTSIDE(1)}}) {
                    Tx(Fmt("%d fps", gPreviewFps), 15, C_TEXT, 0);
                    Icon(I_CHEV_DN, 14, C_MUTED);
                }
                if (IconBtn(CLAY_ID("GridBtn"), I_GRID, 35, 20, C_DIM, gTimelineGrid, 9)) gTimelineGrid = !gTimelineGrid;
            }
        }
    }
}

