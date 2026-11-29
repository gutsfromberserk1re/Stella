/* Stella export drawer - faithful native integration of the supplied
   Clay/raylib export-panel design. The panel is drawn by Stella's existing
   raylib layer; no second window, Clay arena, or standalone main() is created. */
#ifndef STELLA_EXPORT_PANEL_H
#define STELLA_EXPORT_PANEL_H

/* Keep the source panel's option groups and defaults. Video is selected by
   default because MP4 is the export format currently implemented by Stella. */
#define EXPORT_PANEL_W 432.f
#define EXPORT_PANEL_H 950.f
#define EXPORT_TAB_SLIDE_SECS .20f
#define EXPORT_TAB_SLIDE_PX 36.f

static float gExportPanelT;
static float gExportScroll;
static int gExportTab = 1;                 /* 0 Image, 1 Video */
static int gExportTabDir = 1;
static float gExportTabT = 1.f, gExportTabE = 1.f;
static float gExportTabPill = 1.f;
static float gExportFormatHeight = 294.f;
static float gExportFormatHeightFrom = 294.f;
static float gExportFormatHeightTo = 294.f;
static bool gExportFolderInitialized;
static int gExportImageFormat = 0;          /* PNG, JPG, WebP, AVIF */
static int gExportColorSpace = 0;           /* sRGB, Display P3 */
static bool gExportTransparent = false;
static bool gExportMetadata = true;
static int gExportVideoFormat = 0;          /* MP4, WebM, GIF */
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

static const char *gExportImageLabels[] = {"PNG", "JPG", "WebP", "AVIF"};
static const char *gExportImageExts[] = {"png", "jpg", "webp", "avif"};
static const char *gExportVideoLabels[] = {"MP4", "WebM", "GIF"};
static const char *gExportVideoExts[] = {"mp4", "webm", "gif"};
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
    return IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}
static bool ExportBackendAvailable(void) {
#ifdef _WIN32
    return gBackend.submit != NULL;
#else
    return false;
#endif
}
static bool ExportHover(Rectangle rect) {
    return CheckCollisionPointRec(GetMousePosition(), rect);
}
static void ExportText(const char *text, float x, float y, float size, Color color) {
    TxtAt(0, text ? text : "", x, y, size, color);
}
static float ExportTextWidth(const char *text, float size) {
    return TxtW(0, text ? text : "", size);
}

/* The export drawer uses denser rounded geometry than the compact timeline
   chips. The application's 4x MSAA then smooths the final edges without
   increasing tessellation across the rest of the editor. */
static void ExportFillRR(Rectangle r, float rad, Color c) {
    if (c.a == 0 || r.width <= 0.f || r.height <= 0.f) return;
    float m = fminf(r.width, r.height);
    if (rad <= .5f) { DrawRectangleRec(r, c); return; }
    rad = fminf(rad, m * .5f);
    if (r.width - 2.f * rad < .5f && r.height - 2.f * rad < .5f) {
        DrawCircleV((Vector2){r.x + r.width * .5f, r.y + r.height * .5f}, rad, c);
        return;
    }
    int seg = rad < 6.f ? 48 : 96;
    DrawRectangleRec((Rectangle){r.x + rad, r.y, r.width - 2.f * rad, r.height}, c);
    DrawRectangleRec((Rectangle){r.x, r.y + rad, rad, r.height - 2.f * rad}, c);
    DrawRectangleRec((Rectangle){r.x + r.width - rad, r.y + rad, rad, r.height - 2.f * rad}, c);
    DrawCircleSector((Vector2){r.x + rad, r.y + rad}, rad, 180, 270, seg / 4, c);
    DrawCircleSector((Vector2){r.x + r.width - rad, r.y + rad}, rad, 270, 360, seg / 4, c);
    DrawCircleSector((Vector2){r.x + r.width - rad, r.y + r.height - rad}, rad, 0, 90, seg / 4, c);
    DrawCircleSector((Vector2){r.x + rad, r.y + r.height - rad}, rad, 90, 180, seg / 4, c);
}

static void ExportStrokeRR(Rectangle r, float rad, float t, Color c) {
    if (c.a == 0 || r.width <= 0.f || r.height <= 0.f) return;
    rad = fminf(rad, fminf(r.width, r.height) * .5f);
    if (rad < 1.f) {
        DrawRectangleRec((Rectangle){r.x, r.y, r.width, t}, c);
        DrawRectangleRec((Rectangle){r.x, r.y + r.height - t, r.width, t}, c);
        DrawRectangleRec((Rectangle){r.x, r.y + t, t, r.height - 2.f * t}, c);
        DrawRectangleRec((Rectangle){r.x + r.width - t, r.y + t, t, r.height - 2.f * t}, c);
        return;
    }
    DrawRectangleRec((Rectangle){r.x + rad, r.y, r.width - 2.f * rad, t}, c);
    DrawRectangleRec((Rectangle){r.x + rad, r.y + r.height - t, r.width - 2.f * rad, t}, c);
    DrawRectangleRec((Rectangle){r.x, r.y + rad, t, r.height - 2.f * rad}, c);
    DrawRectangleRec((Rectangle){r.x + r.width - t, r.y + rad, t, r.height - 2.f * rad}, c);
    DrawRing((Vector2){r.x + rad, r.y + rad}, rad - t, rad, 180, 270, 96, c);
    DrawRing((Vector2){r.x + r.width - rad, r.y + rad}, rad - t, rad, 270, 360, 96, c);
    DrawRing((Vector2){r.x + r.width - rad, r.y + r.height - rad}, rad - t, rad, 0, 90, 96, c);
    DrawRing((Vector2){r.x + rad, r.y + r.height - rad}, rad - t, rad, 90, 180, 96, c);
}

static void ExportSetTab(int tab) {
    if (tab < 0 || tab > 1 || tab == gExportTab) return;
    gExportTabDir = tab > gExportTab ? 1 : -1;
    gExportTab = tab;
    gExportScroll = 0.f;
    gExportFeedback[0] = 0;
    gExportTabT = 0.f;
    gExportTabE = 0.f;
    gExportFormatHeightFrom = gExportFormatHeight;
    gExportFormatHeightTo = tab == 0 ? 262.f : 294.f;
}

/* Exports use a stable application folder; selecting Export never opens a
   Windows save dialog. The folder can be copied from the panel when needed. */
static void ExportInitFolder(void) {
    if (gExportFolderInitialized) return;
    gExportFolderInitialized = true;
#ifdef _WIN32
    wchar_t profile[32768] = {0};
    wchar_t folder[32768] = {0};
    DWORD count = GetEnvironmentVariableW(L"USERPROFILE", profile,
                                           (DWORD)(sizeof(profile) / sizeof(profile[0])));
    bool ready = false;
    if (count > 0 && count < sizeof(profile) / sizeof(profile[0])) {
        /* Videos is normally present; create it too for redirected/minimal profiles. */
        swprintf(folder, sizeof(folder) / sizeof(folder[0]), L"%ls\\Videos", profile);
        if (!CreateDirectoryW(folder, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) {
            swprintf(folder, sizeof(folder) / sizeof(folder[0]),
                     L"%ls\\Videos\\Stella Exports", profile);
            if (CreateDirectoryW(folder, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) {
                DWORD attr = GetFileAttributesW(folder);
                ready = attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
            }
        }
        if (!ready) {
            swprintf(folder, sizeof(folder) / sizeof(folder[0]),
                     L"%ls\\Stella Exports", profile);
            if (CreateDirectoryW(folder, NULL) || GetLastError() == ERROR_ALREADY_EXISTS) {
                DWORD attr = GetFileAttributesW(folder);
                ready = attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
            }
        }
    }
    if (!ready) {
        DWORD n = GetTempPathW((DWORD)(sizeof(folder) / sizeof(folder[0])), folder);
        if (n > 0 && n < sizeof(folder) / sizeof(folder[0])) {
            size_t len = wcslen(folder);
            if (len && folder[len - 1] == L'\\') folder[len - 1] = 0;
            wcscat(folder, L"\\Stella Exports");
            if (!CreateDirectoryW(folder, NULL) && GetLastError() != ERROR_ALREADY_EXISTS)
                folder[0] = 0;
        } else folder[0] = 0;
    }
    if (folder[0]) {
        int bytes = WideCharToMultiByte(CP_UTF8, 0, folder, -1,
                                        gExportFolder, (int)sizeof(gExportFolder), NULL, NULL);
        if (bytes <= 0) gExportFolder[0] = 0;
    }
#else
    const char *home = getenv("HOME");
    snprintf(gExportFolder, sizeof(gExportFolder), "%s/Videos/Stella Exports",
             home && home[0] ? home : ".");
#endif
}

static void UpdateExportPanel(void) {
    float target = gExportPanelOpen ? 1.f : 0.f;
    float dt = ExportClamp(gDt, 0.f, .05f);
    /* Drawer open/close uses a quick eased follow; tab content uses the same
       fixed 200 ms quartic slide as Transform / Colors / Media. */
    float follow = 1.f - expf(-22.f * dt);
    gExportPanelT += (target - gExportPanelT) * follow;
    if (fabsf(target - gExportPanelT) < .001f) gExportPanelT = target;

    gExportTabT = fminf(1.f, gExportTabT + fminf(dt, 1.f / 30.f) / EXPORT_TAB_SLIDE_SECS);
    float u = 1.f - gExportTabT;
    gExportTabE = 1.f - u * u * u * u;
    gExportFormatHeight = gExportFormatHeightFrom +
        (gExportFormatHeightTo - gExportFormatHeightFrom) * gExportTabE;
    gExportTabPill += (gExportTab - gExportTabPill) * (1.f - expf(-20.f * dt));
    if (fabsf(gExportTabPill - gExportTab) < .001f) gExportTabPill = (float)gExportTab;

    ExportInitFolder();
    if (gExportPanelOpen && IsKeyPressed(KEY_ESCAPE)) gExportPanelOpen = false;
}

static void ExportPanelCard(Rectangle rect, const char *title, int icon) {
    ExportFillRR(rect, 16.f, (Color){23, 24, 28, 255});
    ExportStrokeRR(rect, 16.f, 1.f, (Color){35, 36, 42, 255});
    DrawIcon(icon, (Rectangle){rect.x + 16.f, rect.y + 20.f, 18.f, 18.f},
             (Color){154, 156, 165, 255}, 0.f);
    ExportText(title, rect.x + 46.f, rect.y + 19.f, 17.f,
               (Color){242, 242, 244, 255});
}

/* Same inset segmented control used by the supplied panel's Clay component. */
static bool ExportSegmented(Rectangle rect, const char *const *labels, int count,
                            int *selected, float fontSize) {
    ExportFillRR(rect, 14.f, (Color){12, 13, 16, 255});
    ExportStrokeRR(rect, 14.f, 1.f, (Color){30, 31, 36, 255});
    const float inset = 3.f;
    const float gap = 2.f;
    const float itemW = (rect.width - inset * 2.f - gap * (count - 1)) / count;
    bool changed = false;
    for (int i = 0; i < count; i++) {
        Rectangle item = {rect.x + inset + i * (itemW + gap), rect.y + inset,
                          itemW, rect.height - inset * 2.f};
        bool hover = ExportHover(item);
        bool active = *selected == i;
        if (hover && ExportPressed() && !active) {
            *selected = i;
            active = true;
            changed = true;
        }
        if (active) {
            ExportFillRR(item, 11.f, (Color){44, 45, 52, 255});
            ExportStrokeRR(item, 11.f, 1.f, (Color){58, 59, 67, 255});
        }
        float tw = ExportTextWidth(labels[i], fontSize);
        ExportText(labels[i], item.x + (item.width - tw) * .5f,
                   item.y + (item.height - fontSize) * .5f - 1.f,
                   fontSize, active ? (Color){242, 242, 244, 255} :
                   hover ? (Color){214, 215, 220, 255} : (Color){154, 156, 165, 255});
    }
    return changed;
}

static void ExportToggle(Rectangle row, const char *label, bool *value, float fontSize) {
    bool hover = ExportHover(row);
    if (hover && ExportPressed()) *value = !*value;
    ExportText(label, row.x + 4.f, row.y + (row.height - fontSize) * .5f - 1.f,
               fontSize, (Color){242, 242, 244, 255});
    Rectangle track = {row.x + row.width - 45.f, row.y + (row.height - 27.f) * .5f,
                       45.f, 27.f};
    ExportFillRR(track, 13.5f, *value ? (Color){59, 130, 246, 255} : (Color){58, 59, 66, 255});
    float knobX = *value ? track.x + 21.f : track.x + 3.f;
    ExportFillRR((Rectangle){knobX, track.y + 3.f, 21.f, 21.f}, 10.5f,
           (Color){255, 255, 255, 255});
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
    ExportPanelCard(card, "Format", I_MOUNTAIN);
    float x = card.x + 16.f * s;
    float y = card.y + 44.f * s;
    float w = card.width - 32.f * s;
    if (gExportTab == 0) {
        const char *const formats[] = {"PNG", "JPG", "WebP", "AVIF"};
        const char *const spaces[] = {"sRGB", "Display P3"};
        ExportSegmented((Rectangle){x, y, w, 42.f * s}, formats, 4,
                        &gExportImageFormat, 14.f * s);
        y += 50.f * s;
        ExportToggle((Rectangle){x, y, w, 34.f * s}, "Transparent background",
                     &gExportTransparent, 17.f * s);
        y += 42.f * s;
        ExportText("Color space", x, y, 14.f * s, (Color){154, 156, 165, 255});
        y += 24.f * s;
        ExportSegmented((Rectangle){x, y, w, 42.f * s}, spaces, 2,
                        &gExportColorSpace, 14.f * s);
        y += 50.f * s;
        ExportToggle((Rectangle){x, y, w, 34.f * s}, "Include metadata",
                     &gExportMetadata, 17.f * s);
    } else {
        const char *const formats[] = {"MP4", "WebM", "GIF"};
        const char *const fps[] = {"24", "30", "60"};
        ExportSegmented((Rectangle){x, y, w, 42.f * s}, formats, 3,
                        &gExportVideoFormat, 14.f * s);
        y += 50.f * s;
        ExportText("Frame rate (fps)", x, y, 14.f * s, (Color){154, 156, 165, 255});
        y += 24.f * s;
        ExportSegmented((Rectangle){x, y, w, 42.f * s}, fps, 3,
                        &gExportFpsIndex, 14.f * s);
        y += 50.f * s;
        ExportText("Quality", x, y, 14.f * s, (Color){154, 156, 165, 255});
        y += 24.f * s;
        ExportSegmented((Rectangle){x, y, w, 42.f * s}, gExportQualityLabels, 4,
                        &gExportQuality, 14.f * s);
        y += 50.f * s;
        ExportToggle((Rectangle){x, y, w, 34.f * s}, "Include audio",
                     &gExportAudio, 17.f * s);
    }
}

static void ExportDrawDimensionField(Rectangle field, const char *label,
                                     int value, bool isWidth, float s) {
    ExportFillRR(field, 10.f * s, (Color){30, 31, 36, 255});
    ExportStrokeRR(field, 10.f * s, 1.f, (Color){43, 44, 50, 255});
    ExportText(label, field.x + 11.f * s, field.y + 11.f * s, 12.f * s,
               (Color){143, 147, 157, 255});
    float valueX = field.x + 38.f * s;
    ExportText(TextFormat("%d", value), valueX, field.y + 7.f * s, 17.f * s,
               (Color){238, 239, 243, 255});
    float valueW = ExportTextWidth(TextFormat("%d", value), 17.f * s);
    ExportText("px", valueX + valueW + 4.f * s, field.y + 12.f * s, 12.f * s,
               (Color){143, 147, 157, 255});
    Rectangle up = {field.x + field.width - 25.f * s, field.y + 1.f * s,
                    21.f * s, 16.f * s};
    Rectangle down = {field.x + field.width - 25.f * s, field.y + 18.f * s,
                      21.f * s, 16.f * s};
    bool upHover = ExportHover(up), downHover = ExportHover(down);
    if (upHover) ExportFillRR(up, 5.f * s, (Color){49, 51, 58, 255});
    if (downHover) ExportFillRR(down, 5.f * s, (Color){49, 51, 58, 255});
    DrawIcon(I_CHEV_UP, (Rectangle){up.x + 5.f * s, up.y + 2.f * s, 11.f * s, 11.f * s},
             upHover ? (Color){242, 242, 244, 255} : (Color){154, 156, 165, 255}, 0.f);
    DrawIcon(I_CHEV_DN, (Rectangle){down.x + 5.f * s, down.y + 2.f * s, 11.f * s, 11.f * s},
             downHover ? (Color){242, 242, 244, 255} : (Color){154, 156, 165, 255}, 0.f);
    int step = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 10 : 1;
    if (upHover && ExportPressed()) ExportChangeDimension(isWidth, step);
    if (downHover && ExportPressed()) ExportChangeDimension(isWidth, -step);
}

static void ExportDrawSizeCard(Rectangle card, float s) {
    ExportPanelCard(card, "Size", I_SCALE);
    float x = card.x + 16.f * s;
    float y = card.y + 44.f * s;
    float w = card.width - 32.f * s;
    ExportSegmented((Rectangle){x, y, w, 42.f * s}, gExportPresetLabels, 5,
                    &gExportPreset, 13.f * s);
    if (gExportPreset < 4) ExportApplyPreset(gExportPreset);

    y += 50.f * s;
    float fieldGap = 5.f * s;
    float lockW = 32.f * s;
    float fieldW = (w - lockW - fieldGap * 2.f) * .5f;
    ExportDrawDimensionField((Rectangle){x, y, fieldW, 36.f * s}, "W",
                             gExportWidth, true, s);
    Rectangle lock = {x + fieldW + fieldGap, y + 2.f * s, lockW, 32.f * s};
    bool lockHover = ExportHover(lock);
    if (lockHover && ExportPressed()) gExportAspectLock = !gExportAspectLock;
    ExportFillRR(lock, 10.f * s, gExportAspectLock ? (Color){59, 130, 246, 38} :
                                                   (Color){0, 0, 0, 0});
    DrawIcon(I_LINK, (Rectangle){lock.x + 7.f * s, lock.y + 7.f * s, 18.f * s, 18.f * s},
             gExportAspectLock ? (Color){59, 130, 246, 255} : (Color){154, 156, 165, 255}, 0.f);
    ExportDrawDimensionField((Rectangle){x + fieldW + fieldGap * 2.f + lockW, y,
                                          fieldW, 36.f * s}, "H",
                             gExportHeight, false, s);
}

static void ExportCopyFolderPath(void) {
    ExportInitFolder();
    if (gExportFolder[0]) {
        SetClipboardText(gExportFolder);
        snprintf(gExportFeedback, sizeof(gExportFeedback), "Export folder path copied");
    } else {
        snprintf(gExportFeedback, sizeof(gExportFeedback), "Could not determine the export folder");
    }
}

static void ExportDrawFolderPath(const char *path, Rectangle area, float s) {
    char display[160];
    const char *value = (path && path[0]) ? path : "Default export folder unavailable";
    snprintf(display, sizeof(display), "%s", value);
    const float maxWidth = area.width;
    if (ExportTextWidth(display, 15.f * s) > maxWidth) {
        size_t length = strlen(display);
        while (length > 8) {
            const char *suffix = display + (length > 34 ? length - 34 : 0);
            char candidate[160];
            snprintf(candidate, sizeof(candidate), "…%s", suffix);
            if (ExportTextWidth(candidate, 15.f * s) <= maxWidth) {
                snprintf(display, sizeof(display), "%s", candidate);
                break;
            }
            length--;
            display[length] = '\0';
        }
    }
    ExportText(display, area.x, area.y, 15.f * s,
               (Color){154, 156, 165, 255});
}

static void ExportDrawSaveCard(Rectangle card, float s) {
    ExportPanelCard(card, "Save to", I_LIBRARY);
    ExportInitFolder();
    float x = card.x + 16.f * s;
    float y = card.y + 44.f * s;
    float w = card.width - 32.f * s;
    const char *ext = gExportTab == 0 ? gExportImageExts[gExportImageFormat] :
                                       gExportVideoExts[gExportVideoFormat];
    Rectangle filename = {x, y, w, 44.f * s};
    ExportFillRR(filename, 10.f * s, (Color){30, 31, 36, 255});
    ExportText(gExportName, filename.x + 14.f * s, filename.y + 12.f * s,
               17.f * s, (Color){236, 236, 240, 255});
    char extension[24];
    snprintf(extension, sizeof(extension), ".%s", ext);
    float extW = ExportTextWidth(extension, 17.f * s);
    ExportText(extension, filename.x + filename.width - extW - 14.f * s,
               filename.y + 12.f * s, 17.f * s, (Color){154, 156, 165, 255});

    y += 52.f * s;
    Rectangle folder = {x, y, w, 44.f * s};
    ExportFillRR(folder, 10.f * s, (Color){30, 31, 36, 255});
    DrawIcon(I_LIBRARY, (Rectangle){folder.x + 12.f * s, folder.y + 14.f * s,
                                     17.f * s, 17.f * s},
             (Color){154, 156, 165, 255}, 0.f);
    float copyW = 54.f * s;
    Rectangle copy = {folder.x + folder.width - copyW - 6.f * s,
                       folder.y + 6.f * s, copyW, 32.f * s};
    bool hover = ExportHover(copy);
    ExportFillRR(copy, 8.f * s, hover ? (Color){42, 43, 50, 255} : (Color){0, 0, 0, 0});
    ExportText("Copy", copy.x + 10.f * s, copy.y + 9.f * s, 14.f * s,
               hover ? (Color){242, 242, 244, 255} : (Color){154, 156, 165, 255});
    Rectangle pathArea = {folder.x + 39.f * s, folder.y + 14.f * s,
                          folder.width - 39.f * s - copyW - 18.f * s, 18.f * s};
    ExportDrawFolderPath(gExportFolder, pathArea, s);
    if (hover && ExportPressed()) ExportCopyFolderPath();
}

static void ExportDrawTabBar(Rectangle rect) {
    ExportFillRR(rect, 15.f, (Color){12, 13, 16, 255});
    ExportStrokeRR(rect, 15.f, 1.f, (Color){30, 31, 36, 255});
    const char *labels[] = {"Image", "Video"};
    const int icons[] = {I_MOUNTAIN, I_FILM};
    const float pad = 3.f;
    const float gap = 2.f;
    const float itemW = (rect.width - pad * 2.f - gap) * .5f;

    Rectangle pill = {rect.x + pad + gExportTabPill * (itemW + gap),
                      rect.y + pad, itemW, rect.height - pad * 2.f};
    ExportFillRR(pill, 12.f, (Color){44, 45, 52, 255});
    ExportStrokeRR(pill, 12.f, 1.f, (Color){58, 59, 67, 255});

    for (int i = 0; i < 2; i++) {
        Rectangle item = {rect.x + pad + i * (itemW + gap), rect.y + pad,
                          itemW, rect.height - pad * 2.f};
        bool hover = ExportHover(item);
        if (hover && ExportPressed()) ExportSetTab(i);
        bool selected = gExportTab == i;
        Color fg = selected ? (Color){242, 242, 244, 255} :
                   hover ? (Color){214, 215, 220, 255} : (Color){154, 156, 165, 255};
        float textSize = 14.f;
        float iconSize = 17.f;
        float tw = ExportTextWidth(labels[i], textSize);
        float groupW = iconSize + 8.f + tw;
        float groupX = item.x + (item.width - groupW) * .5f;
        DrawIcon(icons[i], (Rectangle){groupX, item.y + (item.height - iconSize) * .5f,
                                       iconSize, iconSize}, fg, 0.f);
        ExportText(labels[i], groupX + iconSize + 8.f,
                   item.y + (item.height - textSize) * .5f - 1.f, textSize, fg);
    }
}

static void ExportDrawHeader(Rectangle panel, float s, Rectangle *closeRect) {
    float pad = 20.f * s;
    DrawIcon(I_EXPORT, (Rectangle){panel.x + pad, panel.y + 23.f * s,
                                   19.f * s, 19.f * s},
             (Color){224, 227, 234, 255}, 0.f);
    ExportText("Export", panel.x + pad + 31.f * s, panel.y + 21.f * s,
               20.f * s, (Color){242, 242, 244, 255});
    *closeRect = (Rectangle){panel.x + panel.width - pad - 32.f * s,
                             panel.y + 16.f * s, 32.f * s, 32.f * s};
    bool hover = ExportHover(*closeRect);
    ExportFillRR(*closeRect, 10.f * s, hover ? (Color){40, 42, 49, 255} : (Color){28, 29, 34, 255});
    ExportStrokeRR(*closeRect, 10.f * s, 1.f, (Color){47, 49, 56, 255});
    DrawIcon(I_CLOSE, (Rectangle){closeRect->x + 8.f * s, closeRect->y + 8.f * s,
                                  16.f * s, 16.f * s},
             hover ? (Color){242, 242, 244, 255} : (Color){205, 207, 214, 255}, 0.f);
}

static void ExportDrawFooter(Rectangle footer, float s, double duration) {
    const float innerX = footer.x;
    const float innerW = footer.width;
    const char *summary = gExportFeedback[0] ? gExportFeedback : ExportSummary();
    ExportText(summary, innerX + 1.f * s, footer.y + 1.f * s,
               14.f * s, gExportFeedback[0] ? (Color){231, 171, 107, 255} :
                                              (Color){151, 155, 164, 255});

    bool hasVideoFormat = gExportTab == 1 && gExportVideoFormat == 0;
    bool canExport = hasVideoFormat && duration > 0.0 && ExportBackendAvailable();
    const char *buttonText = gExportTab == 0 ? "Image export coming soon" :
                             gExportVideoFormat != 0 ? "Format export coming soon" :
                             duration <= 0.0 ? "Add a clip to export" :
                             !ExportBackendAvailable() ? "Export backend unavailable" : "Export";
    Rectangle button = {innerX, footer.y + 27.f * s, innerW, 55.f * s};
    bool hover = canExport && ExportHover(button);
    ExportFillRR(button, 20.f * s, canExport ?
           (hover ? (Color){228, 230, 235, 255} : (Color){244, 244, 246, 255}) :
                    (Color){42, 43, 49, 255});
    ExportStrokeRR(button, 20.f * s, 1.f, canExport ? (Color){255, 255, 255, 255} :
                                                    (Color){61, 63, 70, 255});
    float iconW = 18.f * s;
    float textW = ExportTextWidth(buttonText, 18.f * s);
    float groupW = iconW + 8.f * s + textW;
    float groupX = button.x + (button.width - groupW) * .5f;
    DrawIcon(I_EXPORT, (Rectangle){groupX, button.y + 18.5f * s, iconW, iconW},
             canExport ? (Color){20, 21, 24, 255} : (Color){146, 149, 158, 255}, 0.f);
    ExportText(buttonText, groupX + iconW + 8.f * s, button.y + 17.f * s,
               18.f * s, canExport ? (Color){20, 21, 24, 255} : (Color){146, 149, 158, 255});

    if (hover && ExportPressed()) {
        bool ok = PlutoSubmitExport(gExportWidth, gExportHeight,
                                    gExportFpsValues[gExportFpsIndex],
                                    gExportQuality, gExportAudio,
                                    gExportFolder, gExportName);
        if (ok) {
            gExportPanelOpen = false;
            gExportFeedback[0] = 0;
        } else if (gBackendMessage[0]) {
            snprintf(gExportFeedback, sizeof(gExportFeedback), "%s", gBackendMessage);
        }
    }
}

static void DrawExportPanel(void) {
    if (gExportPanelT < .005f) return;

    const int screenW = GetScreenWidth();
    const int screenH = GetScreenHeight();
    /* Keep text/control scale tied to the available width, not window height.
       Short windows scroll vertically instead of shrinking every label. */
    float s = fminf(1.f, ((float)screenW - 16.f) / EXPORT_PANEL_W);
    s = ExportClamp(s, .75f, 1.f);
    float width = EXPORT_PANEL_W * s;
    float height = fminf(EXPORT_PANEL_H * s, (float)screenH - 16.f);
    float y = ((float)screenH - height) * .5f;
    float x = (float)screenW - width - 8.f + (1.f - gExportPanelT) * (width + 22.f);
    Rectangle panel = {x, y, width, height};
    Vector2 mouse = GetMousePosition();

    Color scrim = (Color){5, 6, 8, (unsigned char)(54.f * gExportPanelT)};
    ExportFillRR((Rectangle){0.f, 0.f, (float)screenW, (float)screenH}, 0.f, scrim);

    BeginScissorMode(0, 0, screenW, screenH);
    ExportFillRR((Rectangle){panel.x - 5.f * s, panel.y + 5.f * s,
                       panel.width, panel.height}, 16.f * s,
           (Color){0, 0, 0, (unsigned char)(90.f * gExportPanelT)});
    ExportFillRR(panel, 16.f * s, (Color){19, 20, 24, 255});
    ExportStrokeRR(panel, 16.f * s, 1.f * s, (Color){38, 39, 45, 255});

    Rectangle close;
    ExportDrawHeader(panel, s, &close);
    if (ExportHover(close) && ExportPressed()) gExportPanelOpen = false;

    const float pad = 20.f * s;
    const float innerX = panel.x + pad;
    const float innerW = panel.width - pad * 2.f;
    Rectangle tabs = {innerX, panel.y + 59.f * s, innerW, 42.f * s};
    ExportDrawTabBar(tabs);

    const float contentY = panel.y + 114.f * s;
    Rectangle content = {innerX, contentY, innerW,
                          fmaxf(24.f * s, panel.y + panel.height - pad - contentY)};
    const float formatH = gExportFormatHeight * s;
    const float sizeH = 148.f * s;
    const float saveH = 154.f * s;
    const float footerH = 84.f * s;
    const float gap = 14.f * s;
    const float totalContent = formatH + gap + sizeH + gap + saveH + gap + footerH;
    const float maxScroll = fmaxf(0.f, totalContent - content.height);

    if (ExportHover(content) && fabsf(gWheelDelta) > .001f)
        gExportScroll = ExportClamp(gExportScroll - gWheelDelta * 30.f * s, 0.f, maxScroll);
    else
        gExportScroll = ExportClamp(gExportScroll, 0.f, maxScroll);

    BeginScissorMode((int)content.x, (int)content.y,
                     (int)fmaxf(1.f, content.width), (int)fmaxf(1.f, content.height));
    float cardY = content.y - gExportScroll;
    float tabSlideX = gExportTabDir * (1.f - gExportTabE) * EXPORT_TAB_SLIDE_PX * s;
    Rectangle formatCard = {content.x + tabSlideX, cardY, content.width, formatH};
    Rectangle sizeCard = {content.x + tabSlideX, cardY + formatH + gap, content.width, sizeH};
    Rectangle saveCard = {content.x + tabSlideX, cardY + formatH + gap + sizeH + gap,
                          content.width, saveH};
    Rectangle footer = {content.x + tabSlideX, cardY + formatH + gap + sizeH + gap + saveH + gap,
                        content.width, footerH};

    ExportDrawFormatCard(formatCard, s);
    ExportDrawSizeCard(sizeCard, s);
    ExportDrawSaveCard(saveCard, s);
    ExportDrawFooter(footer, s, ExportTimelineDuration());
    EndScissorMode();

    if (maxScroll > 0.f) {
        float trackH = content.height;
        float thumbH = fmaxf(22.f * s, trackH * (content.height / totalContent));
        float thumbY = content.y + (trackH - thumbH) * (gExportScroll / maxScroll);
        ExportFillRR((Rectangle){panel.x + panel.width - 5.f * s, content.y,
                           2.f * s, trackH}, 1.f, (Color){38, 39, 45, 180});
        ExportFillRR((Rectangle){panel.x + panel.width - 5.f * s, thumbY,
                           2.f * s, thumbH}, 1.f, (Color){99, 102, 113, 220});
    }

    /* Don't treat the Export button's opening click as an outside dismissal. */
    if (gExportPanelOpen && gExportPanelT > .82f &&
        GetTime() - gExportPanelOpenedAt > .18 && ExportPressed() &&
        !CheckCollisionPointRec(mouse, panel))
        gExportPanelOpen = false;
    EndScissorMode();
}

#endif /* STELLA_EXPORT_PANEL_H */
