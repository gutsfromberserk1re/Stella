/* Stella export drawer - faithful native integration of the supplied
   Clay/raylib export-panel design. The panel is drawn by Stella's existing
   raylib layer; no second window, Clay arena, or standalone main() is created. */
#ifndef STELLA_EXPORT_PANEL_H
#define STELLA_EXPORT_PANEL_H

#ifdef _WIN32
#include <shlobj.h>
#include <objbase.h>
#endif

/* Keep the source panel's option groups and defaults. Video is selected by
   default because MP4 is the export format currently implemented by Stella. */
static float gExportPanelT;
static float gExportScroll;
static int gExportTab = 1;                 /* 0 Image, 1 Video */
static int gExportImageFormat = 0;          /* PNG, JPG, WebP, AVIF */
static int gExportColorSpace = 0;           /* sRGB, Display P3 */
static bool gExportTransparent = false;
static bool gExportMetadata = true;
static int gExportVideoFormat = 0;          /* MP4, MOV, AVI */
static int gExportFpsIndex = 1;             /* 30 fps */
static int gExportQuality = 2;              /* High */
static bool gExportAudio = true;
static int gExportPreset = 0;               /* Original */
static int gExportWidth = 1920;
static int gExportHeight = 1080;
static bool gExportAspectLock = true;
static char gExportName[128] = "Untitled Project";
static char gExportFolder[1024];
static char gExportFeedback[192];
static int gExportEditField;
static int gExportLastClickField;
static double gExportLastClickAt;
static char gExportEditText[128];
static int gExportEditLength;
static bool gExportReplaceOnType;
static Rectangle gExportEditBounds;
static int ExportClampWidth(int value);
static int ExportClampHeight(int value);
static bool ExportPressed(void);
static bool ExportHover(Rectangle rect);

static void ExportBeginTextEdit(int field) {
    gExportEditField = field;
    if (field == 1) snprintf(gExportEditText,sizeof(gExportEditText),"%d",gExportWidth);
    else if (field == 2) snprintf(gExportEditText,sizeof(gExportEditText),"%d",gExportHeight);
    else snprintf(gExportEditText,sizeof(gExportEditText),"%s",gExportName);
    gExportEditLength = (int)strlen(gExportEditText);
    gExportReplaceOnType = true;
}

static void ExportCommitTextEdit(void) {
    if (gExportEditField == 1 || gExportEditField == 2) {
        long parsed = strtol(gExportEditText,NULL,10);
        int value = (int)(parsed < 16 ? 16 : parsed > 8192 ? 8192 : parsed);
        if (gExportEditField == 1) {
            gExportWidth = ExportClampWidth(value);
            gExportHeight = ExportClampHeight((int)lround((double)gExportWidth * 1080.0 / 1920.0));
        } else {
            gExportHeight = ExportClampHeight(value);
            gExportWidth = ExportClampWidth((int)lround((double)gExportHeight * 1920.0 / 1080.0));
        }
        gExportPreset = 4;
    } else if (gExportEditField == 3) {
        while (gExportEditLength > 0 && (gExportEditText[gExportEditLength-1] == ' ' || gExportEditText[gExportEditLength-1] == '.'))
            gExportEditText[--gExportEditLength] = 0;
        if (gExportEditLength > 0) snprintf(gExportName,sizeof(gExportName),"%s",gExportEditText);
    }
    gExportEditField = 0;
}

static void ExportTextInputTick(void) {
    if (!gExportEditField) return;
    if (IsKeyPressed(KEY_ESCAPE)) { gExportEditField = 0; return; }
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) { ExportCommitTextEdit(); return; }
    if (IsKeyPressed(KEY_BACKSPACE) && gExportEditLength > 0) {
        if (gExportReplaceOnType) { gExportEditText[0]=0; gExportEditLength=0; gExportReplaceOnType=false; }
        else gExportEditText[--gExportEditLength] = 0;
    }
    int ch;
    while ((ch = GetCharPressed()) != 0) {
        bool accepted = gExportEditField == 3
            ? ((ch >= 32 && ch < 127 && ch != '/' && ch != '\\' && ch != ':' && ch != '*' && ch != '?' && ch != '"' && ch != '<' && ch != '>' && ch != '|'))
            : (ch >= '0' && ch <= '9');
        if (accepted && gExportEditLength < (int)sizeof(gExportEditText)-1) {
            if (gExportReplaceOnType) { gExportEditText[0]=0; gExportEditLength=0; gExportReplaceOnType=false; }
            gExportEditText[gExportEditLength++] = (char)ch;
            gExportEditText[gExportEditLength] = 0;
        }
    }
}

static void ExportTextEditClick(int field, Rectangle bounds) {
    if (!ExportPressed() || !ExportHover(bounds)) return;
    double now = GetTime();
    if (gExportLastClickField == field && now-gExportLastClickAt < .42) {
        ExportBeginTextEdit(field);
        gExportEditBounds = bounds;
        gExportLastClickField = 0;
    } else {
        if (gExportEditField) ExportCommitTextEdit();
        gExportLastClickField = field;
        gExportLastClickAt = now;
    }
}

static const char *gExportImageLabels[] = {"PNG", "JPG", "WebP", "AVIF"};
static const char *gExportImageExts[] = {"png", "jpg", "webp", "avif"};
static const char *gExportVideoLabels[] = {"MP4", "MOV", "AVI"};
static const char *gExportVideoExts[] = {"mp4", "mov", "avi"};
static const int gExportFpsValues[] = {24, 30, 60};
static const char *gExportQualityLabels[] = {"Low", "Medium", "High", "Max"};
static const char *gExportPresetLabels[] = {"Original", "4K", "1080p", "720p", "Custom"};

static float ExportClamp(float value, float low, float high) {
    return value < low ? low : value > high ? high : value;
}
static int ExportClampWidth(int value) {
    return value < 16 ? 16 : value > 8192 ? 8192 : value;
}
static int ExportClampHeight(int value) {
    return value < 16 ? 16 : value > 8192 ? 8192 : value;
}
static bool ExportPressed(void) {
    return (IsMouseButtonPressed)(MOUSE_BUTTON_LEFT);   /* real input: the shield is for what's behind */
}
static bool ExportBackendAvailable(void) {
#ifdef _WIN32
    return gBackend.submit != NULL;
#else
    return false;
#endif
}
static bool ExportHover(Rectangle rect) {
    return CheckCollisionPointRec((GetMousePosition)(), rect);
}
/* The export drawer was consistently a little harder to read than the rest
   of Stella. Scale every label/value by 25% in one place, and keep the text's
   visual centre anchored to the original layout position. Geometry, hitboxes,
   icons, and panel spacing remain unchanged. Width queries use the same scale
   so centred/right-aligned text and path truncation stay accurate. */
#define EXPORT_TEXT_SCALE 1.25f
static void ExportText(const char *text, float x, float y, float size, Color color) {
    const float enlarged = size * EXPORT_TEXT_SCALE;
    y -= (enlarged - size) * 0.5f;
    TxtAt(0, text ? text : "", x, y, enlarged, color);
}
static float ExportTextWidth(const char *text, float size) {
    return TxtW(0, text ? text : "", size * EXPORT_TEXT_SCALE);
}

/* ---- smooth-switch helpers: every control eases toward its target instead of jumping ---- */
typedef struct { const void *key; float v; } ExportAnimSlot;
static ExportAnimSlot gExportAnims[40];
static int gExportAnimCount;
static float ExportAnimTo(const void *key, float target, float rate) {
    ExportAnimSlot *slot = NULL;
    for (int i = 0; i < gExportAnimCount; i++) if (gExportAnims[i].key == key) { slot = &gExportAnims[i]; break; }
    if (!slot) {
        if (gExportAnimCount >= (int)(sizeof(gExportAnims) / sizeof(gExportAnims[0]))) gExportAnimCount = 0;
        slot = &gExportAnims[gExportAnimCount++];
        slot->key = key; slot->v = target;          /* first sight: no animation from nowhere */
    }
    slot->v += (target - slot->v) * (1.f - expf(-rate * ExportClamp(gDt, 0.f, .05f)));
    if (fabsf(target - slot->v) < .002f) slot->v = target;
    return slot->v;
}
static Color ExportMix(Color a, Color b, float t) {
    t = ExportClamp(t, 0.f, 1.f);
    return (Color){(unsigned char)(a.r + (b.r - a.r) * t), (unsigned char)(a.g + (b.g - a.g) * t),
                   (unsigned char)(a.b + (b.b - a.b) * t), (unsigned char)(a.a + (b.a - a.a) * t)};
}

static float gExportTabSlide;      /* 0..1 eased after the Image/Video tab changes */
static int gExportTabSlideDir = 1;
static const double kExportDoneShowSeconds = 2.5;

static void UpdateExportPanel(void) {
    float target = gExportPanelOpen ? 1.f : 0.f;
    float dt = ExportClamp(gDt, 0.f, .05f);
    /* Responsive ease-out: visually settles in about 0.2 seconds. */
    float follow = 1.f - expf(-22.f * dt);
    gExportPanelT += (target - gExportPanelT) * follow;
    if (fabsf(target - gExportPanelT) < .001f) gExportPanelT = target;
    if (gExportPanelOpen && IsKeyPressed(KEY_ESCAPE)) {
        if (gExportEditField) ExportCommitTextEdit();
        gExportPanelOpen = false;
    }
    ExportTextInputTick();

    /* Real export progress. The shown value only ever moves forward, eases toward the backend's
       number (so 1% steps look continuous) and can never run ahead of what was reported. */
    gExportStateTime += dt;
    if (gExportState == EXPORT_RUNNING) {
        float goal = ExportClamp(gExportProgress, 0.f, .99f);
        if (goal > gExportRing) gExportRing += (goal - gExportRing) * (1.f - expf(-9.f * dt));
        if (goal - gExportRing < .002f) gExportRing = fmaxf(gExportRing, goal);
    } else if (gExportState == EXPORT_DONE) {
        gExportRing += (1.f - gExportRing) * (1.f - expf(-16.f * dt));
        if (gExportRing > .998f) gExportRing = 1.f;
        if (gExportStateTime > kExportDoneShowSeconds) ExportSetState(EXPORT_IDLE);
    } else if (gExportState == EXPORT_IDLE) {
        gExportRing = 0.f;
    }
    gExportTabSlide = fminf(1.f, gExportTabSlide + dt / .22f);
}

/* ------------------------------------------------------------------ */
/* drawing (all metrics are the 1.0-scale design; `s` is the fit scale) */
/* ------------------------------------------------------------------ */
#define EXPORT_PANEL_W 440.f
#define EXPORT_PANEL_H 970.f
#define EXPORT_C_TEXT   ((Color){242, 242, 244, 255})
#define EXPORT_C_MUTED  ((Color){154, 156, 165, 255})
#define EXPORT_C_FIELD  ((Color){30, 31, 36, 255})

static void ExportPanelCard(Rectangle rect, const char *title, int icon, float s) {
    FillRR(rect, 18.f * s, (Color){23, 24, 28, 255});
    StrokeRR(rect, 18.f * s, 1.f, (Color){35, 36, 42, 255});
    DrawIcon(icon, (Rectangle){rect.x + 18.f * s, rect.y + 19.f * s, 20.f * s, 20.f * s},
             EXPORT_C_MUTED, 0.f);
    ExportText(title, rect.x + 50.f * s, rect.y + 18.f * s, 18.f * s, EXPORT_C_TEXT);
}

/* Inset segmented control with a sliding selection pill. */
static bool ExportSegmented(Rectangle rect, const char *const *labels, int count,
                            int *selected, float fontSize, float s) {
    FillRR(rect, 15.f * s, (Color){12, 13, 16, 255});
    StrokeRR(rect, 15.f * s, 1.f, (Color){30, 31, 36, 255});
    const float inset = 4.f * s, gap = 2.f * s;
    const float itemW = (rect.width - inset * 2.f - gap * (count - 1)) / count;
    bool changed = false;
    for (int i = 0; i < count; i++) {
        Rectangle item = {rect.x + inset + i * (itemW + gap), rect.y + inset, itemW, rect.height - inset * 2.f};
        if (ExportHover(item) && ExportPressed() && *selected != i) { *selected = i; changed = true; }
    }
    float pos = ExportAnimTo(selected, (float)*selected, 24.f);
    Rectangle pill = {rect.x + inset + pos * (itemW + gap), rect.y + inset, itemW, rect.height - inset * 2.f};
    FillRR(pill, 12.f * s, (Color){44, 45, 52, 255});
    StrokeRR(pill, 12.f * s, 1.f, (Color){58, 59, 67, 255});
    for (int i = 0; i < count; i++) {
        Rectangle item = {rect.x + inset + i * (itemW + gap), rect.y + inset, itemW, rect.height - inset * 2.f};
        float closeness = 1.f - ExportClamp(fabsf(pos - (float)i), 0.f, 1.f);   /* 1 under the pill */
        Color base = ExportHover(item) ? (Color){214, 215, 220, 255} : EXPORT_C_MUTED;
        float tw = ExportTextWidth(labels[i], fontSize);
        ExportText(labels[i], item.x + (item.width - tw) * .5f, item.y + (item.height - fontSize) * .5f - 1.f,
                   fontSize, ExportMix(base, EXPORT_C_TEXT, closeness));
    }
    return changed;
}

/* Switch whose knob and colour glide between states. */
static void ExportToggle(Rectangle row, const char *label, bool *value, float fontSize, float s) {
    if (ExportHover(row) && ExportPressed()) *value = !*value;
    ExportText(label, row.x + 4.f * s, row.y + (row.height - fontSize) * .5f - 1.f, fontSize, EXPORT_C_TEXT);
    float on = ExportAnimTo(value, *value ? 1.f : 0.f, 22.f);
    Rectangle track = {row.x + row.width - 48.f * s, row.y + (row.height - 28.f * s) * .5f, 48.f * s, 28.f * s};
    FillRR(track, 14.f * s, ExportMix((Color){58, 59, 66, 255}, (Color){59, 130, 246, 255}, on));
    float knobX = track.x + 3.f * s + on * 20.f * s;
    FillRR((Rectangle){knobX, track.y + 3.f * s, 22.f * s, 22.f * s}, 11.f * s, (Color){255, 255, 255, 255});
}

static void ExportApplyPreset(int preset) {
    static const int widths[] = {1920, 3840, 1920, 1280};
    static const int heights[] = {1080, 2160, 1080, 720};
    if (preset >= 0 && preset < 4) {
        gExportPreset = preset;
        gExportWidth = widths[preset];
        gExportHeight = heights[preset];
    } else {
        gExportPreset = 4;
    }
}

static void ExportChangeDimension(bool isWidth, int delta) {
    if (isWidth) {
        gExportWidth = ExportClampWidth(gExportWidth + delta);
        if (gExportAspectLock)
            gExportHeight = ExportClampHeight((int)lround((double)gExportWidth * 1080.0 / 1920.0));
    } else {
        gExportHeight = ExportClampHeight(gExportHeight + delta);
        if (gExportAspectLock)
            gExportWidth = ExportClampWidth((int)lround((double)gExportHeight * 1920.0 / 1080.0));
    }
    gExportPreset = 4;
}

static double ExportTimelineDuration(void) {
    double duration = 0.0;
    for (int i = 0; i < gTimelineClipCount; i++) {
        const TimelineClipUi *clip = &gTimelineClips[i];
        double end = (double)clip->start + (double)clip->duration;
        if (end > duration) duration = end;
    }
    return duration;
}

static double ExportEstimateMB(void) {
    double pixels = (double)gExportWidth * (double)gExportHeight;
    if (gExportTab == 0) {
        static const double bytesPerPixel[] = {1.7, .25, .2, .1};
        return pixels * bytesPerPixel[gExportImageFormat] / 1.0e6;
    }
    static const double mbpsAt1080p30[] = {3.0, 6.0, 10.0, 20.0};
    double duration = ExportTimelineDuration();
    double rate = mbpsAt1080p30[gExportQuality] *
                  (pixels / (1920.0 * 1080.0)) *
                  pow((double)gExportFpsValues[gExportFpsIndex] / 30.0, .7);
    return rate * duration / 8.0;
}

static const char *ExportSummary(void) {
    static char summary[192];
    const char *format = gExportTab == 0 ? gExportImageLabels[gExportImageFormat] :
                                          gExportVideoLabels[gExportVideoFormat];
    if (gExportTab == 0)
        snprintf(summary, sizeof(summary), "%d × %d  ·  %s  ·  ~%.1f MB",
                 gExportWidth, gExportHeight, format, ExportEstimateMB());
    else
        snprintf(summary, sizeof(summary), "%d × %d  ·  %s  ·  %d fps  ·  ~%.1f MB",
                 gExportWidth, gExportHeight, format, gExportFpsValues[gExportFpsIndex],
                 ExportEstimateMB());
    return summary;
}


static void ExportDrawFormatCard(Rectangle card, float s) {
    ExportPanelCard(card, "Format", I_MOUNTAIN, s);
    float x = card.x + 18.f * s;
    float y = card.y + 56.f * s;
    float w = card.width - 36.f * s;
    const float seg = 44.f * s, font = 15.f * s, label = 14.f * s;
    if (gExportTab == 0) {
        const char *const formats[] = {"PNG", "JPG", "WebP", "AVIF"};
        const char *const spaces[] = {"sRGB", "Display P3"};
        ExportSegmented((Rectangle){x, y, w, seg}, formats, 4, &gExportImageFormat, font, s);
        y += 56.f * s;
        ExportToggle((Rectangle){x, y, w, 36.f * s}, "Transparent background", &gExportTransparent, 16.f * s, s);
        y += 46.f * s;
        ExportText("Color space", x + 3.f * s, y, label, EXPORT_C_MUTED);
        y += 28.f * s;
        ExportSegmented((Rectangle){x, y, w, seg}, spaces, 2, &gExportColorSpace, font, s);
        y += 56.f * s;
        ExportToggle((Rectangle){x, y, w, 36.f * s}, "Include metadata", &gExportMetadata, 16.f * s, s);
    } else {
        const char *const formats[] = {"MP4", "MOV", "AVI"};
        const char *const fps[] = {"24", "30", "60"};
        ExportSegmented((Rectangle){x, y, w, seg}, formats, 3, &gExportVideoFormat, font, s);
        y += 56.f * s;
        ExportText("Frame rate (fps)", x + 3.f * s, y, label, EXPORT_C_MUTED);
        y += 28.f * s;
        ExportSegmented((Rectangle){x, y, w, seg}, fps, 3, &gExportFpsIndex, font, s);
        y += 56.f * s;
        ExportText("Quality", x + 3.f * s, y, label, EXPORT_C_MUTED);
        y += 28.f * s;
        ExportSegmented((Rectangle){x, y, w, seg}, gExportQualityLabels, 4, &gExportQuality, font, s);
        y += 56.f * s;
        ExportToggle((Rectangle){x, y, w, 36.f * s}, "Include audio", &gExportAudio, 16.f * s, s);
    }
}

static void ExportDrawDimensionField(Rectangle field, const char *label, int value, bool isWidth, float s) {
    int fieldId = isWidth ? 1 : 2;
    ExportTextEditClick(fieldId, field);
    FillRR(field, 12.f * s, EXPORT_C_FIELD);
    StrokeRR(field, 12.f * s, 1.f, (Color){43, 44, 50, 255});
    ExportText(label, field.x + 12.f * s, field.y + (field.height - 14.f * s) * .5f - 1.f, 14.f * s,
               (Color){143, 147, 157, 255});
    const char *number = gExportEditField == fieldId ? gExportEditText : TextFormat("%d", value);
    float numberSize = 17.f * s;
    float valueX = field.x + 40.f * s;
    ExportText(number, valueX, field.y + (field.height - numberSize) * .5f - 1.f, numberSize,
               (Color){238, 239, 243, 255});
    float valueW = ExportTextWidth(number, numberSize);
    ExportText("px", valueX + valueW + 4.f * s, field.y + (field.height - 12.f * s) * .5f + 1.f, 12.f * s,
               (Color){143, 147, 157, 255});
    if (gExportEditField == fieldId && (int)(GetTime()*2.0)%2 == 0)
        DrawLineEx((Vector2){valueX+valueW+1.f,field.y+11.f*s},(Vector2){valueX+valueW+1.f,field.y+field.height-10.f*s},1.2f,EXPORT_C_TEXT);
    const float half = field.height * .5f;
    Rectangle up = {field.x + field.width - 28.f * s, field.y + 2.f * s, 24.f * s, half - 2.f * s};
    Rectangle down = {field.x + field.width - 28.f * s, field.y + half, 24.f * s, half - 2.f * s};
    bool upHover = ExportHover(up), downHover = ExportHover(down);
    if (upHover) FillRR(up, 6.f * s, (Color){49, 51, 58, 255});
    if (downHover) FillRR(down, 6.f * s, (Color){49, 51, 58, 255});
    float icon = 11.f * s;
    DrawIcon(I_CHEV_UP, (Rectangle){up.x + (up.width - icon) * .5f, up.y + (up.height - icon) * .5f, icon, icon},
             upHover ? EXPORT_C_TEXT : EXPORT_C_MUTED, 0.f);
    DrawIcon(I_CHEV_DN, (Rectangle){down.x + (down.width - icon) * .5f, down.y + (down.height - icon) * .5f, icon, icon},
             downHover ? EXPORT_C_TEXT : EXPORT_C_MUTED, 0.f);
    int step = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 10 : 1;
    if (!gExportEditField && upHover && ExportPressed()) ExportChangeDimension(isWidth, step);
    if (!gExportEditField && downHover && ExportPressed()) ExportChangeDimension(isWidth, -step);
}

static void ExportDrawSizeCard(Rectangle card, float s) {
    ExportPanelCard(card, "Size", I_SCALE, s);
    float x = card.x + 18.f * s;
    float y = card.y + 56.f * s;
    float w = card.width - 36.f * s;
    ExportSegmented((Rectangle){x, y, w, 44.f * s}, gExportPresetLabels, 5, &gExportPreset, 14.f * s, s);
    if (gExportPreset < 4) ExportApplyPreset(gExportPreset);

    y += 56.f * s;
    float fieldGap = 10.f * s, fieldH = 42.f * s;
    float fieldW = (w - fieldGap) * .5f;
    /* Width and height always keep the project's 16:9 ratio, so there is no separate lock switch. */
    ExportDrawDimensionField((Rectangle){x, y, fieldW, fieldH}, "W", gExportWidth, true, s);
    ExportDrawDimensionField((Rectangle){x + fieldW + fieldGap, y, fieldW, fieldH}, "H", gExportHeight, false, s);
}

static void ExportPickFolder(void) {
#ifdef _WIN32
    HRESULT comResult = CoInitialize(NULL);
    bool uninitializeCom = SUCCEEDED(comResult);
    BROWSEINFOW browse;
    memset(&browse, 0, sizeof(browse));
    browse.hwndOwner = GetWindowHandle();
    browse.lpszTitle = L"Choose export folder";
    browse.ulFlags = BIF_RETURNONLYFSDIRS | BIF_EDITBOX;
    if (uninitializeCom) browse.ulFlags |= BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST item = SHBrowseForFolderW(&browse);
    if (!item) {
        if (uninitializeCom) CoUninitialize();
        return;
    }
    wchar_t widePath[MAX_PATH] = {0};
    bool found = SHGetPathFromIDListW(item, widePath) != 0;
    CoTaskMemFree(item);
    if (uninitializeCom) CoUninitialize();
    if (found) {
        int required = WideCharToMultiByte(CP_UTF8, 0, widePath, -1, NULL, 0, NULL, NULL);
        if (required > 0 && (size_t)required <= sizeof(gExportFolder))
            WideCharToMultiByte(CP_UTF8, 0, widePath, -1, gExportFolder, required, NULL, NULL);
        else
            snprintf(gExportFeedback, sizeof(gExportFeedback), "Selected folder path is too long");
    }
#else
    snprintf(gExportFeedback, sizeof(gExportFeedback), "Folder selection is not available on this platform");
#endif
}


static void ExportDrawFolderPath(const char *path, Rectangle area, float s) {
    char display[160];
    const char *value = (path && path[0]) ? path : "Choose a folder...";
    snprintf(display, sizeof(display), "%s", value);
    const float size = 14.f * s;
    if (ExportTextWidth(display, size) > area.width) {
        size_t length = strlen(display);
        while (length > 8) {
            const char *suffix = display + (length > 34 ? length - 34 : 0);
            char candidate[160];
            snprintf(candidate, sizeof(candidate), "…%s", suffix);
            if (ExportTextWidth(candidate, size) <= area.width) {
                snprintf(display, sizeof(display), "%s", candidate);
                break;
            }
            length--;
            display[length] = '\0';
        }
    }
    ExportText(display, area.x, area.y, size, EXPORT_C_MUTED);
}

static void ExportDrawSaveCard(Rectangle card, float s) {
    ExportPanelCard(card, "Save to", I_LIBRARY, s);
    float x = card.x + 18.f * s;
    float y = card.y + 56.f * s;
    float w = card.width - 36.f * s;
    const char *ext = gExportTab == 0 ? gExportImageExts[gExportImageFormat] : gExportVideoExts[gExportVideoFormat];
    const float rowH = 46.f * s, nameSize = 16.f * s;
    Rectangle filename = {x, y, w, rowH};
    ExportTextEditClick(3, filename);
    FillRR(filename, 12.f * s, EXPORT_C_FIELD);
    const char *shownName = gExportEditField == 3 ? gExportEditText : gExportName;
    ExportText(shownName, filename.x + 16.f * s, filename.y + (rowH - nameSize) * .5f - 1.f, nameSize,
               (Color){236, 236, 240, 255});
    if (gExportEditField == 3 && (int)(GetTime()*2.0)%2 == 0) {
        float caretX = filename.x + 16.f*s + ExportTextWidth(gExportEditText,nameSize);
        DrawLineEx((Vector2){caretX,filename.y+12.f*s},(Vector2){caretX,filename.y+rowH-12.f*s},1.2f,EXPORT_C_TEXT);
    }
    char extension[24];
    snprintf(extension, sizeof(extension), ".%s", ext);
    float extW = ExportTextWidth(extension, nameSize);
    ExportText(extension, filename.x + filename.width - extW - 16.f * s, filename.y + (rowH - nameSize) * .5f - 1.f,
               nameSize, EXPORT_C_MUTED);

    y += rowH + 10.f * s;
    Rectangle folder = {x, y, w, rowH};
    FillRR(folder, 12.f * s, EXPORT_C_FIELD);
    float fi = 18.f * s;
    DrawIcon(I_LIBRARY, (Rectangle){folder.x + 14.f * s, folder.y + (rowH - fi) * .5f, fi, fi}, EXPORT_C_MUTED, 0.f);
    float changeW = 76.f * s;
    Rectangle change = {folder.x + folder.width - changeW - 6.f * s, folder.y + 6.f * s, changeW, rowH - 12.f * s};
    bool hover = ExportHover(change);
    FillRR(change, 9.f * s, hover ? (Color){42, 43, 50, 255} : (Color){0, 0, 0, 0});
    float changeSize = 14.f * s;
    float changeTextW = ExportTextWidth("Change", changeSize);
    ExportText("Change", change.x + (change.width - changeTextW) * .5f, change.y + (change.height - changeSize) * .5f - 1.f,
               changeSize, hover ? EXPORT_C_TEXT : EXPORT_C_MUTED);
    Rectangle pathArea = {folder.x + 44.f * s, folder.y + (rowH - 14.f * s) * .5f - 1.f,
                          folder.width - 44.f * s - changeW - 18.f * s, 17.f * s};
    ExportDrawFolderPath(gExportFolder, pathArea, s);
    if (hover && ExportPressed()) ExportPickFolder();
}

/* Image / Video switch: the selection pill glides between the two tabs. */
static void ExportDrawTabBar(Rectangle rect, float s) {
    FillRR(rect, 15.f * s, (Color){12, 13, 16, 255});
    StrokeRR(rect, 15.f * s, 1.f, (Color){30, 31, 36, 255});
    const char *labels[] = {"Image", "Video"};
    const int icons[] = {I_MOUNTAIN, I_FILM};
    float pad = 4.f * s, gap = 2.f * s;
    float w = (rect.width - pad * 2.f - gap) * .5f;
    for (int i = 0; i < 2; i++) {
        Rectangle item = {rect.x + pad + i * (w + gap), rect.y + pad, w, rect.height - pad * 2.f};
        if (ExportHover(item) && ExportPressed() && gExportTab != i) {
            gExportTabSlideDir = i > gExportTab ? 1 : -1;
            gExportTab = i;
            gExportTabSlide = 0.f;
            gExportScroll = 0.f;
            gExportFeedback[0] = 0;
        }
    }
    float pos = ExportAnimTo(&gExportTab, (float)gExportTab, 22.f);
    Rectangle pill = {rect.x + pad + pos * (w + gap), rect.y + pad, w, rect.height - pad * 2.f};
    FillRR(pill, 12.f * s, (Color){44, 45, 52, 255});
    StrokeRR(pill, 12.f * s, 1.f, (Color){58, 59, 67, 255});
    for (int i = 0; i < 2; i++) {
        Rectangle item = {rect.x + pad + i * (w + gap), rect.y + pad, w, rect.height - pad * 2.f};
        float closeness = 1.f - ExportClamp(fabsf(pos - (float)i), 0.f, 1.f);
        Color fg = ExportMix(ExportHover(item) ? (Color){214, 215, 220, 255} : EXPORT_C_MUTED, EXPORT_C_TEXT, closeness);
        float size = 15.f * s, icon = 17.f * s;
        float tw = ExportTextWidth(labels[i], size);
        float groupW = icon + 8.f * s + tw;
        float groupX = item.x + (item.width - groupW) * .5f;
        DrawIcon(icons[i], (Rectangle){groupX, item.y + (item.height - icon) * .5f, icon, icon}, fg, 0.f);
        ExportText(labels[i], groupX + icon + 8.f * s, item.y + (item.height - size) * .5f - 1.f, size, fg);
    }
}

static void ExportDrawHeader(Rectangle panel, float s, Rectangle *closeRect) {
    float pad = 22.f * s;
    DrawIcon(I_EXPORT, (Rectangle){panel.x + pad, panel.y + 26.f * s, 20.f * s, 20.f * s},
             (Color){224, 227, 234, 255}, 0.f);
    ExportText("Export", panel.x + pad + 33.f * s, panel.y + 24.f * s, 22.f * s, EXPORT_C_TEXT);
    *closeRect = (Rectangle){panel.x + panel.width - pad - 34.f * s, panel.y + 19.f * s, 34.f * s, 34.f * s};
    bool hover = ExportHover(*closeRect);
    FillRR(*closeRect, 11.f * s, hover ? (Color){40, 42, 49, 255} : (Color){28, 29, 34, 255});
    StrokeRR(*closeRect, 11.f * s, 1.f, (Color){47, 49, 56, 255});
    float ci = 16.f * s;
    DrawIcon(I_CLOSE, (Rectangle){closeRect->x + (closeRect->width - ci) * .5f, closeRect->y + (closeRect->height - ci) * .5f, ci, ci},
             hover ? EXPORT_C_TEXT : (Color){205, 207, 214, 255}, 0.f);
}

static bool ExportBusy(void) { return gExportState == EXPORT_PREPARING || gExportState == EXPORT_RUNNING; }

static void ExportDrawFooter(Rectangle footer, float s, double duration) {
    const float innerX = footer.x, innerW = footer.width;
    const bool failed = gExportState == EXPORT_FAILED && gExportError[0];
    const char *summary = failed ? gExportError : gExportFeedback[0] ? gExportFeedback : ExportSummary();
    float summarySize = 14.f * s;
    float summaryW = ExportTextWidth(summary, summarySize);
    if (summaryW > innerW) summarySize *= innerW / summaryW;      /* never clip the line */
    ExportText(summary, innerX + 2.f * s, footer.y + 1.f * s, summarySize,
               (failed || gExportFeedback[0]) ? (Color){231, 171, 107, 255} : (Color){151, 155, 164, 255});

    const bool busy = ExportBusy();
    const bool done = gExportState == EXPORT_DONE;
    const bool canExport = duration > 0.0 && ExportBackendAvailable() && !busy && !done;
    char buttonText[64];
    if (busy) {
        /* The fill already shows progress, so the label is the action. */
        snprintf(buttonText, sizeof(buttonText), "Cancel export");
    } else if (done) snprintf(buttonText, sizeof(buttonText), "Export complete");
    else snprintf(buttonText, sizeof(buttonText), "%s",
                  duration <= 0.0 ? "Add a clip to export" :
                  !ExportBackendAvailable() ? "Export backend unavailable" :
                  failed ? "Retry export" : gExportTab == 0 ? "Export image" : "Export");

    Rectangle button = {innerX, footer.y + 30.f * s, innerW, 58.f * s};
    const float radius = 22.f * s;
    bool hover = (canExport || busy) && ExportHover(button);
    if (hover && ExportPressed() && canExport && gExportEditField) ExportCommitTextEdit();
    const bool lit = canExport || busy || done;
    FillRR(button, radius, lit ? (hover ? (Color){228, 230, 235, 255} : (Color){244, 244, 246, 255})
                               : (Color){42, 43, 49, 255});
    const Color blue = {59, 130, 246, 255};
    if (busy || done) {
        /* Accurate fill: the width is the backend-reported fraction (eased), not a timer. */
        float fraction = done ? 1.f : ExportClamp(gExportRing, 0.f, 1.f);
        if (gExportState == EXPORT_PREPARING) {
            /* Setup has no measurable fraction yet, so show an honest indeterminate sweep. */
            float t = fmodf((float)GetTime() * .9f, 1.f);
            float a = ExportClamp(-.3f + t * 1.6f, 0.f, 1.f), b = ExportClamp(t * 1.6f, 0.f, 1.f);
            if (b - a > .02f)
                FillRR((Rectangle){button.x + button.width * a, button.y, button.width * (b - a), button.height},
                       radius, (Color){196, 218, 252, 255});
        } else if (fraction > 0.f) {
            float fillW = fmaxf(radius * 2.f, button.width * fraction);
            FillRR((Rectangle){button.x, button.y, fillW, button.height}, radius, (Color){196, 218, 252, 255});
        }
        StrokeRR(button, radius, 2.f * s, done ? (Color){52, 199, 120, 255} : blue);
    } else {
        StrokeRR(button, radius, 1.f, canExport ? (Color){255, 255, 255, 255} : (Color){61, 63, 70, 255});
    }
    Color fg = lit ? (Color){20, 21, 24, 255} : (Color){146, 149, 158, 255};
    float iconW = 18.f * s, textSize = 18.f * s;
    float textW = ExportTextWidth(buttonText, textSize);
    float groupW = iconW + 9.f * s + textW;
    float groupX = button.x + (button.width - groupW) * .5f;
    DrawIcon(I_EXPORT, (Rectangle){groupX, button.y + (button.height - iconW) * .5f, iconW, iconW}, fg, 0.f);
    ExportText(buttonText, groupX + iconW + 9.f * s, button.y + (button.height - textSize) * .5f - 1.f, textSize, fg);

    if (hover && busy && ExportPressed()) {
        PlutoCancelExport();
    } else if (hover && ExportPressed()) {
        const char *ext = gExportTab == 0 ? gExportImageExts[gExportImageFormat]
                                          : gExportVideoExts[gExportVideoFormat];
        bool ok = PlutoSubmitExport(gExportWidth, gExportHeight, gExportFpsValues[gExportFpsIndex],
                                    gExportQuality, gExportAudio, gExportFolder, gExportName,
                                    ext, (double)gPlayhead, gExportTransparent, gExportMetadata);
        if (ok) {
            /* Stay open: the button now reports the real export. Progress events arrive from the backend. */
            gExportFeedback[0] = 0;
            gExportError[0] = 0;
            gExportProgress = 0.f;
            gExportRing = 0.f;
            ExportSetState(EXPORT_PREPARING);
        } else if (gBackendMessage[0]) {
            snprintf(gExportFeedback, sizeof(gExportFeedback), "%s", gBackendMessage);
        }
    }
}

static void DrawExportPanel(void) {
    if (gExportPanelT < .005f) return;
    /* Mirror project renames until the user gives the export its own name. */
    static char lastProjectName[128];
    if (strcmp(lastProjectName,gProjectName)!=0) {
        if (!lastProjectName[0] || strcmp(gExportName,lastProjectName)==0)
            snprintf(gExportName,sizeof(gExportName),"%s",gProjectName);
        snprintf(lastProjectName,sizeof(lastProjectName),"%s",gProjectName);
    }

    const int screenW = GetScreenWidth();
    const int screenH = GetScreenHeight();
    float s = fminf(1.f, fminf(((float)screenH - 16.f) / EXPORT_PANEL_H, ((float)screenW - 16.f) / EXPORT_PANEL_W));
    s = ExportClamp(s, .72f, 1.f);
    float width = EXPORT_PANEL_W * s;
    float height = fminf(EXPORT_PANEL_H * s, (float)screenH - 16.f);
    float y = ((float)screenH - height) * .5f;
    float x = (float)screenW - width - 8.f + (1.f - gExportPanelT) * (width + 22.f);
    Rectangle panel = {x, y, width, height};
    Vector2 mouse = (GetMousePosition)();
    if (gExportEditField && ExportPressed() && !CheckCollisionPointRec(mouse,gExportEditBounds))
        ExportCommitTextEdit();

    Color scrim = (Color){5, 6, 8, (unsigned char)(54.f * gExportPanelT)};
    FillRR((Rectangle){0.f, 0.f, (float)screenW, (float)screenH}, 0.f, scrim);

    BeginScissorMode(0, 0, screenW, screenH);
    FillRR((Rectangle){panel.x - 5.f * s, panel.y + 5.f * s, panel.width, panel.height}, 18.f * s,
           (Color){0, 0, 0, (unsigned char)(90.f * gExportPanelT)});
    FillRR(panel, 18.f * s, (Color){19, 20, 24, 255});
    StrokeRR(panel, 18.f * s, 1.f * s, (Color){38, 39, 45, 255});

    Rectangle close;
    ExportDrawHeader(panel, s, &close);
    if (ExportHover(close) && ExportPressed()) gExportPanelOpen = false;

    const float pad = 20.f * s;
    const float innerX = panel.x + pad;
    const float innerW = panel.width - pad * 2.f;
    Rectangle tabs = {innerX, panel.y + 66.f * s, innerW, 46.f * s};
    ExportDrawTabBar(tabs, s);

    const float contentY = panel.y + 126.f * s;
    Rectangle content = {innerX, contentY, innerW, fmaxf(24.f * s, panel.y + panel.height - pad - contentY)};
    /* The card height eases between the Image and Video layouts instead of jumping. */
    const float formatTarget = gExportTab == 0 ? 296.f : 334.f;
    const float formatH = ExportAnimTo(&gExportTabSlide, formatTarget, 20.f) * s;
    const float sizeH = 176.f * s;
    const float saveH = 178.f * s;
    const float footerH = 92.f * s;
    const float gap = 14.f * s;
    const float totalContent = formatH + gap + sizeH + gap + saveH + gap + footerH;
    const float maxScroll = fmaxf(0.f, totalContent - content.height);

    if (ExportHover(content) && fabsf(gExportWheelDelta) > .001f)
        gExportScroll = ExportClamp(gExportScroll - gExportWheelDelta * 30.f * s, 0.f, maxScroll);
    else
        gExportScroll = ExportClamp(gExportScroll, 0.f, maxScroll);

    BeginScissorMode((int)content.x, (int)content.y, (int)fmaxf(1.f, content.width), (int)fmaxf(1.f, content.height));
    /* Tab change: content glides in from the side it sits on in the tab bar. */
    float slide = 1.f - gExportTabSlide; slide = slide * slide * slide;
    float slideX = gExportTabSlideDir * slide * 34.f * s;
    float cardY = content.y - gExportScroll;
    float cardX = content.x + slideX;
    Rectangle formatCard = {cardX, cardY, content.width, formatH};
    Rectangle sizeCard = {cardX, cardY + formatH + gap, content.width, sizeH};
    Rectangle saveCard = {cardX, cardY + formatH + gap + sizeH + gap, content.width, saveH};
    Rectangle footer = {content.x, cardY + formatH + gap + sizeH + gap + saveH + gap, content.width, footerH};

    ExportDrawFormatCard(formatCard, s);
    ExportDrawSizeCard(sizeCard, s);
    ExportDrawSaveCard(saveCard, s);
    /* Fade the sliding cards in by laying the panel colour over them and thinning it out. */
    if (slide > .004f)
        FillRR((Rectangle){content.x - 2.f, content.y - 2.f, content.width + 4.f, footer.y - content.y + 4.f},
               0.f, (Color){19, 20, 24, (unsigned char)(255.f * ExportClamp(slide * 1.4f, 0.f, 1.f))});
    ExportDrawFooter(footer, s, ExportTimelineDuration());
    EndScissorMode();

    if (maxScroll > 0.f) {
        float trackH = content.height;
        float thumbH = fmaxf(22.f * s, trackH * (content.height / totalContent));
        float thumbY = content.y + (trackH - thumbH) * (gExportScroll / maxScroll);
        FillRR((Rectangle){panel.x + panel.width - 6.f * s, content.y, 2.f * s, trackH}, 1.f, (Color){38, 39, 45, 180});
        FillRR((Rectangle){panel.x + panel.width - 6.f * s, thumbY, 2.f * s, thumbH}, 1.f, (Color){99, 102, 113, 220});
    }

    /* Don't treat the Export button's opening click as an outside dismissal. */
    if (gExportPanelOpen && gExportPanelT > .82f && GetTime() - gExportPanelOpenedAt > .18 &&
        ExportPressed() && !CheckCollisionPointRec(mouse, panel))
        gExportPanelOpen = false;
    EndScissorMode();
}

#endif /* STELLA_EXPORT_PANEL_H */
