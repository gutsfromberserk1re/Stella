/* ------------------------------------------------------------------ */
/* Speed ramp: double-click "Speed" in the Transform tab.              */
/* A panel slides in beside the timeline and shows the selected clip's */
/* speed over time. Points are stored in props.transform.speedRamp as  */
/* [{"t": 0..1, "s": speed}], eased with a smoothstep in log-speed     */
/* space (the Rust backend uses the exact same maths).                 */
/* ------------------------------------------------------------------ */
#define RAMP_MAX_PTS   32
#define RAMP_MIN_SPEED 0.1f
#define RAMP_MAX_SPEED 10.f
#define RAMP_MIN_ZOOM_CAP 40.f   /* the real cap grows with clip length so you can reach single frames */

static float gRampSlide;                    /* 0 closed .. 1 open (animated) */
static float gRampZoom = 1.f, gRampView = 0.f;   /* visible window: [view, view + 1/zoom] */
static float gRampPts[RAMP_MAX_PTS][2];     /* working copy: {t, speed} */
static int   gRampN, gRampSel = -1, gRampDrag = -1;
static bool  gRampScrub, gRampDragMoved, gRampZoomDrag;
static bool  gRampHand, gRampPan;           /* hand tool toggle / panning in progress */
static int   gRampPanButton = MOUSE_BUTTON_LEFT;
static float gRampMaxZoom = RAMP_MIN_ZOOM_CAP;
static Vector2 gRampLastM, gRampPointPx;    /* last mouse position / dragged point's on-screen position */
static char  gRampClipId[64];

static float RampPanelFullWidth(void) {
    return fmaxf(380.f, fminf(560.f, (float)GetScreenWidth() * .42f));
}

static TimelineClipUi *RampClip(void) {
    if (gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return NULL;
    TimelineClipUi *clip = &gTimelineClips[gTimelineSelected];
    if (clip->isTitle || clip->isSubtitle || clip->isAdjustment) return NULL;
    if (strcmp(clip->kind, "audio") == 0) return NULL;
    return clip;
}

static float RampRate(const float p[][2], int n, float u) {
    if (n < 2) return n == 1 ? p[0][1] : 1.f;
    if (u < 0.f) u = 0.f; else if (u > 1.f) u = 1.f;
    if (u <= p[0][0]) return p[0][1];
    for (int i = 0; i + 1 < n; i++) {
        float t0 = p[i][0], s0 = p[i][1], t1 = p[i + 1][0], s1 = p[i + 1][1];
        if (u <= t1) {
            float f = (u - t0) / fmaxf(1e-6f, t1 - t0);
            f = f < 0.f ? 0.f : f > 1.f ? 1.f : f;
            float e = f * f * (3.f - 2.f * f);
            return expf(logf(s0) + (logf(s1) - logf(s0)) * e);
        }
    }
    return p[n - 1][1];
}

/* plot area = graph minus a horizontal margin so end points are not clipped */
static Rectangle RampPlot(Rectangle g) { return (Rectangle){g.x + 18.f, g.y, fmaxf(10.f, g.width - 36.f), g.height}; }
static float RampYOf(Rectangle pl, float s) {
    float t = (log10f(Clampf(s, RAMP_MIN_SPEED, RAMP_MAX_SPEED)) + 1.f) * .5f;
    return pl.y + 26.f + (pl.height - 52.f) * (1.f - t);
}
static float RampSpeedAtY(Rectangle pl, float y) {
    float t = 1.f - (y - pl.y - 26.f) / fmaxf(1.f, pl.height - 52.f);
    return powf(10.f, Clampf(t, 0.f, 1.f) * 2.f - 1.f);
}
static float RampXOf(Rectangle pl, float u) { return (float)(pl.x + ((double)u - (double)gRampView) * (double)gRampZoom * (double)pl.width); }
static float RampUAtX(Rectangle pl, float x) { return (float)((double)gRampView + ((double)x - (double)pl.x) / ((double)gRampZoom * (double)pl.width)); }
static void RampClampView(void) { gRampView = Clampf(gRampView, 0.f, fmaxf(0.f, 1.f - 1.f / gRampZoom)); }

/* Zoom while keeping `anchorU` at the same place on screen. */
static void RampSetZoom(float zoom, float anchorU) {
    float oldSpan = 1.f / gRampZoom;
    float frac = oldSpan > 0.f ? (anchorU - gRampView) / oldSpan : .5f;
    gRampZoom = Clampf(zoom, 1.f, gRampMaxZoom);
    gRampView = anchorU - frac / gRampZoom;
    RampClampView();
}

static void RampSync(TimelineClipUi *clip) {
    if (!clip) { gRampClipId[0] = 0; gRampN = 0; gRampSel = gRampDrag = -1; return; }
    if (strcmp(gRampClipId, clip->id) != 0) {
        snprintf(gRampClipId, sizeof(gRampClipId), "%s", clip->id);
        gRampSel = gRampDrag = -1; gRampZoom = 1.f; gRampView = 0.f;
    }
    if (gRampDrag >= 0) return;     /* never overwrite a point while it is being dragged */
    if (clip->speedRampCount >= 2) {
        gRampN = clip->speedRampCount;
        memcpy(gRampPts, clip->speedRamp, sizeof(float) * 2 * (size_t)gRampN);
    } else {
        float s = Clampf(clip->speed > 0.f ? clip->speed : 1.f, RAMP_MIN_SPEED, RAMP_MAX_SPEED);
        gRampN = 2;
        gRampPts[0][0] = 0.f; gRampPts[0][1] = s;
        gRampPts[1][0] = 1.f; gRampPts[1][1] = s;
    }
    if (gRampSel >= gRampN) gRampSel = -1;
}

static bool RampCommit(TimelineClipUi *clip, bool clear) {
    char id[128], request[3584];
    PlutoJsonEscape(clip->id, id, sizeof(id));
    int n = snprintf(request, sizeof(request),
        "{\"command\":\"timeline_set_clip_property\",\"id\":\"%s\",\"path\":\"props.transform.speedRamp\",\"value\":[", id);
    if (!clear)
        for (int i = 0; i < gRampN && n > 0 && (size_t)n < sizeof(request) - 80; i++)
            n += snprintf(request + n, sizeof(request) - (size_t)n, "%s{\"t\":%.9f,\"s\":%.4f}", i ? "," : "",
                          gRampPts[i][0], gRampPts[i][1]);
    n += snprintf(request + n, sizeof(request) - (size_t)n, "],\"at\":%.6f,\"live\":false}", gPlayhead);
    if (n <= 0 || (size_t)n >= sizeof(request)) return false;
    PlutoTimelineEndPropertyEdit();
    bool ok = PlutoTimelineCall(request);
    if (ok) {
        gPreviewDirty = true;
        gPreviewDebounce = 0.f;
        TimelineCurveGraphRangeInvalidate();
    }
    return ok;
}

static float RampPlayheadU(const TimelineClipUi *clip) {
    return (gPlayhead - clip->start) / fmaxf(.001f, clip->duration);
}

static int RampPointAtPlayhead(const TimelineClipUi *clip) {
    float dur = fmaxf(.001f, clip->duration);
    float u = RampPlayheadU(clip);
    float tol = .5f / fmaxf(1.f, (float)gPreviewFps) / dur;     /* exactly half a frame, whatever the clip length */
    for (int i = 0; i < gRampN; i++) if (fabsf(gRampPts[i][0] - u) <= tol) return i;
    return -1;
}

static void RampAddPointAt(TimelineClipUi *clip, float u) {
    if (gRampN >= RAMP_MAX_PTS || u <= 0.f || u >= 1.f) return;
    float s = RampRate(gRampPts, gRampN, u);        /* the curve is unchanged by the new point */
    int pos = 0;
    while (pos < gRampN && gRampPts[pos][0] < u) pos++;
    memmove(&gRampPts[pos + 1], &gRampPts[pos], sizeof(float) * 2 * (size_t)(gRampN - pos));
    gRampPts[pos][0] = u; gRampPts[pos][1] = s;
    gRampN++;
    gRampSel = pos;
    RampCommit(clip, false);
}

/* + adds a point at the playhead; when the playhead is on one it becomes - and removes it. */
static void RampToggleAtPlayhead(TimelineClipUi *clip) {
    float u = RampPlayheadU(clip);
    if (u < 0.f || u > 1.f) return;
    int hit = RampPointAtPlayhead(clip);
    if (hit >= 0) {
        if (hit == 0 || hit == gRampN - 1) return;          /* the two end points always stay */
        memmove(&gRampPts[hit], &gRampPts[hit + 1], sizeof(float) * 2 * (size_t)(gRampN - hit - 1));
        gRampN--;
        gRampSel = -1;
        RampCommit(clip, false);
    } else RampAddPointAt(clip, u);
}

static Rectangle RampBox(const char *name) {
    Clay_BoundingBox b = Clay_GetElementData(CLAY_SIDI(S(name), 0)).boundingBox;
    return (Rectangle){b.x, b.y, b.width, b.height};
}

static void SpeedRampLogic(void) {
    TimelineClipUi *clip = RampClip();
    RampSync(clip);
    if (!gRampOpen || gRampSlide < .98f || !clip) { gRampScrub = false; gRampZoomDrag = false; gRampDrag = -1; return; }
    Rectangle g = RampBox("RampGraph");
    if (g.width < 60.f || g.height < 40.f) return;
    Rectangle pl = RampPlot(g);
    Vector2 m = GetMousePosition();
    /* deep enough to land on a single frame: about 6 frames fill the graph at full zoom */
    gRampMaxZoom = fmaxf(RAMP_MIN_ZOOM_CAP, clip->duration * fmaxf(1.f, (float)gPreviewFps) / 6.f);
    bool inGraph = CheckCollisionPointRec(m, g);
    float dur = fmaxf(.001f, clip->duration);
    float phU = RampPlayheadU(clip);
    static float lastPhU = -1.f;

    /* wheel: zoom around the pointer; shift+wheel pans */
    if (inGraph && fabsf(gWheelDelta) > .001f && !gCtrlDown) {
        if (gShiftDown) { gRampView -= gWheelDelta * .08f / gRampZoom; RampClampView(); }
        else RampSetZoom(gRampZoom * powf(1.3f, gWheelDelta), RampUAtX(pl, m.x));
    }
    /* keep the playhead in view when it moves from the timeline */
    if (gRampZoom > 1.001f && !gRampScrub && !gRampZoomDrag && fabsf(phU - lastPhU) > 1e-5f && phU >= 0.f && phU <= 1.f) {
        float span = 1.f / gRampZoom;
        if (phU < gRampView || phU > gRampView + span) { gRampView = phU - span * .5f; RampClampView(); }
    }
    lastPhU = phU;

    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        Rectangle zoomOut = RampBox("RampZoomOut"), zoomIn = RampBox("RampZoomIn"), zoomTrack = RampBox("RampZoomTrack");
        Rectangle addBtn = RampBox("RampAdd"), resetBtn = RampBox("RampReset"), handBtn = RampBox("RampHand");
        zoomTrack.y -= 8.f; zoomTrack.height += 16.f;
        float anchor = (phU >= gRampView && phU <= gRampView + 1.f / gRampZoom) ? phU : gRampView + .5f / gRampZoom;
        if (CheckCollisionPointRec(m, zoomOut)) RampSetZoom(gRampZoom / 2.f, anchor);
        else if (CheckCollisionPointRec(m, zoomIn)) RampSetZoom(gRampZoom * 2.f, anchor);
        else if (CheckCollisionPointRec(m, zoomTrack)) gRampZoomDrag = true;
        else if (CheckCollisionPointRec(m, handBtn)) gRampHand = !gRampHand;
        else if (CheckCollisionPointRec(m, addBtn)) RampToggleAtPlayhead(clip);
        else if (clip->speedRampCount >= 2 && CheckCollisionPointRec(m, resetBtn)) { RampCommit(clip, true); gRampSel = -1; }
        else if (inGraph && gRampHand) { gRampPan = true; gRampPanButton = MOUSE_BUTTON_LEFT; gRampSel = -1; }
        else if (inGraph) {
            int hit = -1; float best = 15.f;
            for (int i = 0; i < gRampN; i++) {
                float dx = RampXOf(pl, gRampPts[i][0]) - m.x, dy = RampYOf(pl, gRampPts[i][1]) - m.y;
                float d = sqrtf(dx * dx + dy * dy);
                if (d <= best) { best = d; hit = i; }
            }
            if (hit >= 0) {
                gRampSel = hit; gRampDrag = hit; gRampDragMoved = false;
                gRampPointPx = (Vector2){RampXOf(pl, gRampPts[hit][0]), RampYOf(pl, gRampPts[hit][1])};
            }
            else {
                static double lastGraphClick = -10.0; static Vector2 lastGraphPos;
                double now = GetTime();
                float u = Clampf(RampUAtX(pl, m.x), 0.f, 1.f);
                bool dbl = now - lastGraphClick < .35 && fabsf(m.x - lastGraphPos.x) < 6.f && fabsf(m.y - lastGraphPos.y) < 6.f;
                if (dbl) {
                    float fps = fmaxf(1.f, (float)gPreviewFps);
                    float tf = floorf((clip->start + u * dur) * fps + .5f) / fps;       /* snap to a frame */
                    float uf = (tf - clip->start) / dur;
                    bool taken = false;
                    for (int i = 0; i < gRampN; i++) if (fabsf(gRampPts[i][0] - uf) < .25f / fps / dur) taken = true;
                    if (!taken) RampAddPointAt(clip, uf);
                    lastGraphClick = -10.0;
                } else { lastGraphClick = now; lastGraphPos = m; }
                gRampSel = -1; gRampScrub = true;
            }
        }
    }

    if (inGraph && IsMouseButtonPressed(MOUSE_BUTTON_MIDDLE)) { gRampPan = true; gRampPanButton = MOUSE_BUTTON_MIDDLE; }
    if (gRampPan) {
        gHand = true;
        if (IsMouseButtonDown(gRampPanButton)) {
            gRampView -= (m.x - gRampLastM.x) / (gRampZoom * pl.width);
            RampClampView();
        } else gRampPan = false;
    }

    if (gRampZoomDrag) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            Rectangle zt = RampBox("RampZoomTrack");
            float t = Clampf((m.x - zt.x) / fmaxf(1.f, zt.width), 0.f, 1.f);
            float anchor = (phU >= gRampView && phU <= gRampView + 1.f / gRampZoom) ? phU : gRampView + .5f / gRampZoom;
            RampSetZoom(expf(t * logf(gRampMaxZoom)), anchor);
        } else gRampZoomDrag = false;
    }

    if (gRampDrag >= 0) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            int i = gRampDrag;
            /* Hold Shift for fine control: the point moves at 1/8 of the mouse speed. */
            float k = gShiftDown ? .125f : 1.f;
            gRampPointPx.x += (m.x - gRampLastM.x) * k;
            gRampPointPx.y += (m.y - gRampLastM.y) * k;
            gRampPointPx.y = Clampf(gRampPointPx.y, RampYOf(pl, RAMP_MAX_SPEED), RampYOf(pl, RAMP_MIN_SPEED));
            float s = RampSpeedAtY(pl, gRampPointPx.y);
            if (!gShiftDown && fabsf(RampYOf(pl, s) - RampYOf(pl, 1.f)) < 6.f) s = 1.f;     /* magnet to 1x */
            float t = gRampPts[i][0];
            if (i > 0 && i < gRampN - 1) {
                float minGap = .5f / fmaxf(1.f, (float)gPreviewFps) / dur;               /* half a frame */
                t = Clampf(RampUAtX(pl, gRampPointPx.x), gRampPts[i - 1][0] + minGap, gRampPts[i + 1][0] - minGap);
            }
            if (fabsf(s - gRampPts[i][1]) > 1e-4f || fabsf(t - gRampPts[i][0]) > 1e-5f) gRampDragMoved = true;
            gRampPts[i][0] = t; gRampPts[i][1] = s;
        } else {
            if (gRampDragMoved) RampCommit(clip, false);
            gRampDrag = -1; gRampDragMoved = false;
        }
    }

    /* scrubbing the ramp moves the real timeline playhead, frame-exact */
    if (gRampScrub) {
        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
            float u = Clampf(RampUAtX(pl, m.x), 0.f, 1.f);
            float fps = fmaxf(1.f, (float)gPreviewFps);
            float t = floorf((clip->start + u * dur) * fps + .5f) / fps;
            gPlayhead = Clampf(t, 0.f, TimelineDuration());
        } else gRampScrub = false;
    }
    gRampLastM = m;
}

static void SpeedRampPanel(void) {
    /* Temporarily disabled: speed-ramp editing is not reliable enough to expose yet.
       Keep the implementation below for a later pass, but hide the panel and clear
       any in-progress interaction so a future re-enable starts from a clean state. */
    gRampOpen = false;
    gRampSlide = 0.f;
    gRampScrub = gRampZoomDrag = gRampPan = false;
    gRampDrag = -1;
    return;

    gRampSlide = Anim(CLAY_ID("RampSlideAnim").id, gRampOpen ? 1.f : 0.f, 14.f);
    if (!gRampOpen && gRampSlide < .004f) gRampSlide = 0.f;
    SpeedRampLogic();
    if (gRampSlide <= 0.f) return;
    float full = RampPanelFullWidth();
    float w = full * gRampSlide;
    CLAY_AUTO_ID({.layout = {.sizing = {.width = CLAY_SIZING_FIXED(10.f * gRampSlide), .height = FIX(1)}}}) {}
    CLAY(CLAY_ID("RampPanel"), {.layout = {COLM, .sizing = {CLAY_SIZING_FIXED(w - 10.f * gRampSlide), CLAY_SIZING_FIXED(gTimeH)},
                                           .padding = {14, 14, 10, 12}},
                                PANEL, .clip = {.horizontal = true, .vertical = true}}) {
        /* inner column keeps its full width while sliding, so it is revealed rather than squeezed */
        CLAY(CLAY_ID("RampInner"), {.layout = {COLM, .sizing = {CLAY_SIZING_FIXED(full - 38.f), GROW}, .childGap = 8}}) {
            CLAY_AUTO_ID({.layout = {.sizing = {GROW, FIX(32)}, .childGap = 8, .childAlignment = AL_Y}}) {
                Tx("Speed ramp", 19, C_TEXT, 1);
                HSPACE
                if (IconBtn(CLAY_ID("RampClose"), I_CLOSE, 28, 13, C_ICON, false, 8)) gRampOpen = false;
            }
            CLAY(CLAY_ID("RampGraph"), {.layout = {.sizing = {GROW, GROW}}}) {}
            CLAY_AUTO_ID({.layout = {.sizing = {GROW, FIX(36)}, .childGap = 10, .childAlignment = AL_Y}}) {
                CLAY(CLAY_ID("RampZoomOut"), {.layout = {.sizing = {FIX(22), FIX(22)}}}) {}
                CLAY(CLAY_ID("RampZoomTrack"), {.layout = {.sizing = {FIX(150), FIX(22)}}}) {}
                CLAY(CLAY_ID("RampZoomIn"), {.layout = {.sizing = {FIX(22), FIX(22)}}}) {}
                HSPACE
                CLAY(CLAY_ID("RampHand"), {.layout = {.sizing = {FIX(36), FIX(32)}}}) {}
                CLAY(CLAY_ID("RampReset"), {.layout = {.sizing = {FIX(34), FIX(32)}}}) {}
                CLAY(CLAY_ID("RampAdd"), {.layout = {.sizing = {FIX(36), FIX(32)}}}) {}
            }
        }
    }
}

static Rectangle RampIntersect(Rectangle a, Rectangle b) {
    float x0 = fmaxf(a.x, b.x), y0 = fmaxf(a.y, b.y);
    float x1 = fminf(a.x + a.width, b.x + b.width), y1 = fminf(a.y + a.height, b.y + b.height);
    return (Rectangle){x0, y0, fmaxf(0.f, x1 - x0), fmaxf(0.f, y1 - y0)};
}

static void DrawRampDashedH(float x0, float x1, float y, Color c) {
    for (float x = x0; x < x1; x += 10.f) DrawLineEx((Vector2){x, y}, (Vector2){fminf(x + 5.f, x1), y}, 1.f, c);
}

static void DrawSpeedRamp(void) {
    /* Keep the editor implementation intact while its UI is disabled. */
    return;

    if (gRampSlide < .01f) return;
    Rectangle panel = RampBox("RampPanel");
    if (panel.width < 8.f) return;
    TimelineClipUi *clip = RampClip();
    Rectangle g = RampBox("RampGraph");
    bool shown = gRampSlide > .98f;
    Vector2 m = GetMousePosition();
    const Color white = {255, 255, 255, 255};
    const Color dim = {140, 144, 154, 255};
    const Color accent = {122, 170, 255, 255};

    Rectangle gv = RampIntersect(g, panel);
    if (g.width > 20.f && gv.width > 1.f && gv.height > 1.f) {
        BeginScissorMode((int)gv.x, (int)gv.y, (int)gv.width, (int)gv.height);
        FillRR(g, 12.f, (Color){17, 18, 22, 255});
        Rectangle pl = RampPlot(g);
        if (!clip) {
            const char *msg = "Select a video clip in the timeline";
            TxtAt(0, msg, g.x + (g.width - TxtW(0, msg, 14.f)) * .5f, g.y + g.height * .5f - 8.f, 14.f, dim);
        } else {
            /* the selected clip, behind the curve */
            if (clip->mediaIndex >= 0 && clip->mediaIndex < gImportedCount && gImported[clip->mediaIndex].thumbnail.id) {
                Texture2D th = gImported[clip->mediaIndex].thumbnail;
                float tileH = g.height, tileW = tileH * (float)th.width / fmaxf(1.f, (float)th.height);
                float tileU = tileW / (pl.width * gRampZoom);
                int first = (int)floorf(gRampView / tileU), last = (int)ceilf((gRampView + 1.f / gRampZoom) / tileU);
                if (last - first > 160) last = first + 160;
                for (int i = first; i <= last; i++) {
                    Rectangle dst = {RampXOf(pl, (float)i * tileU), g.y, tileW, tileH};
                    DrawTexturePro(th, (Rectangle){0, 0, (float)th.width, (float)th.height}, dst, (Vector2){0, 0}, 0.f,
                                   (Color){255, 255, 255, 64});
                }
            }
            DrawRectangleRec(g, (Color){12, 13, 17, 120});
            /* grid + labels */
            float y10 = RampYOf(pl, 10.f), y1 = RampYOf(pl, 1.f), y01 = RampYOf(pl, .1f);
            DrawRampDashedH(g.x, g.x + g.width, RampYOf(pl, 3.1623f), (Color){255, 255, 255, 34});
            DrawRampDashedH(g.x, g.x + g.width, RampYOf(pl, .31623f), (Color){255, 255, 255, 34});
            DrawLineEx((Vector2){g.x, y1}, (Vector2){g.x + g.width, y1}, 1.f, (Color){255, 255, 255, 70});
            TxtAt(0, "10x", g.x + 6.f, y10 - 18.f, 12.f, dim);
            TxtAt(0, "1x", g.x + 6.f, y1 - 18.f, 12.f, dim);
            TxtAt(0, "0.1x", g.x + 6.f, y01 + 3.f, 12.f, dim);
            /* time ruler along the bottom: step chosen so labels stay ~80px apart */
            {
                float fps = fmaxf(1.f, (float)gPreviewFps);
                float secPerPx = clip->duration / (pl.width * gRampZoom);
                static const float steps[] = {0.f, .1f, .2f, .5f, 1.f, 2.f, 5.f, 10.f, 30.f, 60.f, 120.f, 300.f, 600.f};
                float step = 600.f;
                for (int si = 0; si < 13; si++) {
                    float cand = si == 0 ? 1.f / fps : steps[si];
                    if (cand / secPerPx >= 80.f) { step = cand; break; }
                }
                float t0 = RampUAtX(pl, g.x) * clip->duration, t1 = RampUAtX(pl, g.x + g.width) * clip->duration;
                int n0 = (int)floorf(t0 / step), n1 = (int)ceilf(t1 / step);
                if (n1 - n0 > 400) n1 = n0 + 400;
                for (int n = n0; n <= n1; n++) {
                    float tt = (float)n * step;
                    if (tt < -1e-4f || tt > clip->duration + 1e-4f) continue;
                    float x = RampXOf(pl, tt / clip->duration);
                    DrawLineEx((Vector2){x, g.y + g.height - 16.f}, (Vector2){x, g.y + g.height}, 1.f, (Color){255, 255, 255, 60});
                    char tl[24];
                    float shown = tt;
                    if (step >= 60.f) snprintf(tl, sizeof(tl), "%d:%02d", (int)(shown / 60.f), (int)fmodf(shown, 60.f));
                    else if (step >= 1.f) snprintf(tl, sizeof(tl), "%.0fs", shown);
                    else if (step > 1.f / fps + 1e-4f) snprintf(tl, sizeof(tl), "%.1fs", shown);
                    else snprintf(tl, sizeof(tl), "%.2fs", shown);
                    TxtAt(0, tl, x + 3.f, g.y + g.height - 17.f, 11.f, (Color){255, 255, 255, 105});
                }
            }
            /* curve */
            float prevX = 0.f, prevY = 0.f; bool havePrev = false;
            for (float x = pl.x; x <= pl.x + pl.width + .5f; x += 2.f) {
                float u = RampUAtX(pl, x);
                float y = RampYOf(pl, RampRate(gRampPts, gRampN, u));
                DrawRectangle((int)x, (int)y, 2, (int)fmaxf(0.f, y01 - y), (Color){122, 170, 255, 20});
                if (havePrev) DrawLineEx((Vector2){prevX, prevY}, (Vector2){x, y}, 2.4f, accent);
                prevX = x; prevY = y; havePrev = true;
            }
            /* points */
            for (int i = 0; i < gRampN; i++) {
                float px = RampXOf(pl, gRampPts[i][0]);
                if (px < g.x - 10.f || px > g.x + g.width + 10.f) continue;
                Vector2 c = {px, RampYOf(pl, gRampPts[i][1])};
                bool sel = i == gRampSel;
                DrawCircleV(c, 8.5f, (Color){8, 9, 11, 255});
                DrawCircleV(c, 7.f, sel ? accent : white);
                DrawCircleV(c, 4.2f, sel ? (Color){20, 36, 70, 255} : (Color){14, 15, 18, 255});
            }
            if (gRampSel >= 0 && gRampSel < gRampN) {
                char pt[40];
                snprintf(pt, sizeof(pt), "%.2fx", gRampPts[gRampSel][1]);
                float px = RampXOf(pl, gRampPts[gRampSel][0]), py = RampYOf(pl, gRampPts[gRampSel][1]);
                float tw = TxtW(0, pt, 12.f);
                TxtAt(0, pt, Clampf(px - tw * .5f, g.x + 4.f, g.x + g.width - tw - 4.f), py + 12.f, 12.f, white);
            }
            /* the ramp playhead mirrors the timeline playhead exactly */
            float phU = RampPlayheadU(clip);
            if (phU >= gRampView - 1e-4f && phU <= gRampView + 1.f / gRampZoom + 1e-4f && phU >= 0.f && phU <= 1.f) {
                float x = RampXOf(pl, phU);
                DrawLineEx((Vector2){x, g.y + 4.f}, (Vector2){x, g.y + g.height - 4.f}, 2.f, white);
                DrawCircleV((Vector2){x, g.y + 6.f}, 4.f, white);
                char label[32];
                snprintf(label, sizeof(label), "Speed %.1fx", RampRate(gRampPts, gRampN, phU));
                float lw = TxtW(0, label, 13.f);
                float lx = x + 10.f + lw > g.x + g.width - 6.f ? x - 10.f - lw : x + 10.f;
                TxtAt(0, label, lx, g.y + 8.f, 13.f, white);
            }
            char name[40];
            snprintf(name, sizeof(name), "%.30s", clip->label);
            TxtAt(0, name, g.x + 10.f, g.y + g.height - 22.f, 12.f, (Color){255, 255, 255, 110});
        }
        EndScissorMode();
        StrokeRR(g, 12.f, 1.f, (Color){42, 44, 51, 255});
    }

    if (!shown || panel.width < 80.f) return;
    BeginScissorMode((int)panel.x, (int)panel.y, (int)panel.width, (int)panel.height);
    /* zoom control under the ramp */
    Rectangle zo = RampBox("RampZoomOut"), zi = RampBox("RampZoomIn"), zt = RampBox("RampZoomTrack");
    DrawIcon(I_ZOOM_OUT, (Rectangle){zo.x + 2.f, zo.y + 2.f, 18.f, 18.f}, CheckCollisionPointRec(m, zo) ? white : dim, 0.f);
    DrawIcon(I_ZOOM_IN, (Rectangle){zi.x + 2.f, zi.y + 2.f, 18.f, 18.f}, CheckCollisionPointRec(m, zi) ? white : dim, 0.f);
    float zy = zt.y + zt.height * .5f;
    float zf = Clampf(logf(gRampZoom) / logf(fmaxf(2.f, gRampMaxZoom)), 0.f, 1.f);
    DrawLineEx((Vector2){zt.x, zy}, (Vector2){zt.x + zt.width, zy}, 3.f, (Color){58, 60, 68, 255});
    DrawLineEx((Vector2){zt.x, zy}, (Vector2){zt.x + zt.width * zf, zy}, 3.f, (Color){170, 174, 184, 255});
    DrawCircleV((Vector2){zt.x + zt.width * zf, zy}, 6.5f, (Color){226, 228, 234, 255});
    if (CheckCollisionPointRec(m, zt) || gRampZoomDrag) gHand = true;
    /* hand tool: drag the graph around while zoomed in (middle mouse works too) */
    Rectangle hb = RampBox("RampHand");
    bool overHand = CheckCollisionPointRec(m, hb);
    if (overHand) gHand = true;
    if (gRampHand) FillRR(hb, 9.f, (Color){46, 52, 70, 255});
    else if (overHand) FillRR(hb, 9.f, (Color){34, 36, 43, 255});
    DrawIcon(I_HAND, (Rectangle){hb.x + (hb.width - 18.f) * .5f, hb.y + (hb.height - 18.f) * .5f, 18.f, 18.f},
             gRampHand ? accent : (overHand ? white : dim), 0.f);
    if (gRampHand && CheckCollisionPointRec(m, g)) gHand = true;
    /* reset: icon only, shown while a ramp exists */
    if (clip && clip->speedRampCount >= 2) {
        Rectangle rb = RampBox("RampReset");
        bool over = CheckCollisionPointRec(m, rb);
        if (over) gHand = true;
        if (over) FillRR(rb, 9.f, (Color){34, 36, 43, 255});
        DrawIcon(I_RESET, (Rectangle){rb.x + (rb.width - 16.f) * .5f, rb.y + (rb.height - 16.f) * .5f, 16.f, 16.f},
                 over ? white : dim, 0.f);
    }
    /* + / - : no border, thin precise glyph; becomes a minus while the playhead sits on a point */
    Rectangle ab = RampBox("RampAdd");
    bool onPoint = clip && RampPointAtPlayhead(clip) >= 0;
    bool removable = onPoint && RampPointAtPlayhead(clip) > 0 && RampPointAtPlayhead(clip) < gRampN - 1;
    bool usable = clip && RampPlayheadU(clip) >= 0.f && RampPlayheadU(clip) <= 1.f && (!onPoint || removable);
    bool overAdd = usable && CheckCollisionPointRec(m, ab);
    if (overAdd) { gHand = true; FillRR(ab, 9.f, (Color){34, 36, 43, 255}); }
    Color glyph = usable ? (overAdd ? white : (Color){214, 217, 224, 255}) : (Color){80, 83, 92, 255};
    Vector2 ac = {roundf(ab.x + ab.width * .5f), roundf(ab.y + ab.height * .5f)};
    DrawLineEx((Vector2){ac.x - 6.f, ac.y}, (Vector2){ac.x + 6.f, ac.y}, 1.6f, glyph);
    if (!onPoint) DrawLineEx((Vector2){ac.x, ac.y - 6.f}, (Vector2){ac.x, ac.y + 6.f}, 1.6f, glyph);
    EndScissorMode();
}
