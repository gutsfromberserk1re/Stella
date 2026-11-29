/* Stella export drawer: native raylib overlay with a short right-to-left ease. */
#ifndef STELLA_EXPORT_PANEL_H
#define STELLA_EXPORT_PANEL_H

static float gExportPanelT;
static int gExportTab = 1;       /* 0 Image (not implemented), 1 Video */
static int gExportVideoFormat = 0; /* MP4 is the currently supported format */
static int gExportFpsIndex = 1;  /* 30 fps */
static int gExportQuality = 2;   /* High */
static bool gExportAudio = true;
static int gExportPreset = 0;    /* Original */
static int gExportWidth = 1920;
static int gExportHeight = 1080;
static bool gExportAspectLock = true;
static int ExportClampWidth(int v) { return v < 320 ? 320 : (v > 3840 ? 3840 : v); }
static int ExportClampHeight(int v) { return v < 180 ? 180 : (v > 2160 ? 2160 : v); }
static float ExportClamp(float v, float lo, float hi) { return fmaxf(lo, fminf(hi, v)); }

static void UpdateExportPanel(void) {
    float target = gExportPanelOpen ? 1.f : 0.f;
    float dt = ExportClamp(gDt, 0.f, .05f);
    /* ~180 ms to settle: quick, but still visibly eased rather than snapping. */
    float follow = 1.f - expf(-22.f * dt);
    gExportPanelT += (target - gExportPanelT) * follow;
    if (fabsf(target - gExportPanelT) < .001f) gExportPanelT = target;
    if (gExportPanelOpen && IsKeyPressed(KEY_ESCAPE)) gExportPanelOpen = false;
}

static bool ExportButton(Rectangle r, const char *label, bool selected, bool enabled, float fontSize) {
    Vector2 mouse = GetMousePosition();
    bool hover = enabled && CheckCollisionPointRec(mouse, r);
    Color fill = selected ? (Color){43, 48, 59, 255} :
                 hover ? (Color){38, 40, 46, 255} : (Color){25, 26, 30, 255};
    Color border = selected ? (Color){75, 111, 170, 255} : (Color){43, 45, 51, 255};
    if (!enabled) { fill = (Color){22, 23, 27, 255}; border = (Color){31, 32, 37, 255}; }
    FillRR(r, 9.f, fill);
    StrokeRR(r, 9.f, 1.f, border);
    float tw = TxtW(0, label, fontSize);
    TxtAt(0, label, r.x + (r.width - tw) * .5f, r.y + (r.height - fontSize) * .5f - 1.f,
          fontSize, !enabled ? (Color){91, 94, 103, 255} : selected ? (Color){243, 245, 249, 255} : (Color){184, 187, 195, 255});
    return hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);
}

static void ExportLabel(const char *text, float x, float y, float size, Color color) {
    TxtAt(0, text, x, y, size, color);
}

static void ExportCard(Rectangle r, const char *title) {
    FillRR(r, 15.f, (Color){23, 24, 28, 255});
    StrokeRR(r, 15.f, 1.f, (Color){37, 39, 45, 255});
    ExportLabel(title, r.x + 14.f, r.y + 12.f, 14.f, (Color){237, 238, 242, 255});
}

static void ExportApplyPreset(int preset) {
    static const int widths[]  = {1920, 3840, 1920, 1280};
    static const int heights[] = {1080, 2160, 1080, 720};
    if (preset >= 0 && preset < 4) {
        gExportPreset = preset;
        gExportWidth = widths[preset];
        gExportHeight = heights[preset];
    } else {
        gExportPreset = 4;
    }
}

static void ExportChangeDimension(bool width, int delta) {
    if (width) {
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

static void ExportFormatCard(Rectangle card, float s) {
    ExportCard(card, "Format");
    float x = card.x + 14.f * s;
    float y = card.y + 40.f * s;
    float gap = 7.f * s;
    float buttonW = (card.width - 28.f * s - gap * 2.f) / 3.f;
    if (gExportTab == 0) {
        ExportLabel("Still-image export is not available yet.", x, y + 8.f * s, 12.f * s,
                    (Color){174, 177, 186, 255});
        ExportLabel("Stella currently exports the timeline as MP4 video.", x, y + 30.f * s, 11.f * s,
                    (Color){126, 130, 140, 255});
        return;
    }

    ExportButton((Rectangle){x, y, buttonW, 31.f * s}, "MP4", true, true, 12.f * s);
    ExportButton((Rectangle){x + buttonW + gap, y, buttonW, 31.f * s}, "WebM", false, false, 12.f * s);
    ExportButton((Rectangle){x + 2.f * (buttonW + gap), y, buttonW, 31.f * s}, "GIF", false, false, 12.f * s);

    ExportLabel("Frame rate", x, y + 43.f * s, 11.f * s, (Color){147, 151, 160, 255});
    const char *fpsLabels[] = {"24 fps", "30 fps", "60 fps"};
    float fpsGap = 6.f * s;
    float fpsW = (card.width - 28.f * s - fpsGap * 2.f) / 3.f;
    for (int i = 0; i < 3; i++) {
        if (ExportButton((Rectangle){x + i * (fpsW + fpsGap), y + 59.f * s, fpsW, 29.f * s},
                         fpsLabels[i], gExportFpsIndex == i, true, 11.f * s))
            gExportFpsIndex = i;
    }

    ExportLabel("Quality", x, y + 96.f * s, 11.f * s, (Color){147, 151, 160, 255});
    const char *qualityLabels[] = {"Low", "Medium", "High", "Max"};
    float qGap = 5.f * s;
    float qW = (card.width - 28.f * s - qGap * 3.f) / 4.f;
    for (int i = 0; i < 4; i++) {
        if (ExportButton((Rectangle){x + i * (qW + qGap), y + 112.f * s, qW, 29.f * s},
                         qualityLabels[i], gExportQuality == i, true, 10.5f * s))
            gExportQuality = i;
    }

    Rectangle audioRow = {x, y + 151.f * s, card.width - 28.f * s, 24.f * s};
    ExportLabel("Include timeline audio", audioRow.x, audioRow.y + 4.f * s, 12.f * s,
                (Color){215, 217, 222, 255});
    Rectangle toggle = {audioRow.x + audioRow.width - 42.f * s, audioRow.y + 1.f * s,
                        40.f * s, 22.f * s};
    bool toggleHover = CheckCollisionPointRec(GetMousePosition(), toggle);
    FillRR(toggle, 11.f * s, gExportAudio ? (Color){59, 130, 246, 255} : (Color){58, 59, 66, 255});
    FillRR((Rectangle){gExportAudio ? toggle.x + 21.f * s : toggle.x + 2.f * s,
                       toggle.y + 2.f * s, 18.f * s, 18.f * s}, 9.f * s, (Color){245, 246, 248, 255});
    if (toggleHover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) gExportAudio = !gExportAudio;
}

static void ExportSizeCard(Rectangle card, float s) {
    ExportCard(card, "Size");
    float x = card.x + 14.f * s;
    float y = card.y + 39.f * s;
    const char *names[] = {"Original", "4K", "1080p", "720p", "Custom"};
    float gap = 4.f * s;
    float w = (card.width - 28.f * s - gap * 4.f) / 5.f;
    for (int i = 0; i < 5; i++) {
        bool selected = gExportPreset == i;
        if (ExportButton((Rectangle){x + i * (w + gap), y, w, 28.f * s}, names[i], selected,
                         i != 4 || selected, 9.5f * s)) {
            if (i < 4) ExportApplyPreset(i);
        }
    }

    float fieldY = y + 43.f * s;
    float fieldGap = 10.f * s;
    float fieldW = (card.width - 28.f * s - fieldGap) * .5f;
    const char *labels[] = {"W", "H"};
    int values[] = {gExportWidth, gExportHeight};
    for (int i = 0; i < 2; i++) {
        Rectangle field = {x + i * (fieldW + fieldGap), fieldY, fieldW, 43.f * s};
        FillRR(field, 9.f * s, (Color){30, 31, 36, 255});
        StrokeRR(field, 9.f * s, 1.f, (Color){43, 45, 52, 255});
        ExportLabel(labels[i], field.x + 10.f * s, field.y + 14.f * s, 10.f * s,
                    (Color){143, 147, 157, 255});
        ExportLabel(TextFormat("%d px", values[i]), field.x + 32.f * s, field.y + 12.f * s, 13.f * s,
                    (Color){238, 239, 243, 255});
        Rectangle minus = {field.x + field.width - 47.f * s, field.y + 7.f * s, 18.f * s, 29.f * s};
        Rectangle plus = {field.x + field.width - 25.f * s, field.y + 7.f * s, 18.f * s, 29.f * s};
        bool minusHover = CheckCollisionPointRec(GetMousePosition(), minus);
        bool plusHover = CheckCollisionPointRec(GetMousePosition(), plus);
        FillRR(minus, 6.f * s, minusHover ? (Color){50, 52, 60, 255} : (Color){39, 40, 46, 255});
        FillRR(plus, 6.f * s, plusHover ? (Color){50, 52, 60, 255} : (Color){39, 40, 46, 255});
        ExportLabel("−", minus.x + 5.f * s, minus.y + 5.f * s, 12.f * s, (Color){224, 226, 231, 255});
        ExportLabel("+", plus.x + 5.f * s, plus.y + 5.f * s, 12.f * s, (Color){224, 226, 231, 255});
        if (minusHover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) ExportChangeDimension(i == 0, -10);
        if (plusHover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) ExportChangeDimension(i == 0, 10);
    }

    Rectangle lock = {x, fieldY + 51.f * s, card.width - 28.f * s, 22.f * s};
    bool lockHover = CheckCollisionPointRec(GetMousePosition(), lock);
    ExportLabel(gExportAspectLock ? "Aspect ratio locked" : "Aspect ratio unlocked",
                lock.x, lock.y + 3.f * s, 11.f * s, (Color){157, 161, 170, 255});
    Rectangle lockTrack = {lock.x + lock.width - 40.f * s, lock.y, 40.f * s, 21.f * s};
    FillRR(lockTrack, 10.f * s, gExportAspectLock ? (Color){59, 130, 246, 255} : (Color){58, 59, 66, 255});
    FillRR((Rectangle){gExportAspectLock ? lockTrack.x + 21.f * s : lockTrack.x + 2.f * s,
                       lockTrack.y + 2.f * s, 17.f * s, 17.f * s}, 8.f * s, (Color){245, 246, 248, 255});
    if (lockHover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) gExportAspectLock = !gExportAspectLock;
}

static void ExportSaveCard(Rectangle card, float s) {
    ExportCard(card, "Save to");
    float x = card.x + 14.f * s;
    float y = card.y + 39.f * s;
    Rectangle file = {x, y, card.width - 28.f * s, 34.f * s};
    FillRR(file, 8.f * s, (Color){30, 31, 36, 255});
    ExportLabel("Stella_Export.mp4", file.x + 10.f * s, file.y + 9.f * s, 12.f * s,
                (Color){221, 223, 229, 255});
    ExportLabel("Choose the destination when you export", x, y + 43.f * s, 10.5f * s,
                (Color){132, 136, 146, 255});
}

static void DrawExportPanel(void) {
    if (gExportPanelT < .005f) return;

    const int screenW = GetScreenWidth();
    const int screenH = GetScreenHeight();
    const float s = ExportClamp(fminf(1.f, (screenH - 60.f) / 760.f), .82f, 1.f);
    const float width = fminf(430.f * s, (float)screenW - 16.f);
    const float height = (float)screenH - 16.f;
    const float x = (float)screenW - width - 8.f + (1.f - gExportPanelT) * (width + 22.f);
    const float y = 8.f;
    Rectangle panel = {x, y, width, height};
    Vector2 mouse = GetMousePosition();

    /* A soft scrim makes the drawer feel modal without replacing the editor. */
    FillRR((Rectangle){0, 0, (float)screenW, (float)screenH}, 0.f,
           (Color){5, 6, 8, (unsigned char)(54.f * gExportPanelT)});

    BeginScissorMode(0, 0, screenW, screenH);
    FillRR((Rectangle){panel.x - 5.f * s, panel.y + 5.f * s, panel.width, panel.height},
           18.f * s, (Color){0, 0, 0, (unsigned char)(90.f * gExportPanelT)});
    FillRR(panel, 18.f * s, (Color){19, 20, 24, 255});
    StrokeRR(panel, 18.f * s, 1.f * s, (Color){42, 44, 50, 255});

    const float pad = 17.f * s;
    Rectangle close = {panel.x + panel.width - pad - 32.f * s, panel.y + 15.f * s, 32.f * s, 32.f * s};
    bool closeHover = CheckCollisionPointRec(mouse, close);
    FillRR(close, 9.f * s, closeHover ? (Color){40, 42, 49, 255} : (Color){28, 29, 34, 255});
    StrokeRR(close, 9.f * s, 1.f, (Color){47, 49, 56, 255});
    DrawIcon(I_CLOSE, (Rectangle){close.x + 8.f * s, close.y + 8.f * s, 16.f * s, 16.f * s},
             (Color){205, 207, 214, 255}, 0.f);
    DrawIcon(I_EXPORT, (Rectangle){panel.x + pad, panel.y + 19.f * s, 22.f * s, 22.f * s},
             (Color){224, 227, 234, 255}, 0.f);
    ExportLabel("Export", panel.x + pad + 31.f * s, panel.y + 19.f * s, 19.f * s,
                (Color){242, 243, 246, 255});

    Rectangle tabs = {panel.x + pad, panel.y + 59.f * s, panel.width - pad * 2.f, 39.f * s};
    FillRR(tabs, 11.f * s, (Color){12, 13, 16, 255});
    const char *tabNames[] = {"Image", "Video"};
    for (int i = 0; i < 2; i++) {
        Rectangle tab = {tabs.x + 4.f * s + i * (tabs.width - 8.f * s) * .5f,
                         tabs.y + 4.f * s, (tabs.width - 8.f * s) * .5f - 2.f * s, tabs.height - 8.f * s};
        if (ExportButton(tab, tabNames[i], gExportTab == i, true, 12.f * s)) gExportTab = i;
    }

    float innerX = panel.x + pad;
    float innerW = panel.width - pad * 2.f;
    float fmtY = panel.y + 109.f * s;
    Rectangle fmtCard = {innerX, fmtY, innerW, 218.f * s};
    Rectangle sizeCard = {innerX, fmtY + 228.f * s, innerW, 164.f * s};
    Rectangle saveCard = {innerX, fmtY + 402.f * s, innerW, 91.f * s};
    ExportFormatCard(fmtCard, s);
    ExportSizeCard(sizeCard, s);
    ExportSaveCard(saveCard, s);

    float footerY = panel.y + panel.height - 90.f * s;
    DrawLineEx((Vector2){innerX, footerY - 11.f * s}, (Vector2){innerX + innerW, footerY - 11.f * s},
               1.f, (Color){40, 42, 48, 255});
    double duration = ExportTimelineDuration();
    int mins = (int)(duration / 60.0), secs = (int)duration % 60;
    int fpsValues[] = {24, 30, 60};
    const char *summary = TextFormat("%d × %d  ·  MP4  ·  %d fps  ·  %02d:%02d",
                                     gExportWidth, gExportHeight, fpsValues[gExportFpsIndex], mins, secs);
    ExportLabel(summary, innerX + 1.f * s, footerY - 1.f * s, 11.f * s,
                (Color){151, 155, 164, 255});
    Rectangle exportBtn = {innerX, footerY + 20.f * s, innerW, 51.f * s};
    bool canExport = gExportTab == 1 && gExportVideoFormat == 0 && duration > 0.0;
    bool exportHover = canExport && CheckCollisionPointRec(mouse, exportBtn);
    FillRR(exportBtn, 14.f * s, canExport ? (exportHover ? (Color){228, 230, 235, 255} : (Color){244, 244, 246, 255}) : (Color){49, 50, 56, 255});
    StrokeRR(exportBtn, 14.f * s, 1.f, canExport ? (Color){255, 255, 255, 255} : (Color){61, 63, 70, 255});
    const char *buttonText = gExportTab == 0 ? "Image export coming soon" : duration <= 0.0 ? "Add a clip to export" : "Export video";
    float buttonTextW = TxtW(0, buttonText, 14.f * s);
    ExportLabel(buttonText, exportBtn.x + (exportBtn.width - buttonTextW) * .5f,
                exportBtn.y + 17.f * s, 14.f * s,
                canExport ? (Color){20, 21, 24, 255} : (Color){146, 149, 158, 255});

    if (closeHover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) gExportPanelOpen = false;
    if (exportHover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (PlutoSubmitExport(gExportWidth, gExportHeight, fpsValues[gExportFpsIndex],
                              gExportQuality, gExportAudio)) {
            gExportPanelOpen = false;
        }
    }

    /* Clicking outside closes the drawer. Ignore the opening click and the
       first short part of the slide so a moving panel cannot dismiss itself. */
    if (gExportPanelOpen && gExportPanelT > .82f &&
        GetTime() - gExportPanelOpenedAt > .18 &&
        IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !CheckCollisionPointRec(mouse, panel))
        gExportPanelOpen = false;
    EndScissorMode();
}

#endif /* STELLA_EXPORT_PANEL_H */
