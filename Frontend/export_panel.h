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
    return value < 320 ? 320 : value > 3840 ? 3840 : value;
}
static int ExportClampHeight(int value) {
    return value < 180 ? 180 : value > 2160 ? 2160 : value;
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

static void UpdateExportPanel(void) {
    float target = gExportPanelOpen ? 1.f : 0.f;
    float dt = ExportClamp(gDt, 0.f, .05f);
    /* Responsive ease-out: visually settles in about 0.2 seconds. */
    float follow = 1.f - expf(-22.f * dt);
    gExportPanelT += (target - gExportPanelT) * follow;
    if (fabsf(target - gExportPanelT) < .001f) gExportPanelT = target;
    if (gExportPanelOpen && IsKeyPressed(KEY_ESCAPE)) gExportPanelOpen = false;
}

static void ExportPanelCard(Rectangle rect, const char *title, int icon) {
    FillRR(rect, 15.f, (Color){26, 27, 32, 255});
    StrokeRR(rect, 15.f, 1.f, (Color){35, 36, 42, 255});
    DrawIcon(icon, (Rectangle){rect.x + 14.f, rect.y + 12.f, 18.f, 18.f},
             (Color){154, 156, 165, 255}, 0.f);
    ExportText(title, rect.x + 40.f, rect.y + 12.f, 15.f,
               (Color){242, 242, 244, 255});
}

/* Same inset segmented control used by the supplied panel's Clay component. */
static bool ExportSegmented(Rectangle rect, const char *const *labels, int count,
                            int *selected, float fontSize) {
    FillRR(rect, 14.f, (Color){14, 15, 18, 255});
    StrokeRR(rect, 14.f, 1.f, (Color){32, 33, 38, 255});
    float inset = 4.f;
    float gap = 2.f;
    float itemW = (rect.width - inset * 2.f - gap * (count - 1)) / count;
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
            FillRR(item, 10.f, (Color){38, 39, 45, 255});
            StrokeRR(item, 10.f, 1.f, (Color){48, 49, 56, 255});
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
    ExportText(label, row.x, row.y + (row.height - fontSize) * .5f - 1.f,
               fontSize, (Color){201, 202, 208, 255});
    Rectangle track = {row.x + row.width - 44.f, row.y + (row.height - 26.f) * .5f,
                       44.f, 26.f};
    bool hover = ExportHover(row);
    if (hover && ExportPressed()) *value = !*value;
    FillRR(track, 13.f, *value ? (Color){59, 130, 246, 255} : (Color){58, 59, 66, 255});
    float knobX = *value ? track.x + 21.f : track.x + 3.f;
    FillRR((Rectangle){knobX, track.y + 3.f, 20.f, 20.f}, 10.f,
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
    float x = card.x + 14.f * s;
    float y = card.y + 42.f * s;
    float w = card.width - 28.f * s;
    if (gExportTab == 0) {
        const char *const formats[] = {"PNG", "JPG", "WebP", "AVIF"};
        ExportSegmented((Rectangle){x, y, w, 32.f * s}, formats, 4,
                        &gExportImageFormat, 12.f * s);
        y += 38.f * s;
        ExportToggle((Rectangle){x, y, w, 24.f * s}, "Transparent background",
                     &gExportTransparent, 13.f * s);
        y += 31.f * s;
        ExportText("Color space", x, y, 12.f * s, (Color){154, 156, 165, 255});
        y += 16.f * s;
        const char *const spaces[] = {"sRGB", "Display P3"};
        ExportSegmented((Rectangle){x, y, w, 30.f * s}, spaces, 2,
                        &gExportColorSpace, 12.f * s);
        y += 35.f * s;
        ExportToggle((Rectangle){x, y, w, 24.f * s}, "Include metadata",
                     &gExportMetadata, 13.f * s);
    } else {
        const char *const formats[] = {"MP4", "WebM", "GIF"};
        ExportSegmented((Rectangle){x, y, w, 32.f * s}, formats, 3,
                        &gExportVideoFormat, 12.f * s);
        y += 38.f * s;
        ExportText("Frame rate (fps)", x, y, 12.f * s, (Color){154, 156, 165, 255});
        y += 16.f * s;
        const char *const fps[] = {"24", "30", "60"};
        ExportSegmented((Rectangle){x, y, w, 30.f * s}, fps, 3,
                        &gExportFpsIndex, 12.f * s);
        y += 36.f * s;
        ExportText("Quality", x, y, 12.f * s, (Color){154, 156, 165, 255});
        y += 16.f * s;
        ExportSegmented((Rectangle){x, y, w, 30.f * s}, gExportQualityLabels, 4,
                        &gExportQuality, 11.f * s);
        y += 36.f * s;
        ExportToggle((Rectangle){x, y, w, 24.f * s}, "Include audio",
                     &gExportAudio, 13.f * s);
    }
}

static void ExportDrawDimensionField(Rectangle field, const char *label,
                                     int value, bool isWidth, float s) {
    FillRR(field, 10.f * s, (Color){30, 31, 36, 255});
    StrokeRR(field, 10.f * s, 1.f, (Color){43, 44, 50, 255});
    ExportText(label, field.x + 10.f * s, field.y + 14.f * s, 11.f * s,
               (Color){143, 147, 157, 255});
    float valueX = field.x + 35.f * s;
    ExportText(TextFormat("%d", value), valueX, field.y + 11.f * s, 15.f * s,
               (Color){238, 239, 243, 255});
    float valueW = ExportTextWidth(TextFormat("%d", value), 15.f * s);
    ExportText("px", valueX + valueW + 3.f * s, field.y + 15.f * s, 10.f * s,
               (Color){143, 147, 157, 255});
    Rectangle up = {field.x + field.width - 25.f * s, field.y + 4.f * s,
                    20.f * s, 17.f * s};
    Rectangle down = {field.x + field.width - 25.f * s, field.y + 22.f * s,
                      20.f * s, 17.f * s};
    bool upHover = ExportHover(up), downHover = ExportHover(down);
    if (upHover) FillRR(up, 5.f * s, (Color){49, 51, 58, 255});
    if (downHover) FillRR(down, 5.f * s, (Color){49, 51, 58, 255});
    DrawIcon(I_CHEV_UP, (Rectangle){up.x + 5.f * s, up.y + 2.f * s, 10.f * s, 10.f * s},
             upHover ? (Color){242, 242, 244, 255} : (Color){154, 156, 165, 255}, 0.f);
    DrawIcon(I_CHEV_DN, (Rectangle){down.x + 5.f * s, down.y + 2.f * s, 10.f * s, 10.f * s},
             downHover ? (Color){242, 242, 244, 255} : (Color){154, 156, 165, 255}, 0.f);
    int step = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 10 : 1;
    if (upHover && ExportPressed()) ExportChangeDimension(isWidth, step);
    if (downHover && ExportPressed()) ExportChangeDimension(isWidth, -step);
}

static void ExportDrawSizeCard(Rectangle card, float s) {
    ExportPanelCard(card, "Size", I_SCALE);
    float x = card.x + 14.f * s;
    float y = card.y + 41.f * s;
    float w = card.width - 28.f * s;
    ExportSegmented((Rectangle){x, y, w, 34.f * s}, gExportPresetLabels, 5,
                    &gExportPreset, 9.5f * s);
    if (gExportPreset < 4) ExportApplyPreset(gExportPreset);

    y += 44.f * s;
    float fieldGap = 7.f * s;
    float lockW = 34.f * s;
    float fieldW = (w - lockW - fieldGap * 2.f) * .5f;
    ExportDrawDimensionField((Rectangle){x, y, fieldW, 43.f * s}, "W",
                             gExportWidth, true, s);
    Rectangle lock = {x + fieldW + fieldGap, y + 2.f * s, lockW, 39.f * s};
    bool lockHover = ExportHover(lock);
    if (lockHover && ExportPressed()) gExportAspectLock = !gExportAspectLock;
    FillRR(lock, 10.f * s, lockHover ? (Color){39, 42, 50, 255} : (Color){29, 30, 35, 255});
    StrokeRR(lock, 10.f * s, 1.f, gExportAspectLock ? (Color){69, 111, 183, 255} : (Color){43, 45, 52, 255});
    DrawIcon(I_LINK, (Rectangle){lock.x + 9.f * s, lock.y + 10.f * s, 16.f * s, 16.f * s},
             gExportAspectLock ? (Color){76, 145, 255, 255} : (Color){154, 156, 165, 255}, 0.f);
    ExportDrawDimensionField((Rectangle){x + fieldW + fieldGap * 2.f + lockW, y,
                                          fieldW, 43.f * s}, "H",
                             gExportHeight, false, s);
    ExportText(gExportAspectLock ? "Aspect ratio locked" : "Aspect ratio unlocked",
               x, y + 49.f * s, 11.f * s, (Color){154, 156, 165, 255});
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
    const float maxWidth = area.width;
    if (ExportTextWidth(display, 12.f * s) > maxWidth) {
        size_t length = strlen(display);
        while (length > 8) {
            const char *suffix = display + (length > 34 ? length - 34 : 0);
            char candidate[160];
            snprintf(candidate, sizeof(candidate), "…%s", suffix);
            if (ExportTextWidth(candidate, 12.f * s) <= maxWidth) {
                snprintf(display, sizeof(display), "%s", candidate);
                break;
            }
            length--;
            display[length] = '\0';
        }
    }
    ExportText(display, area.x, area.y, 12.f * s,
               (Color){154, 156, 165, 255});
}

static void ExportDrawSaveCard(Rectangle card, float s) {
    ExportPanelCard(card, "Save to", I_LIBRARY);
    float x = card.x + 14.f * s;
    float y = card.y + 41.f * s;
    float w = card.width - 28.f * s;
    const char *ext = gExportTab == 0 ? gExportImageExts[gExportImageFormat] :
                                       gExportVideoExts[gExportVideoFormat];
    Rectangle filename = {x, y, w, 43.f * s};
    FillRR(filename, 10.f * s, (Color){30, 31, 36, 255});
    ExportText(gExportName, filename.x + 13.f * s, filename.y + 13.f * s,
               13.f * s, (Color){236, 236, 240, 255});
    char extension[24];
    snprintf(extension, sizeof(extension), ".%s", ext);
    float extW = ExportTextWidth(extension, 13.f * s);
    ExportText(extension, filename.x + filename.width - extW - 13.f * s,
               filename.y + 13.f * s, 13.f * s, (Color){154, 156, 165, 255});

    y += 51.f * s;
    Rectangle folder = {x, y, w, 43.f * s};
    FillRR(folder, 10.f * s, (Color){30, 31, 36, 255});
    DrawIcon(I_LIBRARY, (Rectangle){folder.x + 11.f * s, folder.y + 13.f * s,
                                     17.f * s, 17.f * s},
             (Color){154, 156, 165, 255}, 0.f);
    float changeW = 59.f * s;
    Rectangle change = {folder.x + folder.width - changeW - 6.f * s,
                         folder.y + 6.f * s, changeW, 31.f * s};
    bool hover = ExportHover(change);
    FillRR(change, 8.f * s, hover ? (Color){42, 43, 50, 255} : (Color){0, 0, 0, 0});
    ExportText("Change", change.x + 9.f * s, change.y + 9.f * s, 11.f * s,
               hover ? (Color){242, 242, 244, 255} : (Color){154, 156, 165, 255});
    Rectangle pathArea = {folder.x + 37.f * s, folder.y + 14.f * s,
                          folder.width - 37.f * s - changeW - 18.f * s, 17.f * s};
    ExportDrawFolderPath(gExportFolder, pathArea, s);
    if (hover && ExportPressed()) ExportPickFolder();
}

static void ExportDrawTabBar(Rectangle rect) {
    FillRR(rect, 15.f, (Color){14, 15, 18, 255});
    StrokeRR(rect, 15.f, 1.f, (Color){32, 33, 38, 255});
    const char *labels[] = {"Image", "Video"};
    const int icons[] = {I_MOUNTAIN, I_FILM};
    float pad = 6.f;
    float gap = 4.f;
    float w = (rect.width - pad * 2.f - gap) * .5f;
    for (int i = 0; i < 2; i++) {
        Rectangle item = {rect.x + pad + i * (w + gap), rect.y + pad,
                          w, rect.height - pad * 2.f};
        bool hover = ExportHover(item);
        bool selected = gExportTab == i;
        if (hover && ExportPressed()) {
            gExportTab = i;
            gExportScroll = 0.f;
            gExportFeedback[0] = 0;
        }
        if (selected) {
            FillRR(item, 11.f, (Color){38, 39, 45, 255});
            StrokeRR(item, 11.f, 1.f, (Color){48, 49, 56, 255});
        }
        Color fg = selected ? (Color){242, 242, 244, 255} :
                   hover ? (Color){214, 215, 220, 255} : (Color){154, 156, 165, 255};
        float tw = ExportTextWidth(labels[i], 13.f);
        float groupW = 17.f + 7.f + tw;
        float groupX = item.x + (item.width - groupW) * .5f;
        DrawIcon(icons[i], (Rectangle){groupX, item.y + (item.height - 17.f) * .5f,
                                       17.f, 17.f}, fg, 0.f);
        ExportText(labels[i], groupX + 24.f,
                   item.y + (item.height - 13.f) * .5f - 1.f, 13.f, fg);
    }
}

static void ExportDrawHeader(Rectangle panel, float s, Rectangle *closeRect) {
    float pad = 17.f * s;
    DrawIcon(I_EXPORT, (Rectangle){panel.x + pad, panel.y + 18.f * s,
                                   21.f * s, 21.f * s},
             (Color){224, 227, 234, 255}, 0.f);
    ExportText("Export", panel.x + pad + 31.f * s, panel.y + 17.f * s,
               20.f * s, (Color){242, 242, 244, 255});
    *closeRect = (Rectangle){panel.x + panel.width - pad - 36.f * s,
                             panel.y + 12.f * s, 36.f * s, 36.f * s};
    bool hover = ExportHover(*closeRect);
    FillRR(*closeRect, 10.f * s, hover ? (Color){40, 42, 49, 255} : (Color){28, 29, 34, 255});
    StrokeRR(*closeRect, 10.f * s, 1.f, (Color){47, 49, 56, 255});
    DrawIcon(I_CLOSE, (Rectangle){closeRect->x + 9.f * s, closeRect->y + 9.f * s,
                                  18.f * s, 18.f * s},
             hover ? (Color){242, 242, 244, 255} : (Color){205, 207, 214, 255}, 0.f);
}

static void ExportDrawFooter(Rectangle panel, float s, float innerX, float innerW,
                             float footerY, double duration) {
    DrawLineEx((Vector2){innerX, footerY - 11.f * s},
               (Vector2){innerX + innerW, footerY - 11.f * s},
               1.f, (Color){40, 42, 48, 255});
    ExportText(ExportSummary(), innerX + 1.f * s, footerY - 1.f * s,
               11.5f * s, (Color){151, 155, 164, 255});

    bool hasVideoFormat = gExportTab == 1 && gExportVideoFormat == 0;
    bool canExport = hasVideoFormat && duration > 0.0 && ExportBackendAvailable();
    const char *buttonText = gExportTab == 0 ? "Image export coming soon" :
                             gExportVideoFormat != 0 ? "Format export coming soon" :
                             duration <= 0.0 ? "Add a clip to export" :
                             !ExportBackendAvailable() ? "Export backend unavailable" : "Export";
    Rectangle button = {innerX, footerY + 20.f * s, innerW, 51.f * s};
    bool hover = canExport && ExportHover(button);
    FillRR(button, 16.f * s, canExport ?
           (hover ? (Color){228, 230, 235, 255} : (Color){244, 244, 246, 255}) :
                    (Color){42, 43, 49, 255});
    StrokeRR(button, 16.f * s, 1.f, canExport ? (Color){255, 255, 255, 255} :
                                                    (Color){61, 63, 70, 255});
    float iconW = 18.f * s;
    float textW = ExportTextWidth(buttonText, 15.f * s);
    float groupW = iconW + 9.f * s + textW;
    float groupX = button.x + (button.width - groupW) * .5f;
    DrawIcon(I_EXPORT, (Rectangle){groupX, button.y + 16.f * s, iconW, iconW},
             canExport ? (Color){20, 21, 24, 255} : (Color){146, 149, 158, 255}, 0.f);
    ExportText(buttonText, groupX + iconW + 9.f * s, button.y + 17.f * s,
               15.f * s, canExport ? (Color){20, 21, 24, 255} : (Color){146, 149, 158, 255});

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
    if (gExportFeedback[0]) {
        ExportText(gExportFeedback, innerX + 1.f * s, footerY - 25.f * s,
                   10.5f * s, (Color){231, 171, 107, 255});
    }
    (void)panel;
}

static void DrawExportPanel(void) {
    if (gExportPanelT < .005f) return;

    int screenW = GetScreenWidth();
    int screenH = GetScreenHeight();
    float s = ExportClamp(fminf(1.f, ((float)screenH - 60.f) / 760.f), .78f, 1.f);
    float width = fminf(430.f * s, (float)screenW - 16.f);
    float height = (float)screenH - 16.f;
    float x = (float)screenW - width - 8.f + (1.f - gExportPanelT) * (width + 22.f);
    float y = 8.f;
    Rectangle panel = {x, y, width, height};
    Vector2 mouse = GetMousePosition();
    Color scrim = (Color){5, 6, 8, (unsigned char)(54.f * gExportPanelT)};
    FillRR((Rectangle){0.f, 0.f, (float)screenW, (float)screenH}, 0.f, scrim);

    BeginScissorMode(0, 0, screenW, screenH);
    FillRR((Rectangle){panel.x - 5.f * s, panel.y + 5.f * s,
                       panel.width, panel.height}, 18.f * s,
           (Color){0, 0, 0, (unsigned char)(90.f * gExportPanelT)});
    FillRR(panel, 18.f * s, (Color){19, 20, 24, 255});
    StrokeRR(panel, 18.f * s, 1.f * s, (Color){42, 44, 50, 255});

    Rectangle close;
    ExportDrawHeader(panel, s, &close);
    if (ExportHover(close) && ExportPressed()) gExportPanelOpen = false;

    float pad = 17.f * s;
    float innerX = panel.x + pad;
    float innerW = panel.width - pad * 2.f;
    Rectangle tabs = {innerX, panel.y + 59.f * s, innerW, 43.f * s};
    ExportDrawTabBar(tabs);

    float contentY = panel.y + 111.f * s;
    float footerY = panel.y + panel.height - 90.f * s;
    Rectangle content = {innerX, contentY, innerW,
                          fmaxf(40.f * s, footerY - contentY - 13.f * s)};
    float formatH = 224.f * s;
    float sizeH = 166.f * s;
    float saveH = 143.f * s;
    float gap = 12.f * s;
    float totalContent = formatH + gap + sizeH + gap + saveH;
    float maxScroll = fmaxf(0.f, totalContent - content.height);
    if (ExportHover(content) && fabsf(gWheelDelta) > .001f)
        gExportScroll = ExportClamp(gExportScroll - gWheelDelta * 36.f * s, 0.f, maxScroll);
    else
        gExportScroll = ExportClamp(gExportScroll, 0.f, maxScroll);

    BeginScissorMode((int)content.x, (int)content.y,
                     (int)fmaxf(1.f, content.width), (int)fmaxf(1.f, content.height));
    float cardY = content.y - gExportScroll;
    Rectangle formatCard = {content.x, cardY, content.width, formatH};
    Rectangle sizeCard = {content.x, cardY + formatH + gap, content.width, sizeH};
    Rectangle saveCard = {content.x, cardY + formatH + gap + sizeH + gap,
                          content.width, saveH};
    ExportDrawFormatCard(formatCard, s);
    ExportDrawSizeCard(sizeCard, s);
    ExportDrawSaveCard(saveCard, s);
    EndScissorMode();

    if (maxScroll > 0.f) {
        float trackH = content.height;
        float thumbH = fmaxf(24.f * s, trackH * (content.height / totalContent));
        float thumbY = content.y + (trackH - thumbH) * (gExportScroll / maxScroll);
        FillRR((Rectangle){panel.x + panel.width - 5.f * s, content.y,
                           2.f * s, trackH}, 1.f, (Color){38, 39, 45, 180});
        FillRR((Rectangle){panel.x + panel.width - 5.f * s, thumbY,
                           2.f * s, thumbH}, 1.f, (Color){99, 102, 113, 220});
    }

    double duration = ExportTimelineDuration();
    ExportDrawFooter(panel, s, innerX, innerW, footerY, duration);

    /* Outside-click dismissal is delayed until the drawer has settled so the
       opening click cannot instantly close it. */
    if (gExportPanelOpen && gExportPanelT > .82f &&
        GetTime() - gExportPanelOpenedAt > .18 && ExportPressed() &&
        !CheckCollisionPointRec(mouse, panel))
        gExportPanelOpen = false;
    EndScissorMode();
}

#endif /* STELLA_EXPORT_PANEL_H */
