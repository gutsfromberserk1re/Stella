/* Pluto frontend core: shared state, palette, animation and UI helpers. */
/* ------------------------------------------------------------------ */
/* palette                                                             */
/* ------------------------------------------------------------------ */
#define RGB(r,g,b)     ((Clay_Color){(r), (g), (b), 255})
#define RGBA(r,g,b,a)  ((Clay_Color){(r), (g), (b), (a)})
#define C_BG        RGB(7,7,8)
#define C_PANEL     RGB(23,24,28)
#define C_PBORDER   RGB(36,38,43)
#define C_CARD      RGB(30,31,36)
#define C_CARDB     RGB(42,44,50)
#define C_FIELD     RGB(38,39,45)
#define C_SEG       RGB(16,17,20)
#define C_SEL       RGB(46,48,55)
#define C_TEXT      RGB(237,237,240)
#define C_DIM       RGB(190,194,202)
#define C_MUTED     RGB(138,142,152)
#define C_ACCENT    RGB(64,120,255)
#define C_ROW       RGB(19,20,24)
/* right-panel palette (sampled from the reference) */
#define C_ICON      RGB(140,142,150)   /* right-panel icons + secondary labels */
#define C_PGRAD     RGB(27,28,31)      /* sentinel: drawn as a vertical gradient 28,29,32 -> 21,22,24 */
#define C_RCARD     RGB(24,25,28)
#define C_RCARDB    RGB(38,39,41)
#define C_RFIELD    RGB(33,34,38)
#define C_VALBOX    RGB(33,34,38)
#define RPANEL_R(r) .backgroundColor = C_PGRAD, .cornerRadius = CLAY_CORNER_RADIUS(r), \
                    .border = {.color = RGB(40,41,45), .width = CLAY_BORDER_OUTSIDE(1)}
#define RPANEL      RPANEL_R(22)
#define RCARD       .backgroundColor = C_RCARD, .cornerRadius = CLAY_CORNER_RADIUS(18), \
                    .border = {.color = C_RCARDB, .width = CLAY_BORDER_OUTSIDE(1)}

/* ------------------------------------------------------------------ */
/* small layout shorthands                                             */
/* ------------------------------------------------------------------ */
#define GROW        CLAY_SIZING_GROW(0)
#define FIT         CLAY_SIZING_FIT(0)
#define FIX(n)      CLAY_SIZING_FIXED(((n) >= 8 ? (n) + 2.25f : (n)))
#define COLM        .layoutDirection = CLAY_TOP_TO_BOTTOM
#define AL_C        {.x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER}
#define AL_Y        {.y = CLAY_ALIGN_Y_CENTER}
#define HSPACE      CLAY_AUTO_ID({.layout = {.sizing = {.width = GROW}}}) {}
#define VSPACE      CLAY_AUTO_ID({.layout = {.sizing = {.height = GROW}}}) {}
#define GAPX(n)     CLAY_AUTO_ID({.layout = {.sizing = {.width = FIX(n), .height = FIX(1)}}}) {}
#define GAPY(n)     CLAY_AUTO_ID({.layout = {.sizing = {.width = FIX(1), .height = FIX(n)}}}) {}
#define PANEL       .backgroundColor = C_PGRAD, .cornerRadius = CLAY_CORNER_RADIUS(16), \
                    .border = {.color = RGB(40,41,45), .width = CLAY_BORDER_OUTSIDE(1)}
#define CARD        .backgroundColor = C_CARD, .cornerRadius = CLAY_CORNER_RADIUS(14), \
                    .border = {.color = C_CARDB, .width = CLAY_BORDER_OUTSIDE(1)}

/* ------------------------------------------------------------------ */
/* custom-drawn element kinds                                          */
/* ------------------------------------------------------------------ */
enum {
    I_NONE, I_CROP, I_POS, I_SCALE, I_RESET, I_LINK, I_ROT, I_PLUS, I_CHEV_R, I_CHEV_L,
    I_CHEV_UP, I_CHEV_DN, I_SEARCH, I_LIBRARY, I_UNDO, I_REDO, I_EXPORT, I_NOTE, I_PALETTE,
    I_GRADING, I_SLIDERS, I_SUN, I_DROP, I_MOUNTAIN, I_DISTORT, I_SKIP_B, I_SKIP_F, I_PLAY,
    I_PAUSE, I_LOOP, I_GRID, I_POINTER, I_HAND, I_BLADE, I_TEXT, I_TRASH, I_KF_PREV, I_KF_NEXT,
    I_KF_DIAMOND, I_KF_DIAMOND_MINUS, I_ZOOM_OUT, I_ZOOM_IN, I_MAGNET, I_FILM, I_BOWTIE, I_SPARKLE, I_BLUR, I_PEN,
    I_MINIMIZE, I_MAXIMIZE, I_CLOSE, I_ALIGN_LEFT, I_ALIGN_CENTER, I_ALIGN_RIGHT, I_BOLD, I_ITALIC, I_UNDERLINE,
    I_PLAYHEAD_CUT,
    I_CURVE,
    I_KF_MINUS_NEXT, I_KF_PLUS_NEXT,
    K_APP_LOGO = 99,
    K_THUMB = 100, K_KNOB, K_WHEEL, K_SWITCH, K_SLIDER, K_ROTRULER, K_RULER, K_PREVIEW,
    K_CLIP, K_SCROLLBAR, K_PILL, K_FILTER, K_CHIP, K_GLOW, K_SPLIT, K_ROT_ICON, K_VSLIDER, K_IMPORT, K_TRANSITION, K_BLIP, K_MEDIA_FOLDER, K_TOOL_ICON, K_RAISED, K_TEXT_SWATCH
};

typedef struct { int kind; Clay_Color a, b, c; float v, f; int i; } Cust;
static Cust gCust[4096];
static int  gCustN;
static Cust *NC(int k, Clay_Color a, Clay_Color b, Clay_Color c, float v, float f, int i) {
    Cust *p = &gCust[gCustN++ & 4095];
    p->kind = k; p->a = a; p->b = b; p->c = c; p->v = v; p->f = f; p->i = i;
    return p;
}

/* Clay only tests a hovered element against its NEAREST clipping ancestor. The inspector's content column is
   taller than its visible body, so controls scrolled out of view (e.g. the Video Effects headers) still saw
   the pointer when it sat over the timeline below. While a clip rect is active, every pointer test also
   requires the cursor to be inside it. */
static bool gPointerClipActive;
static Rectangle gPointerClipRect;
/* Implemented in right_panel.h after the Text colour-picker state is declared.
   It prevents controls underneath a floating picker from also receiving hits. */
static bool StellaTextPopupAllowsElement(Clay_ElementId id);
static bool StellaTextPopupPointerOver(Vector2 mouse);
static bool StellaPointerOver(Clay_ElementId id) {
    if (!Clay_PointerOver(id)) return false;
    Vector2 pointer = (GetMousePosition)();
    if ((STELLA_GRAPH_EDITOR_ENABLED && gCurveEditorOpen && CheckCollisionPointRec(pointer,gCurvePopupRect)) ||
        ((gKeyframeInterpolationMenuOpen || gKeyframeInterpolationMenuShieldFrame) &&
         CheckCollisionPointRec(pointer,gKeyframeInterpolationMenuRect))) return false;
    if (!StellaTextPopupAllowsElement(id)) return false;
    if (gPointerClipActive) {
        Vector2 m = GetMousePosition();
        if (!CheckCollisionPointRec(m, gPointerClipRect) && !StellaTextPopupPointerOver(m)) return false;
    }
    return true;
}
#define Clay_PointerOver(id) StellaPointerOver(id)

/* ------------------------------------------------------------------ */
/* globals / state                                                     */
/* ------------------------------------------------------------------ */
static float gFK[11] = {1.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f};   /* UI + title-font metrics */
static float gDpiScale = 1.f;
static float gDt;
static float gWheelDelta;
static bool gCtrlDown, gShiftDown;
static bool  gHand, gCross;
/* Pointer is over a timeline transition control: suppress the clip-edge trim cursor there. */
static bool  gOverTransitionButton;
static int   gLeftTab = 0, gRightTab = 0;
static int   gPreviewRes = 720;
static bool  gPreviewMenuOpen;
static float gPreviewMenuT;
static bool  gPreviewDirty;
static int gPreviewFps = 30;
static bool gPreviewFpsMenuOpen;
static float gPreviewFpsMenuT;
static bool gPreviewNavigating;
/* Playback submits exactly one preview request per selected-FPS frame index.
   This avoids half-frame threshold jitter (especially 24/30 fps on a 60 Hz UI). */
static int64_t gPreviewLastSubmittedFrame = -1;
static float gPreviewDisplayedAt = -1.f;
static bool  gTimelineScrubbing;
static float gPreviewDebounce;
static uint64_t gPreviewTaskId;
/* Small preview request window: finished frames are matched to the exact
   playhead/resolution snapshot that produced them, even when requests finish
   out of order on the preview workers. */
#define STELLA_PREVIEW_REQUESTS 1
typedef struct {
    uint64_t id;
    float at;
    int resolution, fps;
    double startedAt;
    char textPath[1024];
} StellaPreviewRequest;
static StellaPreviewRequest gPreviewRequests[STELLA_PREVIEW_REQUESTS];
static int gPreviewInFlightCount;
/* Legacy mirror of the first protected title path; new code should use
   PlutoPreviewPathInFlight(), which checks every outstanding request. */
static char gPreviewTextPathInFlight[1024];
static float gPreviewRequestAt;
static int gPreviewRequestRes;
static double gPreviewRequestStartedAt;
static double gPreviewTelemetryAt;
/* Phase 1: on-screen preview timing (F3). Values are exponential moving averages in ms. */
static bool   gPerfOverlay;
static double gPerfQueueMs, gPerfSetupMs, gPerfDecodeMs, gPerfBackendMs, gPerfUploadMs, gPerfEndToEndMs;
static double gPerfLastShownAt, gPerfDisplayFps, gPerfFpsWindowAt;
/* Frame interval stats: ring of the last PERF_INTERVAL_RING shown-frame gaps (ms). Gaps longer than
   PERF_GAP_S are pauses/seeks, not frame pacing, so they are dropped instead of averaged in. */
#define PERF_INTERVAL_RING 120
#define PERF_GAP_S 0.5
static float  gPerfIntervals[PERF_INTERVAL_RING];
static int    gPerfIntervalCount, gPerfIntervalHead;
static double gPerfIntervalMedMs, gPerfIntervalP95Ms;
static int    gPerfShownInWindow;
static double gPerfRingDepth;
static double gPerfPath, gPerfFallbackReason; /* path: 1 native GPU, 2 FFmpeg fallback */
static bool gPerfSharedGl; /* last successfully displayed preview used a WGL-shared texture */
static double gPerfTransferMs, gPerfConvertMs, gPerfCompositeMs, gPerfReadbackMs, gPerfPublishMs;
static double gPerfHwDecode; /* 1 when the last shown frame came from a hardware decoder */
static unsigned gPerfShownFrames, gPerfDiscardedFrames;

static int PerfCmpFloat(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return (x > y) - (x < y); }
/* Call once per displayed frame, before updating gPerfLastShownAt. */
static void PerfNoteInterval(double now) {
    if (gPerfLastShownAt > 0.0) {
        double gap = now - gPerfLastShownAt;
        if (gap > PERF_GAP_S) { gPerfIntervalCount = 0; gPerfIntervalHead = 0; } /* pause/seek: start fresh */
        else {
            gPerfIntervals[gPerfIntervalHead] = (float)(gap * 1000.0);
            gPerfIntervalHead = (gPerfIntervalHead + 1) % PERF_INTERVAL_RING;
            if (gPerfIntervalCount < PERF_INTERVAL_RING) gPerfIntervalCount++;
        }
    }
    if (gPerfIntervalCount > 0) {
        float tmp[PERF_INTERVAL_RING];
        const int n = gPerfIntervalCount; /* valid samples are always indices 0..n-1 */
        memcpy(tmp, gPerfIntervals, (size_t)n * sizeof(float));
        qsort(tmp, (size_t)n, sizeof(float), PerfCmpFloat);
        gPerfIntervalMedMs = tmp[n / 2];
        gPerfIntervalP95Ms = tmp[(n * 95) / 100 < n ? (n * 95) / 100 : n - 1];
    }
}
static Texture2D gPreviewFrame;
static uint8_t *gPreviewPixels;
static size_t gPreviewPixelCapacity;
static Rectangle gPreviewQualityRect;
static Rectangle gPreviewFpsRect;
static float gMediaZoom = 1.f;
static char gMediaHoverName[260];
static Rectangle gMediaHoverRect;
static Rectangle gMediaDropPreview;
static bool gMediaDropPreviewVisible;
/* -1 = newly imported media, >=0 = existing timeline clip ghost. */
static int gMediaDropPreviewClip = -1;
static int gMediaDropPreviewMedia = -1;
static int   gTimelineTool;
static float gTimelineZoom = 1.f, gTimelinePan, gPlayhead;
static bool  gTimelineSnap = true, gTimelinePlaying, gTimelineGrid;
static bool gTimelineInspectorAtPlayheadSync;
static unsigned gTimelineInspectorRefreshSerial;

static float TimelinePixelsPerSecond(void) { return 21.5f * gTimelineZoom; }
static char gTransitionType[16] = "none";
static float gTransitionDuration = 1.f;
static float gTransitionAngle = 0.f;
typedef struct {
    Rectangle rect;
    Rectangle durationRect;
    int clip;
    bool applied;
} TransitionButton;
static TransitionButton gTransitionButtons[64];
static int gTransitionButtonCount;
static int   gTimelineSelected = -1, gMediaDragIndex = -1, gClipDragIndex = -1;
static int   gClipDragTrack;
static bool  gClipDragMoved;
static Vector2 gClipDragPressMouse;
static float gClipDragOrigStart, gTimelinePanMouse, gTimelinePanOrig;
static int   gClipTrimIndex = -1, gClipTrimEdge;
static float gClipTrimOrigStart, gClipTrimOrigEnd, gClipTrimOrigOffset, gClipTrimSourceDuration;
static float gClipTrimMouseX, gClipTrimPixelsPerSecond;
static bool  gTimelinePanning, gTimelineMiddlePanning;
static float gTimelinePanMouseY, gTimelineVerticalPanOrig, gTimelineVerticalScroll, gTimelineVerticalScrollT, gTimelineVerticalMax;
static uint64_t gClipSerial = 1;

/* Native title-card editor. Compact transparent lossless raster layers are
   positioned by the shared WGPU compositor for both preview and final export. */
#define STELLA_TEXT_MAX 512
static char gTextContent[STELLA_TEXT_MAX] = "Your title";
/* Uncommitted editor buffer: content reaches the preview only after Enter. */
static char gTextDraft[STELLA_TEXT_MAX] = {0};
/* Clip that owns the open draft, so a timeline refresh for the SAME clip can't kill typing. */
static char gTextDraftClipId[64] = {0};
static int gTextFontSize = 96;
static int gTextColorIndex = 0; /* legacy palette index, used when loading older title clips */
static const Color gStellaTextColors[8] = {
    {248, 248, 250, 255}, {255, 214, 92, 255}, {74, 210, 238, 255}, {255, 126, 154, 255},
    {255, 154, 78, 255}, {126, 224, 156, 255}, {120, 160, 255, 255}, {234, 234, 242, 255}
};
/* Text / outline / shadow / plate colours. The centre of each wheel is its
   neutral reset colour; wheel puck positions animate independently. */
static const Color gTextAppearanceDefaults[4] = {
    {245, 246, 249, 255}, {12, 13, 16, 230}, {0, 0, 0, 190}, {8, 9, 12, 178}
};
static Color gTextAppearance[4] = {
    {245, 246, 249, 255}, {12, 13, 16, 230}, {0, 0, 0, 190}, {8, 9, 12, 178}
};
static Vector2 gTextWheelPuck[4], gTextWheelPuckT[4];
static bool gTextWheelDrag[4];
static int gDragTextWheel = -1;
static int gTextAlign = 1; /* 0 left, 1 center, 2 right */
static bool gTextBold = true;
static bool gTextItalic;
static bool gTextUnderline;
static int gTextFontFamily; /* 0 System, 1 Arial, 2 Georgia, 3 Monospace */
static char gTextFontName[96] = "System";
static char gTextFontPath[1024];
static bool gTextFontMenuOpen;
static Rectangle gTextFontPickerRect, gTextFontMenuRect;
static float gTextFontMenuScroll;
static bool gTextIsSubtitle;
static bool gSubtitleCardOpen;
/* Whisper transcription popup state. Balanced (index 1) is the default. */
static bool gSubtitleTranscribePopupOpen;
static bool gSubtitleSourceValid;
static int gSubtitleSelectedTier = 1;
static uint64_t gSubtitleTranscriptionRequestId;
static int gSubtitleTranscriptionState; /* 0 idle, 1 running, 2 complete, 3 cancelled, 4 error */
static float gSubtitleTranscriptionProgress;
static char gSubtitleTranscriptionDetail[256];
static char gSubtitleTranscriptionJson[2 * 1024 * 1024];
static char gSubtitleSourceClipId[64];
static char gSubtitleSourcePath[1024];
static char gSubtitleSourceLabel[260];
static float gSubtitleSourceStart, gSubtitleSourceDuration, gSubtitleSourceOffset, gSubtitleSourceSpeed;
static double gSubtitlePopupOpenedAt;
/* Export drawer state is shared by core input capture, backend bridge, and UI. */
static bool gExportPanelOpen;
static float gExportWheelDelta;            /* raw wheel, for the export drawer only */
static double gExportPanelOpenedAt;
/* Export progress: written by the backend bridge, drawn by the export drawer. */
enum { EXPORT_IDLE, EXPORT_PREPARING, EXPORT_RUNNING, EXPORT_DONE, EXPORT_FAILED };
static int gExportState;
static uint64_t gExportRequestId;
static float gExportProgress;              /* 0..1, reported by the backend */
static float gExportRing;                  /* smoothed value on screen */
static float gExportStateTime;
static char gExportError[192];

static void ExportSetState(int state) {
    gExportState = state;
    gExportStateTime = 0.f;
}
static inline void ExportProgressReport(float progress) {
    if (gExportState != EXPORT_RUNNING) {
        ExportSetState(EXPORT_RUNNING);
        gExportRing = 0.f;
    }
    gExportProgress = progress < 0.f ? 0.f : progress > 1.f ? 1.f : progress;
}
static inline void ExportProgressFinish(bool ok, const char *error) {
    ExportSetState(ok ? EXPORT_DONE : EXPORT_FAILED);
    if (ok) gExportProgress = 1.f;
    snprintf(gExportError, sizeof(gExportError), "%.191s", !ok && error ? error : "");
}
typedef struct {
    bool installed;
    bool downloading;
    float progress;
    uint64_t requestId;
    int state; /* 0 idle, 1 queued/downloading, 2 verifying, 3 complete, 4 cancelled, 5 error */
    char detail[128];
} StellaWhisperModelUi;
static StellaWhisperModelUi gWhisperModels[3];
static char gTextSubtitleSourceId[64];
static double gTextCaretT;
static double gTextFocusStartedAt;
static bool gTextOutline;
static bool gTextShadow = true;
static float gTextOutlineW = 2.f, gTextShadowBlur = 0.f, gTextShadowOff = 4.f;   /* px at 1080p raster */
static bool gTextBackground;
static Texture2D gFilterPreviewTex;       /* selected media thumbnail for hover filter previews */
static bool gTextInputFocused;
static bool gTextColorHexFocused;
static bool gTextTitleSelected;
static float gTextPosX = 0.5f, gTextPosY = 0.78f;
/* Text tools create a normalized rectangle on the preview. Text is rendered
   into this rectangle only, just like a conventional text-frame tool. */
static float gTextBoxW = 0.76f, gTextBoxH = 0.28f;
static bool gTextAutoFit = true;
static bool gTextBoxDragging;
static Vector2 gTextBoxDragStart;
static Rectangle gTextBoxDragRect;
/* A selected title can be repositioned directly in the preview with the Select tool. */
static bool gTextBoxMoving;
static Vector2 gTextBoxMoveOffset;
static bool gTextBoxMoveChanged;
/* Smart-guide lines shown while a text box is dragged (screen-space; <0 = none). */
static float gTextSnapGuideX = -1.f, gTextSnapGuideY = -1.f;
static Rectangle gTextBoxScreenRect;
static bool gTextBoxScreenRectValid;

/* Switching away from the Text tool must cancel any stale box gesture. This
   prevents selection handles from lingering over a placed title after T is
   deselected (for example, after a drag was interrupted by a tool switch). */
static void StellaSetTimelineTool(int tool) {
    if (gTimelineTool == tool) return;
    gTimelineTool = tool;
    if (tool != 3) {
        gTextBoxDragging = false;
        gTextBoxMoving = false;
        gTextBoxMoveChanged = false;
        gTextBoxScreenRectValid = false;
        gTextInputFocused = false;
        gTextFocusStartedAt = 0.0;
    }
}

static bool gTextAutoUpdatePending;
static double gTextAutoUpdateChangedAt, gTextAutoUpdateCommitAt, gTextAutoUpdateLastFlushAt;
static char gTextAutoUpdateClipId[64];
static uint64_t gTextAutoObservedSignature;
static char gTextAutoObservedClipId[64];
static bool gTextAutoObserverInitialized;
static char gTextOutputPath[1024];
static bool gTextHasCroppedAsset;
static uint64_t gTextRenderedSignature;
static float gTextDuration = 5.f;
static void PlutoTextCreateBox(float x, float y, float width, float height);
static void PlutoTextBeginDraft(void);
static void PlutoTextCancelDraft(void);
static void PlutoTextCommitDraft(void);
static bool PlutoTextApply(bool forceNew, bool liveUpdate);
static void PlutoTextAutoUpdateFlush(void);
static void PlutoTextAutoUpdateObserve(void);
static void PlutoTextAutoUpdateAcknowledge(void);
static uint64_t PlutoTextRasterSignature(void);
static void PlutoTimelineEndPropertyEdit(void);
static void PlutoDrawTextCaret(void);
static int   gWindowAction; /* 0 none, 1 minimize, 2 maximize/restore, 3 close */
static bool  gWantQuit;
#ifdef _WIN32
static WNDPROC gPreviousWndProc;
#endif

/* right panel state */
static int   gOpenAcc = 0;                            /* single-open accordion, -1 none */
static bool  gLink[4] = {false, true, false, false};  /* position, scale, crop, distort */
static int   gOpenTool = -1;                          /* -1 none, 0 crop tools, 1 distort */
static float gScroll, gScrollT;                       /* inspector scroll (pixels down)   */
static bool  gFollow;                                 /* keep pinned to bottom while expanding */
static float gInspViewH;
static float gTabT = 1.f;                             /* tab-switch transition 0..1 */
static float gTabE = 1.f;                             /* eased */
static Rectangle gFadeR; static float gFadeA;         /* fade overlay while switching */
static bool  gSB; static Rectangle gSBR;              /* inspector scrollbar thumb */

/* left panel state */
static float gAudS, gAudT;                            /* audio panel scroll */
static bool  gSwOn[2];                                /* fade in / fade out */
static float gKnob[4] = {.5f, .5f, .5f, .5f};        /* volume, pan, bass, treble (0..1, .5 = default) */
static float gKnobSent[4] = {.5f, .5f, .5f, .5f};
#define STELLA_AUDIO_VOLUME_MAX 1000.f

/* The volume knob has a useful unity detent at its midpoint while still
   exposing the full 0-1000% range. A squared curve gives fine control below
   unity and usable resolution for boosted gain above it. */
static float StellaAudioVolumeFromKnob(float normalized) {
    float n = normalized < 0.f ? 0.f : normalized > 1.f ? 1.f : normalized;
    if (n <= .5f) {
        float t = n * 2.f;
        return 100.f * t * t;
    }
    float t = (n - .5f) * 2.f;
    return 100.f + 900.f * t * t;
}
static float StellaAudioKnobFromVolume(float volume) {
    float v = volume < 0.f ? 0.f : volume > STELLA_AUDIO_VOLUME_MAX ? STELLA_AUDIO_VOLUME_MAX : volume;
    if (v <= 100.f) return .5f * sqrtf(v / 100.f);
    return .5f + .5f * sqrtf((v - 100.f) / 900.f);
}
static float StellaTransitionMaxDuration(float leftDuration, float rightDuration) {
    float maximum = fminf(2.f, fminf(leftDuration * .5f, rightDuration * .5f));
    return fmaxf(0.f, maximum);
}
static float StellaTransitionEffectiveDuration(float requested, float leftDuration, float rightDuration) {
    return fminf(fmaxf(0.f, requested), StellaTransitionMaxDuration(leftDuration, rightDuration));
}
static float gKnobStartV, gKnobStartY;
static float gLTabT = 1.f, gLTabE = 1.f;             /* left tab-switch transition */
static Rectangle gLFadeR; static float gLFadeA;      /* fade overlay while switching Media/Audio */

/* resizable panels (defaults already include the FIX() +2.25 so the look is unchanged) */
#define LEFT_MIN   250.f
#define LEFT_MAX   440.f
#define RIGHT_MIN  388.25f   /* inspector cards are laid out for this width, so it can only grow */
#define RIGHT_MAX  520.f
#define TL_MIN     200.f
#define TL_MAX     560.f
#define CENTER_MIN 400.f     /* preview never gets narrower than this */
#define MAIN_MIN   300.f     /* panels row never gets shorter than this */
static float gLeftW = 288.25f, gRightW = 376.25f, gTimeH = 320.25f;
static int   gSplit;                                  /* 0 none, 1 left, 2 right, 3 timeline */
static float gSplitM, gSplitV;                        /* mouse + size when the drag started */
static int   gResize;                                 /* cursor: 0 normal, 1 horizontal, 2 vertical */

/* values */
static float gNum[4] = {0, 0, 100, 100};              /* X, Y, W, H */
static float gMini[8];                                /* crop/distort numeric fields */
static float gRot, gRotT; static bool gRotDrag;
static bool gRampOpen;           /* speed ramp panel next to the timeline */
static float gSpeed = 1.0f;       /* playback multiplier: 0.25x..10x */
#define NSL 48
static float gSl[NSL], gSlT[NSL]; static bool gSlDrag[NSL]; /* slider 0..1 (0 = opacity, 40/41 = fades) */
static Vector2 gWh[3], gWhT[3]; static bool gWhDrag[3], gWhResetPending[3]; /* wheel puck, unit disk */
static int   gHsl = 0;                                /* selected HSL chip */
static bool  gTransOpen = false;                      /* effects: transitions card (collapsed on launch) */
static int   gFilter = 0;                             /* effects: selected preset */
static float gFilterIntensity = 1.f, gFilterIntensitySent = 1.f;
static bool  gFilterIntensityDrag;
static uint32_t gDragId;                              /* active drag target (slider/ruler) */
static int   gDragWheel = -1;
static uint32_t gEditValueId, gLastValueClickId, gValueDragId;
static float gValueEditStartValue;
static bool gValueEditCommitPending;

/* Project title shown in the top bar. Double-click it to rename. */
static char   gProjectName[128] = "Untitled Project";
static char   gProjectNameDraft[128];
static bool   gProjectNameEditing, gProjectNameSelectAll;
static double gProjectNameCaretT, gProjectNameClickT, gProjectNameBackspaceAt;

/* Prevent editor-wide shortcuts from consuming characters while any text-like
   input or modal text workflow owns the keyboard. */
static bool gMediaFolderRenameActive;
static bool StellaKeyboardInputCaptured(void) {
    return gTextInputFocused || gTextColorHexFocused || gSubtitleTranscribePopupOpen || gExportPanelOpen ||
           gEditValueId != 0 || gProjectNameEditing || gMediaFolderRenameActive;
}
/* Smart limits for the text anchor (0..1 across the frame, before the clip Transform offset).
   The preview draws the box centre at gTextPos + Transform/1920|1080, so the on-screen centre may
   travel from "box fully off the left/top edge" to "box fully off the right/bottom edge" and no
   further. Positions beyond that are invisible work for the compositor, so they are refused. */
static void PlutoTextPosLimits(float lim[4]) {
    float sx = fmaxf(.01f, fminf(10.f, gNum[2] / 100.f));
    float sy = fmaxf(.01f, fminf(10.f, gNum[3] / 100.f));
    float hw = .5f * gTextBoxW * sx, hh = .5f * gTextBoxH * sy;
    float ox = gNum[0] / 1920.f, oy = gNum[1] / 1080.f;
    lim[0] = -hw - ox; lim[1] = 1.f + hw - ox;
    lim[2] = -hh - oy; lim[3] = 1.f + hh - oy;
}
/* Clip Transform position limit: one full frame in each direction = completely off screen. */
static float PlutoTransformPosLimit(int axis) { return axis == 0 ? 1920.f : 1080.f; }
static char gEditValueText[32];
static int gEditValueLen;
static double gLastValueClickTime;
static bool gValueDragging;
static float gValueDragX, gValueDragStart;
static bool gScrubCursor;

#define MAX_IMPORTED_MEDIA 64
/* Audio peak pyramid: level 0 holds one peak byte per bucket (PEAKS_PER_SEC from the backend);
   each higher level is the max of two buckets below it, so any zoom level reads O(1) per column. */
#define WAVE_MAX_LEVELS 24
typedef struct {
    unsigned char *level[WAVE_MAX_LEVELS];
    int count[WAVE_MAX_LEVELS];
    int levels;
    float perSec;
} WavePeaks;
typedef struct {
    char path[1024], name[260], kind[16];
    char waveformPath[1024], thumbnailPath[1024], audioPath[1024];
    Texture2D waveform, thumbnail;
    WavePeaks peaks;
    float duration;
    bool hasAudio;
    bool isAdjustment;
} ImportedMedia;
static ImportedMedia gImported[MAX_IMPORTED_MEDIA];
static int gImportedCount;
static int gMediaSelected = -1;
/* Recovery restores library metadata asynchronously through the normal media inspector. */
static char gRecoveryMediaPaths[MAX_IMPORTED_MEDIA][1024];
static int gRecoveryMediaFolders[MAX_IMPORTED_MEDIA];
static bool gRecoveryMediaConsumed[MAX_IMPORTED_MEDIA];
static int gRecoveryMediaCount, gRecoveryMediaNext;
static bool gRecoveryImportsActive;
#define MAX_MEDIA_BINS 16
typedef struct { char name[48]; Color accent; int parent; } MediaBin;
static MediaBin gMediaBins[MAX_MEDIA_BINS];
static int gMediaBinCount, gMediaActiveBin = -1;
static int gMediaBinAssignment[MAX_IMPORTED_MEDIA];
static Rectangle gMediaFolderRects[MAX_MEDIA_BINS];
static Rectangle gMediaBackRect;
static bool gMediaBinsInitialized;
static bool gMediaContextOpen, gMediaInsertSubmenuOpen;
static int gMediaContextTarget = -1; /* -1 library background, -2..-17 folder, >=0 media */
static int gMediaFolderRenameIndex = -1;
static char gMediaFolderRenameDraft[48];
static Vector2 gMediaContextPos;
#define STELLA_MASK_MAX_POINTS 256
static Vector2 gPenPoints[STELLA_MASK_MAX_POINTS];
static int gPenPointCount;
static bool gPenPathClosed, gPenMaskEnabled;
static bool gPenMaskOutlineVisible = true;
static char gPenClipId[64];
/* Preview mask gestures: Select drags the whole polygon; Ctrl+Pen drags one node. */
static bool gPenMaskDragWhole, gPenNodeDragActive, gPenDragChanged;
static int gPenNodeDragIndex = -1;
static Vector2 gPenDragLastMouse;

/* Imports that are still being prepared by the backend. Each one is drawn as a
   "ghost" tile at the end of the media grid until the real asset replaces it. */
#define MAX_IMPORT_JOBS 8
typedef struct {
    uint64_t id;                  /* backend request id */
    char name[260], path[1024], stage[48];
    float progress;               /* newest backend value, 0..1 (only ever increases) */
    Texture2D thumbnail;          /* arrives early so the ghost can show a preview */
    float duration;               /* seconds, sent with the first progress event */
    bool hasDuration;
    bool failed;
    double failedAt;
} ImportJob;
static ImportJob gImportJobs[MAX_IMPORT_JOBS];
static int gImportJobCount;

static int PlutoImportJobFind(uint64_t id) {
    for (int i = 0; i < gImportJobCount; i++) if (gImportJobs[i].id == id) return i;
    return -1;
}
static bool PlutoImportJobBusyWithPath(const char *path) {
    for (int i = 0; i < gImportJobCount; i++)
        if (!gImportJobs[i].failed && strcmp(gImportJobs[i].path, path) == 0) return true;
    return false;
}
static void PlutoImportJobRemoveAt(int index) {
    if (index < 0 || index >= gImportJobCount) return;
    if (gImportJobs[index].thumbnail.id) UnloadTexture(gImportJobs[index].thumbnail);
    for (int i = index; i + 1 < gImportJobCount; i++) gImportJobs[i] = gImportJobs[i + 1];
    memset(&gImportJobs[--gImportJobCount], 0, sizeof(ImportJob));
}
static bool PlutoImportJobAdd(uint64_t id, const char *path) {
    if (!id || gImportJobCount >= MAX_IMPORT_JOBS) return false;
    ImportJob *job = &gImportJobs[gImportJobCount++];
    memset(job, 0, sizeof(*job));
    job->id = id;
    snprintf(job->path, sizeof(job->path), "%s", path);
    const char *base = path;
    for (const char *p = path; *p; p++) if (*p == '\\' || *p == '/') base = p + 1;
    snprintf(job->name, sizeof(job->name), "%s", base);
    snprintf(job->stage, sizeof(job->stage), "Starting");
    return true;
}
static char gBackendMessage[256];

#define MAX_TIMELINE_CLIPS 256
#define TIMELINE_MAX_KEYFRAME_PROPERTIES 64
typedef struct {
    char path[128];
    float value;
} TimelineKeyframePropertyUi;
typedef struct {
    float time;
    float value[6]; /* x, y, scaleW, scaleH, rotation, opacity (%) */
    unsigned valueMask;
    float curve[4]; /* cubic-bezier control points; defaults to linear */
    int propertyCount;
    TimelineKeyframePropertyUi properties[TIMELINE_MAX_KEYFRAME_PROPERTIES];
} TimelineKeyframeUi;

/* Keyframes are grouped by inspector tab. Each tab's keyframes get their own
   colour and their own height on the timeline clip. */
enum { KF_TAB_TRANSFORM = 0, KF_TAB_COLORS, KF_TAB_EFFECTS, KF_TAB_TEXT, KF_TAB_COUNT };
static const char *const kKeyframeTabNames[KF_TAB_COUNT] = {"transform", "colors", "effects", "text"};
static unsigned TimelineKeyframeTabMask(const TimelineKeyframeUi *key) {
    unsigned mask = key->valueMask ? 1u << KF_TAB_TRANSFORM : 0u;
    for (int i = 0; i < key->propertyCount; i++) {
        const char *path = key->properties[i].path;
        for (int tab = 0; tab < KF_TAB_COUNT; tab++) {
            size_t n = strlen(kKeyframeTabNames[tab]);
            if (strncmp(path, kKeyframeTabNames[tab], n) == 0 && path[n] == '.') mask |= 1u << tab;
        }
    }
    return mask ? mask : 1u << KF_TAB_TRANSFORM;
}
static float TimelineKeyframeTabOffsetY(int tab) { return ((float)tab - 1.5f) * 10.f; }

enum { KF_X = 1u << 0, KF_Y = 1u << 1, KF_SCALE_W = 1u << 2,
       KF_SCALE_H = 1u << 3, KF_ROTATION = 1u << 4, KF_OPACITY = 1u << 5 };

typedef struct {
    char id[64], label[260], path[1024], audioPath[1024], groupId[64], linkedId[64], detachedFromVideoId[64], unlinkedFromClipId[64], kind[16], subtitleSourceId[64], subtitleText[STELLA_TEXT_MAX];
    char transitionType[16], blendMode[24];
    int track, mediaIndex; /* 0..5 = video V1..V6, 6..11 = audio A1..A6 */
    float start, duration, sourceOffset, sourceDuration, transitionDuration, speed;
    float audioVolume, audioPan, audioFadeInDuration, audioFadeOutDuration;
    float baseTransform[6]; /* position X/Y, scale W/H, rotation, opacity */
    bool hasAudio, audioFadeIn, audioFadeOut, isSubtitle, isTitle, isAdjustment, hasMask;
    TimelineKeyframeUi *keyframes; /* heap array, grown on demand: no keyframe limit */
    int keyframeCount, keyframeCap;
    float speedRamp[32][2]; /* {t, speed} points of props.transform.speedRamp */
    int speedRampCount;
} TimelineClipUi;
static bool gTimelineClipDeclared[MAX_TIMELINE_CLIPS];
static int gKeyframeDragClip = -1, gKeyframeDragIndex = -1;
static float gKeyframeDragTime;
/* The selected marker remains outlined after mouse release. */
static int gSelectedKeyframeClip = -1;
static float gSelectedKeyframeTime = -1.f;
/* Keyframe curve editor popup state. A curve belongs to the selected keyframe
   and controls interpolation from that keyframe to the next one. */
static Rectangle gCurveButtonBounds;
static int gCurvePreset;
static float gCurvePoints[4] = {.3333f, .3333f, .6667f, .6667f};
static float gCurveZoom = 1.f, gCurvePanX, gCurvePanY;
static int gCurvePresetContextIndex = -1;
static Rectangle gCurvePresetContextRect;
static int gCurveCustomScroll;
static int gCurveDragValueField = -1;
static float gCurveDragValueTime = -1.f;
static float gCurveDragMin, gCurveDragMax;
static Vector2 gCurveDragPointerOffset, gCurveDragSmoothedPointer;
static bool gCurveDragPointerReady;
static bool gCurveHandPanning;
static bool gCurvePanMiddle;
static bool gCurveTimelineScrubbing;
static bool gCurveGraphScrubbing;
static bool gCurvePaneResizing;
static float gCurveTimelinePaneWidth;
static float gCurveDockHeight = 250.f;
static Vector2 gCurvePanMouse;
static float gCurvePanStartX, gCurvePanStartY;
static char gCurveBoundClipId[64];
static float gCurveBoundKeyTime = -1.f;
static bool gCurveGraphRangeValid;
static char gCurveGraphRangeClipId[64];
static int gCurveGraphRangeChannel = -1;
static float gCurveGraphRangeMin, gCurveGraphRangeMax;
static bool gKeyframeTogglePressArmed;
static float gKeyframeDragPointerOffsetX;
static float gTimelineRulerOriginX = -1.f;
static void TimelineCurveGraphRangeInvalidate(void);

static TimelineClipUi gTimelineClips[MAX_TIMELINE_CLIPS];
static int gTimelineClipCount;

typedef struct { char clipId[64]; bool visible; } MaskOutlineState;
static MaskOutlineState gMaskOutlineStates[MAX_TIMELINE_CLIPS];
static int gMaskOutlineStateCount;

static bool TimelineMaskOutlineVisible(const char *clipId) {
    if (!clipId || !clipId[0]) return true;
    for (int i = 0; i < gMaskOutlineStateCount; i++)
        if (strcmp(gMaskOutlineStates[i].clipId, clipId) == 0)
            return gMaskOutlineStates[i].visible;
    return true;
}

static void TimelineSetMaskOutlineVisible(const char *clipId, bool visible) {
    if (!clipId || !clipId[0]) return;
    for (int i = 0; i < gMaskOutlineStateCount; i++) {
        if (strcmp(gMaskOutlineStates[i].clipId, clipId) == 0) {
            gMaskOutlineStates[i].visible = visible;
            return;
        }
    }
    if (gMaskOutlineStateCount >= MAX_TIMELINE_CLIPS) return;
    MaskOutlineState *state = &gMaskOutlineStates[gMaskOutlineStateCount++];
    snprintf(state->clipId, sizeof(state->clipId), "%s", clipId);
    state->visible = visible;
}
static float gClipDragSnapshotStart[MAX_TIMELINE_CLIPS];
static int gClipDragSnapshotTrack[MAX_TIMELINE_CLIPS];
static bool gTimelineMultiSelect[MAX_TIMELINE_CLIPS];
static int gTimelineSelectionAnchor = -1;
static bool gTimelineContextOpen;
static bool gTimelineContextConsumedClick;
static int gTimelineContextClip = -1;
static Vector2 gTimelineContextPos;
static Rectangle gTimelineContextRect;
#define TIMELINE_MAX_VIDEO_TRACKS 6
#define TIMELINE_MAX_AUDIO_TRACKS 6
/* Shared track id used by drawing code before timeline.h is included. */
#define TIMELINE_SUBTITLE_TRACK (TIMELINE_MAX_VIDEO_TRACKS + TIMELINE_MAX_AUDIO_TRACKS)
static int gTimelineVideoTracks = 1, gTimelineAudioTracks = 0;
static int gTimelineVideoTrackIds[TIMELINE_MAX_VIDEO_TRACKS] = {0};
static float gTimelineAudioTrackVis[TIMELINE_MAX_AUDIO_TRACKS] = {0};
static bool gTimelineAudioTrackWanted[TIMELINE_MAX_AUDIO_TRACKS] = {0};
static int gTimelinePendingVideoTrack = -1;
static int gTimelinePendingAudioTrack = -1;
static float TimelinePps(void);
static float TimelineDuration(void);

/* A single transport transition resets stale preview direction state. Starting
   from the exact end wraps to zero; starting anywhere else preserves the user's
   chosen playhead position. */
static void PlutoTogglePlayback(void) {
    if (!gTimelinePlaying) {
        const float frame = 1.f / (float)fmaxf(1, gPreviewFps);
        if (gPlayhead >= TimelineDuration() - frame * 0.5f) gPlayhead = 0.f;
        gPreviewDisplayedAt = -1.f;
        gPreviewDirty = true;
        gPreviewDebounce = 0.f;
    } else {
        /* A frame request may have been submitted at the previous output-frame
           boundary. Force one exact still preview at the pause position after
           that in-flight request retires. */
        gPreviewDirty = true;
        gPreviewDebounce = 0.f;
    }
    gTimelinePlaying = !gTimelinePlaying;
}

/* rotation ruler geometry (inside the 322px wide ruler box) */
#define RULER_L 22.f
#define RULER_R 22.5f

/* playhead is drawn after everything else so rows never cover it */
static bool gPH; static Vector2 gPHPos; static float gPHLen;

/* formatted text lives in a ring so Clay can read it until render */
static char gFb[160][40]; static int gFbN;
static const char *Fmt(const char *f, ...) {
    char *b = gFb[gFbN++ % 160];
    va_list ap; va_start(ap, f); vsnprintf(b, 40, f, ap); va_end(ap);
    return b;
}

/* ------------------------------------------------------------------ */
/* crisp font cache: one atlas per (font, exact pixel size)            */
/* ------------------------------------------------------------------ */
static char gFontPath[11][260];
static bool gFontOK[11];
#define STELLA_FONT_CODEPOINT_CAPACITY 1024
static int  gFcps[STELLA_FONT_CODEPOINT_CAPACITY], gFcpN;
typedef struct { int slot, px; bool custom; char path[1024]; Font f; } FontEnt;
static FontEnt gFC[512];
static int gFCN;

/* Add Unicode scalars from the active title to raylib's glyph set. The old
   100-entry atlas contained ASCII only, so non-Latin text could silently
   rasterize as empty glyphs. */
static bool StellaFontAddCodepoint(int codepoint) {
    if (codepoint < 32 || codepoint > 0x10ffff) return false;
    for (int i = 0; i < gFcpN; i++) if (gFcps[i] == codepoint) return false;
    if (gFcpN >= STELLA_FONT_CODEPOINT_CAPACITY) return false;
    gFcps[gFcpN++] = codepoint;
    return true;
}

static void StellaFontEnsureTextCodepoints(const char *text) {
    if (!text || !*text) return;
    const unsigned char *p = (const unsigned char *)text;
    bool changed = false;
    while (*p) {
        int codepoint = 0xfffd;
        if (*p < 0x80) {
            codepoint = *p++;
        } else if ((*p & 0xe0u) == 0xc0u && p[1]) {
            codepoint = ((int)(p[0] & 0x1fu) << 6) | (int)(p[1] & 0x3fu); p += 2;
        } else if ((*p & 0xf0u) == 0xe0u && p[1] && p[2]) {
            codepoint = ((int)(p[0] & 0x0fu) << 12) | ((int)(p[1] & 0x3fu) << 6) | (int)(p[2] & 0x3fu); p += 3;
        } else if ((*p & 0xf8u) == 0xf0u && p[1] && p[2] && p[3]) {
            codepoint = ((int)(p[0] & 0x07u) << 18) | ((int)(p[1] & 0x3fu) << 12) |
                        ((int)(p[2] & 0x3fu) << 6) | (int)(p[3] & 0x3fu); p += 4;
        } else {
            p++;
        }
        if (codepoint >= 32) changed |= StellaFontAddCodepoint(codepoint);
    }
    if (!changed) return;

    /* Text fonts are cached separately in slots 3..10, plus user-picked font
       files (custom=true). Rebuild just those atlases with the expanded glyph
       list; keep the UI's regular/medium/semibold atlases untouched. */
    int write = 0;
    for (int i = 0; i < gFCN; i++) {
        bool titleFont = gFC[i].custom || gFC[i].slot >= 3;
        if (titleFont) UnloadFont(gFC[i].f);
        else gFC[write++] = gFC[i];
    }
    gFCN = write;
}
#define STELLA_MAX_SYSTEM_FONTS 384
typedef struct { char name[96]; char path[1024]; } StellaSystemFont;
static StellaSystemFont gSystemFonts[STELLA_MAX_SYSTEM_FONTS];
static int gSystemFontCount;

static int PxOf(int slot, float size) {
    int p = (int)roundf(size * gFK[slot] * gDpiScale);
    return p < 6 ? 6 : p > 192 ? 192 : p;
}
static Font FontPx(int slot, int px) {
    if (slot < 0 || slot > 10) slot = 0;
    if (!gFontOK[slot]) return GetFontDefault();
    for (int i = 0; i < gFCN; i++)
        if (gFC[i].slot == slot && gFC[i].px == px) return gFC[i].f;
    if (gFCN >= (int)(sizeof(gFC) / sizeof(gFC[0]))) return GetFontDefault();
    Font f = LoadFontEx(gFontPath[slot], px, gFcps, gFcpN);
    if (f.texture.id == 0) { gFontOK[slot] = false; return GetFontDefault(); }
    GenTextureMipmaps(&f.texture); SetTextureFilter(f.texture, TEXTURE_FILTER_TRILINEAR);
    gFC[gFCN].slot = slot; gFC[gFCN].px = px; gFC[gFCN].custom = false;
    gFC[gFCN].path[0] = 0; gFC[gFCN].f = f;
    return gFC[gFCN++].f;
}

static Font FontPxFromPath(const char *path, int px) {
    if (!path || !*path || !FileExists(path)) return GetFontDefault();
    for (int i = 0; i < gFCN; i++)
        if (gFC[i].custom && gFC[i].px == px && strcmp(gFC[i].path, path) == 0) return gFC[i].f;
    if (gFCN >= (int)(sizeof(gFC) / sizeof(gFC[0]))) return GetFontDefault();
    Font f = LoadFontEx(path, px, gFcps, gFcpN);
    if (f.texture.id == 0) return GetFontDefault();
    GenTextureMipmaps(&f.texture); SetTextureFilter(f.texture, TEXTURE_FILTER_TRILINEAR);
    gFC[gFCN].slot = -1; gFC[gFCN].px = px; gFC[gFCN].custom = true;
    strncpy(gFC[gFCN].path, path, sizeof(gFC[gFCN].path) - 1);
    gFC[gFCN].path[sizeof(gFC[gFCN].path) - 1] = 0;
    gFC[gFCN].f = f;
    return gFC[gFCN++].f;
}

/* ------------------------------------------------------------------ */
/* animation table                                                     */
/* ------------------------------------------------------------------ */
typedef struct { uint32_t id; float v; bool used; } AnimSlot;
static AnimSlot gAnim[2048];

static float Anim(uint32_t key, float target, float speed) {
    for (int i = 0; i < 2048; i++) {
        if (gAnim[i].used && gAnim[i].id == key) {
            float d = target - gAnim[i].v;
            gAnim[i].v += d * (1.0f - expf(-speed * gDt));
            if (fabsf(target - gAnim[i].v) < 0.0008f) gAnim[i].v = target;
            return gAnim[i].v;
        }
    }
    for (int i = 0; i < 2048; i++)
        if (!gAnim[i].used) { gAnim[i].used = true; gAnim[i].id = key; gAnim[i].v = target; return target; }
    return target;
}

/* fixed-duration linear progress 0..1 (always finishes exactly, no slow tail) */
static float AnimLin(uint32_t key, float target, float dur) {
    key ^= 0x5BD1E995u;
    for (int i = 0; i < 2048; i++) {
        if (gAnim[i].used && gAnim[i].id == key) {
            float step = gDt / dur, d = target - gAnim[i].v;
            if (fabsf(d) <= step) gAnim[i].v = target;
            else gAnim[i].v += (d > 0 ? step : -step);
            return gAnim[i].v;
        }
    }
    for (int i = 0; i < 2048; i++)
        if (!gAnim[i].used) { gAnim[i].used = true; gAnim[i].id = key; gAnim[i].v = target; return target; }
    return target;
}
static float EaseIO(float t) { if (t < 0) t = 0; if (t > 1) t = 1; return t * t * (3.f - 2.f * t); }

static float *AnimPtr(uint32_t key, float init) {
    for (int i = 0; i < 2048; i++)
        if (gAnim[i].used && gAnim[i].id == key) return &gAnim[i].v;
    for (int i = 0; i < 2048; i++)
        if (!gAnim[i].used) { gAnim[i].used = true; gAnim[i].id = key; gAnim[i].v = init; return &gAnim[i].v; }
    static float dummy; dummy = init; return &dummy;
}

/* damped spring: k = stiffness, d = damping (lower d = bouncier) */
static float Spring(uint32_t key, float target, float k, float d) {
    float *p = AnimPtr(key ^ 0x7F4A7C15u, target);
    float *v = AnimPtr(key ^ 0x2545F491u, 0.f);
    int n = (int)ceilf(gDt / 0.004f); if (n < 1) n = 1;
    float h = gDt / n;
    for (int i = 0; i < n; i++) { *v += (k * (target - *p) - d * *v) * h; *p += *v * h; }
    return *p;
}

static Clay_Color Mix(Clay_Color a, Clay_Color b, float t) {
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    return (Clay_Color){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}
static Clay_Color Dark(Clay_Color c, float t) { return Mix(c, (Clay_Color){0, 0, 0, c.a}, t); }

typedef struct { float hover, press; bool clicked; } Bs;
static Bs Interact(Clay_ElementId id) {
    bool over = Clay_PointerOver(id);
    if (over) gHand = true;
    Bs b;
    b.hover   = Anim(id.id, over ? 1.f : 0.f, 18.f);
    /* Keep controls calm while clicking; hover remains the interaction cue. */
    b.press   = 0.f;
    b.clicked = over && IsMouseButtonReleased(MOUSE_BUTTON_LEFT);
    return b;
}
static Clay_Color BtnBg(Clay_Color base, Clay_Color hov, Bs b) { return Mix(base, hov, b.hover * 0.72f); }
/* Raised button surface (top-lit gradient, drop shadow, bright top edge, outline) - see K_RAISED in draw.h.
   Use as `.custom = {.customData = RaisedBtn(b, radius)}` in place of a flat backgroundColor + border. */
static Cust *RaisedBtn(Bs b, float rad) {
    float h = b.hover * 0.75f;
    /* Flat card (i = 1): hairline gradient + outline, no drop shadow or top highlight. */
    return NC(K_RAISED, Mix(RGB(31, 32, 37), RGB(40, 41, 47), h), Mix(RGB(27, 28, 33), RGB(36, 37, 43), h),
              Mix(RGB(52, 54, 61), RGB(78, 81, 90), h), rad, b.hover, 1);
}

/* ------------------------------------------------------------------ */
/* text + icon helpers                                                 */
/* ------------------------------------------------------------------ */
static Clay_String S(const char *s) { return (Clay_String){.isStaticallyAllocated = false, .length = (int32_t)strlen(s), .chars = s}; }

static void Tx(const char *s, float size, Clay_Color c, int font) {
    CLAY_TEXT(S(s), CLAY_TEXT_CONFIG({.fontId = font ? 2 : 0, .fontSize = size + 4.0f, .textColor = c, .wrapMode = CLAY_TEXT_WRAP_NONE}));
}
static void TxWrap(const char *s, float size, Clay_Color c, int font) {
    CLAY_TEXT(S(s), CLAY_TEXT_CONFIG({.fontId = font ? 2 : 0, .fontSize = size + 4.0f, .textColor = c, .wrapMode = CLAY_TEXT_WRAP_WORDS}));
}
static void TxMedium(const char *s, float size, Clay_Color c) {
    CLAY_TEXT(S(s), CLAY_TEXT_CONFIG({.fontId = 1, .fontSize = size + 4.0f, .textColor = c, .wrapMode = CLAY_TEXT_WRAP_NONE}));
}
static void IconV(int k, float sz, Clay_Color c, float v) {
    CLAY_AUTO_ID({.layout = {.sizing = {.width = FIX(sz), .height = FIX(sz)}},
                  .custom = {.customData = NC(k, c, c, c, v, 0, 0)}}) {}
}
static void Icon(int k, float sz, Clay_Color c) { IconV(k, sz, c, (k == I_RESET || k == I_ROT) ? 0.f : 1.f); }

static float ResetSpin(Clay_ElementId id, bool clicked) {
    uint32_t key = id.id ^ 0xA511E9B3u;
    float *progress = AnimPtr(key ^ 0x5BD1E995u, 0.f);
    if (clicked) *progress = 1.f;
    if (*progress <= 0.f) return 0.f;
    float angle = -360.f * EaseIO(1.f - *progress);
    *progress = fmaxf(0.f, *progress - gDt / .30f);
    return angle;
}

static void ResetIcon(Clay_ElementId id, int icon, float sz, Clay_Color c, bool clicked) {
    CLAY_AUTO_ID({.layout = {.sizing = {.width = FIX(sz), .height = FIX(sz)}},
                  .custom = {.customData = NC(K_ROT_ICON, c, c, c, ResetSpin(id, clicked), 0, icon)}}) {}
}

static bool IconBtn(Clay_ElementId id, int icon, float box, float isz, Clay_Color base, bool sel, float rad) {
    Bs b = Interact(id);
    Clay_Color ic = Mix(Mix(base, C_TEXT, b.hover), C_TEXT, b.press);
    Clay_Color bg = sel ? Mix(C_SEL, RGB(90, 95, 106), b.press * 0.6f) : RGBA(255, 255, 255, 14 * b.hover + 56 * b.press);
    CLAY(id, {.layout = {.sizing = {FIX(box), FIX(box)}, .childAlignment = AL_C},
              .backgroundColor = bg, .cornerRadius = CLAY_CORNER_RADIUS(rad)}) {
        if (icon == I_RESET || icon == I_ROT) ResetIcon(id, icon, isz, ic, b.clicked);
        else Icon(icon, isz, ic);
    }
    return b.clicked;
}

static void WindowButton(const char *key, int icon) {
    Clay_ElementId id = CLAY_SIDI(S(key), 0);
    Bs b = Interact(id);
    Clay_Color bg = icon == I_CLOSE
        ? Mix(RGBA(0, 0, 0, 0), RGB(190, 48, 56), b.hover)
        : RGBA(255, 255, 255, 18.f * b.hover);
    CLAY(id, {.layout = {.sizing = {FIX(36), FIX(32)}, .childAlignment = AL_C},
              .backgroundColor = bg, .cornerRadius = CLAY_CORNER_RADIUS(5)}) {
        Icon(icon, 13, C_TEXT);
    }
    if (b.clicked) {
        gWindowAction = icon == I_MINIMIZE ? 1 : icon == I_MAXIMIZE ? 2 : 3;
    }
}

static bool TabBtn(Clay_ElementId id, const char *label, bool sel, float size, float rad, bool pill) {
    Bs b = Interact(id);
    float s = Anim(id.id + 7, sel ? 1.f : 0.f, 45.f);
    Clay_Color bg;
    uint16_t bw = 0;
    Clay_Color bc = RGBA(0, 0, 0, 0);
    if (pill) {
        /* the selected background is the sliding pill drawn by the segment itself;
           no press flash, no hover/press tint on the right-panel tabs */
        bg = RGBA(255, 255, 255, 0);
    } else {
        float a = fmaxf(s * 255.f, b.hover * (1.f - s) * 60.f);
        Clay_Color fill = RGB(44, 46, 52);
        bg = Mix(RGBA(fill.r, fill.g, fill.b, a), RGBA(90, 95, 106, 255), b.press * 0.55f);
        bw = 1;
        bc = RGBA(66, 68, 76, 255.f * s);
    }
    Clay_Color off = pill ? C_ICON : C_MUTED;
    CLAY(id, {.layout = {.sizing = {GROW, GROW}, .childAlignment = AL_C},
              .backgroundColor = bg, .cornerRadius = CLAY_CORNER_RADIUS(rad),
              .border = {.color = bc, .width = {.left = bw, .right = bw, .top = bw, .bottom = bw}}}) {
        Tx(label, size, Mix(off, C_TEXT, fmaxf(s, b.hover * 0.6f)), 0);
    }
    /* select on press, not release, so it feels instant */
    return Clay_PointerOver(id) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

/* link / chain toggle: bright chain when off, blue chain + soft blue glow when linked */
static bool LinkBtn(Clay_ElementId id, bool linked, float box, float isz) {
    Bs b = Interact(id);
    float la = Anim(id.id + 11u, linked ? 1.f : 0.f, 16.f);
    Clay_Color off = Mix(RGB(226, 227, 231), RGB(255, 255, 255), b.hover);
    Clay_Color ic = Dark(Mix(off, RGB(59, 130, 246), la), b.press * 0.2f);
    CLAY(id, {.layout = {.sizing = {FIX(box), FIX(box)}, .childAlignment = AL_C},
              .custom = {.customData = NC(K_GLOW, RGB(59, 130, 246), RGB(59, 130, 246), RGB(59, 130, 246), la,
                                          14.f * b.hover + 56.f * b.press, 0)}}) {
        Icon(I_LINK, isz, ic);
    }
    return b.clicked;
}


/* Shared wheel and media definitions used by panels and renderer. */
/* ------------------------------------------------------------------ */
/* wheel helpers                                                       */
/* ------------------------------------------------------------------ */
static void WheelInfo(Vector2 p, float *hue, float *len) {
    *len = sqrtf(p.x * p.x + p.y * p.y);
    *hue = fmodf(atan2f(p.y, p.x) * RAD2DEG + 90.f + 360.f, 360.f);
}
