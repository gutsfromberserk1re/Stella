/* Stella export drawer - native raylib drawing, docked to the right edge.
   Needs export_fonts.h beside this file. */
#ifndef STELLA_EXPORT_PANEL_H
#define STELLA_EXPORT_PANEL_H

#include <math.h>
#include "export_fonts.h"

#define EXPORT_PANEL_W 396.f
#define EXPORT_PANEL_H 815.f               /* design height of all content */
#ifndef EXPORT_PANEL_TOP
#define EXPORT_PANEL_TOP 48.f              /* starts below the 48 px top bar */
#endif
#define EXPORT_TAB_SLIDE_SECS .24f
#define EXPORT_TAB_SLIDE_PX 36.f
#define EXPORT_PILL_SECS .24f
#define EXPORT_FORMAT_H_IMAGE 250.f
#define EXPORT_FORMAT_H_VIDEO 283.f

static float gExportPanelT;
static float gExportScroll;
static int gExportTab = 1;                 /* 0 Image, 1 Video */
static int gExportTabDir = 1;
static float gExportTabT = 1.f, gExportTabE = 1.f;
static float gExportFormatHeight = EXPORT_FORMAT_H_VIDEO;
static float gExportFormatHeightFrom = EXPORT_FORMAT_H_VIDEO;
static float gExportFormatHeightTo = EXPORT_FORMAT_H_VIDEO;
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

/* ---- animation ---------------------------------------------------------- */
typedef struct { float from, to, t, value; bool ready; } ExportAnim;

static ExportAnim gAnimTab, gAnimImageFormat, gAnimSpace, gAnimVideoFormat,
                  gAnimFps, gAnimQuality, gAnimPreset, gAnimTransparent,
                  gAnimMetadata, gAnimAudio, gAnimLock, gAnimPress;

static float ExportClamp(float value, float low, float high) {
    return value < low ? low : value > high ? high : value;
}
static float ExportEaseOut(float t) {
    float u = 1.f - ExportClamp(t, 0.f, 1.f);
    return 1.f - u * u * u * u;
}
/* Quartic ease-out toward target; retargets smoothly from the current value. */
static float ExportAnimate(ExportAnim *a, float target) {
    if (!a->ready) {
        a->ready = true;
        a->from = a->to = a->value = target;
        a->t = 1.f;
    }
    if (a->to != target) { a->from = a->value; a->to = target; a->t = 0.f; }
    a->t = fminf(1.f, a->t + ExportClamp(gDt, 0.f, 1.f / 30.f) / EXPORT_PILL_SECS);
    a->value = a->from + (a->to - a->from) * ExportEaseOut(a->t);
    return a->value;
}
static Color ExportMix(Color a, Color b, float t) {
    t = ExportClamp(t, 0.f, 1.f);
    return (Color){(unsigned char)(a.r + (b.r - a.r) * t),
                   (unsigned char)(a.g + (b.g - a.g) * t),
                   (unsigned char)(a.b + (b.b - a.b) * t),
                   (unsigned char)(a.a + (b.a - a.a) * t)};
}

#define EXPORT_C_PANEL  (Color){22, 23, 26, 255}
#define EXPORT_C_CARD   (Color){24, 26, 28, 255}
#define EXPORT_C_EDGE   (Color){37, 39, 42, 255}
#define EXPORT_C_WELL   (Color){13, 14, 17, 255}
#define EXPORT_C_PILL   (Color){41, 43, 49, 255}
#define EXPORT_C_PILLED (Color){55, 57, 64, 255}
#define EXPORT_C_FIELD  (Color){32, 34, 37, 255}
#define EXPORT_C_TEXT   (Color){240, 241, 244, 255}
#define EXPORT_C_MUTED  (Color){139, 142, 151, 255}
#define EXPORT_C_BLUE   (Color){59, 130, 246, 255}

/* ---- input -------------------------------------------------------------- */
static bool gExportInput;                  /* false while sliding in or out */
static Rectangle gExportClip;              /* hidden (scrolled) items ignore input */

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
    Vector2 m = GetMousePosition();
    return gExportInput && CheckCollisionPointRec(m, gExportClip) &&
           CheckCollisionPointRec(m, rect);
}

/* ---- text (embedded Inter, rasterised at the exact size drawn) ---------- */
enum { EXPORT_REGULAR, EXPORT_MEDIUM, EXPORT_SEMIBOLD };
typedef struct { Font font; int weight, px; } ExportFontSlot;
static ExportFontSlot gExportFonts[48];
static int gExportFontNext;

static Font ExportFontFor(int weight, int px) {
    const int slots = (int)(sizeof(gExportFonts) / sizeof(gExportFonts[0]));
    for (int i = 0; i < slots; i++)
        if (gExportFonts[i].px == px && gExportFonts[i].weight == weight)
            return gExportFonts[i].font;
    static int codepoints[512];
    int n = 0;
    for (int c = 32; c < 127; c++) codepoints[n++] = c;
    for (int c = 160; c < 384; c++) codepoints[n++] = c;
    for (int c = 0x2010; c < 0x2027; c++) codepoints[n++] = c;
    const unsigned char *data = weight == EXPORT_SEMIBOLD ? kStellaInterSemiBold :
        weight == EXPORT_MEDIUM ? kStellaInterMedium : kStellaInterRegular;
    int size = weight == EXPORT_SEMIBOLD ? (int)sizeof(kStellaInterSemiBold) :
        weight == EXPORT_MEDIUM ? (int)sizeof(kStellaInterMedium) :
                                  (int)sizeof(kStellaInterRegular);
    ExportFontSlot *slot = &gExportFonts[gExportFontNext];
    gExportFontNext = (gExportFontNext + 1) % slots;
    if (slot->px && slot->font.texture.id != GetFontDefault().texture.id)
        UnloadFont(slot->font);
    slot->font = LoadFontFromMemory(".otf", data, size, px, codepoints, n);
    if (slot->font.texture.id == 0) slot->font = GetFontDefault();
    else SetTextureFilter(slot->font.texture, TEXTURE_FILTER_BILINEAR);
    slot->weight = weight;
    slot->px = px;
    return slot->font;
}
/* size is a CSS-style em size; Inter's line box is 1.21 em. Glyphs are
   rasterised in physical pixels so they stay sharp on scaled displays. */
static int ExportFontPx(float size) {
    return (int)lroundf(size * 1.2102f * fmaxf(1.f, gDpiScale));
}
static float ExportTextWidth(int weight, const char *text, float size) {
    int px = ExportFontPx(size);
    return MeasureTextEx(ExportFontFor(weight, px), text ? text : "",
                         (float)px / fmaxf(1.f, gDpiScale), 0.f).x;
}
/* Left aligned at x, with capital letters centred on centerY. */
static void ExportText(int weight, const char *text, float x, float centerY,
                       float size, Color color) {
    int px = ExportFontPx(size);
    Vector2 at = {roundf(x), roundf(centerY - size * .605f)};
    DrawTextEx(ExportFontFor(weight, px), text ? text : "", at,
               (float)px / fmaxf(1.f, gDpiScale), 0.f, color);
}
/* Drops leading (or trailing) UTF-8 characters until the text fits. */
static void ExportFitText(char *out, size_t cap, const char *text, int weight,
                          float size, float maxWidth, bool keepEnd) {
    snprintf(out, cap, "%s", text);
    if (ExportTextWidth(weight, out, size) <= maxWidth) return;
    size_t len = strlen(text), cut = 1;
    while (cut < len) {
        if (keepEnd) {
            while (cut < len && ((unsigned char)text[cut] & 0xC0) == 0x80) cut++;
            snprintf(out, cap, "\xE2\x80\xA6%s", text + cut);
        } else {
            size_t keep = len - cut;
            while (keep > 0 && ((unsigned char)text[keep] & 0xC0) == 0x80) keep--;
            snprintf(out, cap, "%.*s\xE2\x80\xA6", (int)keep, text);
        }
        if (ExportTextWidth(weight, out, size) <= maxWidth) return;
        cut++;
    }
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
    gExportFormatHeightTo = tab == 0 ? EXPORT_FORMAT_H_IMAGE : EXPORT_FORMAT_H_VIDEO;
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

/* ---- icons (24 x 24 grid, round strokes) -------------------------------- */
static void ExportPath(Rectangle b, const float *p, int count, float thick, Color c) {
    Vector2 prev = {0};
    for (int i = 0; i < count; i++) {
        Vector2 v = {b.x + p[i * 2] * b.width / 24.f, b.y + p[i * 2 + 1] * b.height / 24.f};
        if (i) DrawLineEx(prev, v, thick, c);
        DrawCircleV(v, thick * .5f, c);
        prev = v;
    }
}
#define EXPORT_PATH(...) do { const float p_[] = {__VA_ARGS__}; \
    ExportPath(b, p_, (int)(sizeof(p_) / sizeof(p_[0]) / 2), t, c); } while (0)
enum { EX_UPLOAD, EX_CLOSE, EX_IMAGE, EX_VIDEO, EX_RESIZE, EX_FOLDER, EX_UP, EX_DOWN };

static void ExportIcon(int icon, float cx, float cy, float size, Color c) {
    Rectangle b = {cx - size * .5f, cy - size * .5f, size, size};
    float u = size / 24.f;
    float t = fmaxf(1.25f, size * .092f);
    switch (icon) {
    case EX_UPLOAD:
        EXPORT_PATH(12, 15, 12, 3.5f); EXPORT_PATH(7, 8.5f, 12, 3.5f, 17, 8.5f);
        EXPORT_PATH(4.5f, 21, 19.5f, 21); break;
    case EX_CLOSE:
        EXPORT_PATH(5, 5, 19, 19); EXPORT_PATH(19, 5, 5, 19); break;
    case EX_IMAGE:
        ExportStrokeRR((Rectangle){b.x + 2.5f * u, b.y + 2.5f * u, 19 * u, 19 * u}, 3.5f * u, t, c);
        DrawRing((Vector2){b.x + 8.8f * u, b.y + 8.8f * u}, 2.4f * u - t * .5f,
                 2.4f * u + t * .5f, 0, 360, 32, c);
        EXPORT_PATH(20.5f, 15, 15.8f, 10.5f, 5.5f, 20.5f); break;
    case EX_VIDEO:
        ExportStrokeRR((Rectangle){b.x + 1.5f * u, b.y + 5 * u, 15 * u, 14 * u}, 3 * u, t, c);
        EXPORT_PATH(16.5f, 10, 22, 6.8f, 22, 17.2f, 16.5f, 14); break;
    case EX_RESIZE:
        EXPORT_PATH(14.5f, 3, 21, 3, 21, 9.5f); EXPORT_PATH(9.5f, 21, 3, 21, 3, 14.5f);
        EXPORT_PATH(21, 3, 14, 10); EXPORT_PATH(3, 21, 10, 14); break;
    case EX_FOLDER:
        EXPORT_PATH(2.5f, 6, 4, 4.5f, 9, 4.5f, 11.8f, 7.5f, 20, 7.5f, 21.5f, 9,
                    21.5f, 18, 20, 19.5f, 4, 19.5f, 2.5f, 18, 2.5f, 6); break;
    case EX_UP:   EXPORT_PATH(7, 15, 12, 10, 17, 15); break;
    case EX_DOWN: EXPORT_PATH(7, 9, 12, 14, 17, 9); break;
    }
}

/* Icons/Tools/link.ico, as loaded by LoadUiIcons; drawn vector as fallback. */
static void ExportLinkIcon(float cx, float cy, float size, Color c) {
    Rectangle dest = {cx - size * .5f, cy - size * .5f, size, size};
    Texture2D tex = gToolIcons[1];
    if (tex.id == 0) { DrawIcon(I_LINK, dest, c, 0.f); return; }
    DrawTexturePro(tex, (Rectangle){0, 0, (float)tex.width, (float)tex.height},
                   dest, (Vector2){0, 0}, 0.f, c);
}

/* ---- export progress (state and reporting live in core.h) --------------- */
static void UpdateExportProgress(float dt) {
    if (gExportState == EXPORT_IDLE) return;
    gExportStateTime += dt;
    if (gExportState == EXPORT_RUNNING || gExportState == EXPORT_DONE)
        gExportRing += (gExportProgress - gExportRing) * (1.f - expf(-10.f * dt));
    if ((gExportState == EXPORT_DONE && gExportStateTime > 2.f) ||
        (gExportState == EXPORT_FAILED && gExportStateTime > 5.f))
        ExportSetState(EXPORT_IDLE);
}

/* Point at distance d along a rounded rectangle, clockwise from top centre. */
static Vector2 ExportRingPoint(Rectangle r, float rad, float d) {
    const float hx = r.width - 2.f * rad, vy = r.height - 2.f * rad;
    const float arc = 1.5707963f * rad;
    const float len[9] = {hx * .5f, arc, vy, arc, hx, arc, vy, arc, hx * .5f};
    int i = 0;
    while (i < 8 && d > len[i]) d -= len[i++];
    const float left = r.x + rad, right = r.x + r.width - rad;
    const float top = r.y + rad, bottom = r.y + r.height - rad;
    if (i == 0) return (Vector2){r.x + r.width * .5f + d, r.y};
    if (i == 2) return (Vector2){r.x + r.width, top + d};
    if (i == 4) return (Vector2){right - d, r.y + r.height};
    if (i == 6) return (Vector2){r.x, bottom - d};
    if (i == 8) return (Vector2){left + d, r.y};
    float a = (i == 1 ? -1.5707963f : i == 3 ? 0.f : i == 5 ? 1.5707963f : 3.1415927f) + d / rad;
    float cx = (i == 1 || i == 3) ? right : left;
    float cy = (i == 1 || i == 7) ? top : bottom;
    return (Vector2){cx + cosf(a) * rad, cy + sinf(a) * rad};
}
static void ExportDrawRing(Rectangle r, float rad, float start, float amount,
                           float thick, Color c) {
    if (amount <= 0.f || c.a == 0) return;
    float total = 2.f * (r.width - 2.f * rad) + 2.f * (r.height - 2.f * rad) +
                  6.2831853f * rad;
    float from = total * start;
    float end = total * ExportClamp(amount, 0.f, 1.f);
    int steps = (int)ceilf(end / 2.f);
    if (steps < 1) steps = 1;
    Vector2 prev = ExportRingPoint(r, rad, fmodf(from, total));
    DrawCircleV(prev, thick * .5f, c);
    for (int i = 1; i <= steps; i++) {
        Vector2 next = ExportRingPoint(r, rad, fmodf(from + end * i / steps, total));
        DrawLineEx(prev, next, thick, c);
        DrawCircleV(next, thick * .5f, c);
        prev = next;
    }
}

/* ---- widgets ------------------------------------------------------------ */
static void ExportPanelCard(Rectangle rect, const char *title, int icon, float s) {
    ExportFillRR(rect, 14.f * s, EXPORT_C_CARD);
    ExportStrokeRR(rect, 14.f * s, 1.f, EXPORT_C_EDGE);
    float cy = rect.y + 23.5f * s;
    ExportIcon(icon, rect.x + 27.f * s, cy, 19.f * s, EXPORT_C_MUTED);
    ExportText(EXPORT_SEMIBOLD, title, rect.x + 49.f * s, cy, 16.f * s, EXPORT_C_TEXT);
}

/* Inset segmented control with a pill that slides to the selected option. */
static void ExportSegmented(Rectangle rect, const char *const *labels, int count,
                            int *selected, ExportAnim *anim, float s) {
    ExportFillRR(rect, 12.f * s, EXPORT_C_WELL);
    ExportStrokeRR(rect, 12.f * s, 1.f, (Color){27, 29, 33, 255});
    const float inset = 3.f * s;
    const float itemW = (rect.width - inset * 2.f) / count;
    for (int i = 0; i < count; i++) {
        Rectangle item = {rect.x + inset + i * itemW, rect.y + inset,
                          itemW, rect.height - inset * 2.f};
        if (ExportHover(item) && ExportPressed()) *selected = i;
    }
    float pos = ExportAnimate(anim, (float)*selected);
    Rectangle pill = {rect.x + inset + pos * itemW, rect.y + inset,
                      itemW, rect.height - inset * 2.f};
    ExportFillRR(pill, 9.f * s, EXPORT_C_PILL);
    ExportStrokeRR(pill, 9.f * s, 1.f, EXPORT_C_PILLED);
    for (int i = 0; i < count; i++) {
        Rectangle item = {rect.x + inset + i * itemW, rect.y + inset,
                          itemW, rect.height - inset * 2.f};
        float lit = ExportClamp(1.f - fabsf(pos - i), 0.f, 1.f);
        Color base = ExportHover(item) ? (Color){205, 207, 213, 255} : EXPORT_C_MUTED;
        float tw = ExportTextWidth(EXPORT_MEDIUM, labels[i], 13.f * s);
        ExportText(EXPORT_MEDIUM, labels[i], item.x + (item.width - tw) * .5f,
                   item.y + item.height * .5f, 13.f * s,
                   ExportMix(base, EXPORT_C_TEXT, lit));
    }
}

static void ExportToggle(Rectangle row, const char *label, bool *value,
                         ExportAnim *anim, float s) {
    if (ExportHover(row) && ExportPressed()) *value = !*value;
    float on = ExportAnimate(anim, *value ? 1.f : 0.f);
    float cy = row.y + row.height * .5f;
    ExportText(EXPORT_MEDIUM, label, row.x, cy, 14.f * s, EXPORT_C_TEXT);
    Rectangle track = {row.x + row.width - 41.f * s, cy - 13.f * s, 41.f * s, 26.f * s};
    for (int i = 3; i >= 1; i--) {
        float g = i * 2.f * s;
        ExportFillRR((Rectangle){track.x - g, track.y - g, track.width + g * 2.f,
                                 track.height + g * 2.f}, 13.f * s + g,
                     (Color){59, 130, 246, (unsigned char)(13.f * on)});
    }
    ExportFillRR(track, 13.f * s, ExportMix((Color){55, 57, 64, 255}, EXPORT_C_BLUE, on));
    DrawCircleV((Vector2){track.x + (13.f + 15.f * on) * s, cy}, 10.f * s, WHITE);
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
    UpdateExportProgress(dt);

    ExportInitFolder();
    if (gExportPanelOpen && IsKeyPressed(KEY_ESCAPE)) gExportPanelOpen = false;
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
    static char summary[192], size[32];
    double mb = ExportEstimateMB();
    if (mb >= 1000.0) snprintf(size, sizeof(size), "~%.1f GB", mb / 1000.0);
    else snprintf(size, sizeof(size), "~%.1f MB", mb);
    if (gExportTab == 0)
        snprintf(summary, sizeof(summary), "%d × %d · %s · %s", gExportWidth,
                 gExportHeight, gExportImageLabels[gExportImageFormat], size);
    else
        snprintf(summary, sizeof(summary), "%d × %d · %s · %d fps · %s", gExportWidth,
                 gExportHeight, gExportVideoLabels[gExportVideoFormat],
                 gExportFpsValues[gExportFpsIndex], size);
    return summary;
}

static void ExportDrawFormatCard(Rectangle card, float s) {
    ExportPanelCard(card, "Format", EX_IMAGE, s);
    const float x = card.x + 13.f * s;
    const float w = card.width - 26.f * s;
    const float top = card.y;
    #define EXPORT_ROW(yy, hh) ((Rectangle){x, top + (yy) * s, w, (hh) * s})
    if (gExportTab == 0) {
        static const char *const spaces[] = {"sRGB", "Display P3"};
        ExportSegmented(EXPORT_ROW(42, 39), gExportImageLabels, 4,
                        &gExportImageFormat, &gAnimImageFormat, s);
        ExportToggle(EXPORT_ROW(89, 32), "Transparent background",
                     &gExportTransparent, &gAnimTransparent, s);
        ExportText(EXPORT_REGULAR, "Color space", x + 3.f * s, top + 137.f * s,
                   13.f * s, EXPORT_C_MUTED);
        ExportSegmented(EXPORT_ROW(153, 39), spaces, 2, &gExportColorSpace, &gAnimSpace, s);
        ExportToggle(EXPORT_ROW(202, 32), "Include metadata",
                     &gExportMetadata, &gAnimMetadata, s);
    } else {
        static const char *const fps[] = {"24", "30", "60"};
        ExportSegmented(EXPORT_ROW(42, 39), gExportVideoLabels, 3,
                        &gExportVideoFormat, &gAnimVideoFormat, s);
        ExportText(EXPORT_REGULAR, "Frame rate (fps)", x + 3.f * s, top + 98.f * s,
                   13.f * s, EXPORT_C_MUTED);
        ExportSegmented(EXPORT_ROW(114, 39), fps, 3, &gExportFpsIndex, &gAnimFps, s);
        ExportText(EXPORT_REGULAR, "Quality", x + 3.f * s, top + 169.f * s,
                   13.f * s, EXPORT_C_MUTED);
        ExportSegmented(EXPORT_ROW(185, 39), gExportQualityLabels, 4,
                        &gExportQuality, &gAnimQuality, s);
        ExportToggle(EXPORT_ROW(235, 32), "Include audio",
                     &gExportAudio, &gAnimAudio, s);
    }
    #undef EXPORT_ROW
}

static void ExportDrawDimensionField(Rectangle field, const char *label,
                                     int value, bool isWidth, float s) {
    ExportFillRR(field, 10.f * s, EXPORT_C_FIELD);
    float cy = field.y + field.height * .5f;
    float right = field.x + field.width;
    ExportText(EXPORT_MEDIUM, label, field.x + 10.f * s, cy, 11.5f * s, EXPORT_C_MUTED);
    float pxX = right - 33.f * s - ExportTextWidth(EXPORT_REGULAR, "px", 12.5f * s);
    const char *number = TextFormat("%d", value);
    float numberW = ExportTextWidth(EXPORT_MEDIUM, number, 14.5f * s);
    ExportText(EXPORT_MEDIUM, number, pxX - 5.f * s - numberW, cy, 14.5f * s, EXPORT_C_TEXT);
    ExportText(EXPORT_REGULAR, "px", pxX, cy + .8f * s, 12.5f * s, EXPORT_C_MUTED);
    Rectangle up = {right - 25.f * s, field.y + 2.f * s, 20.f * s, 16.f * s};
    Rectangle down = {up.x, field.y + 18.f * s, 20.f * s, 16.f * s};
    bool upHover = ExportHover(up), downHover = ExportHover(down);
    if (upHover) ExportFillRR(up, 5.f * s, (Color){50, 52, 59, 255});
    if (downHover) ExportFillRR(down, 5.f * s, (Color){50, 52, 59, 255});
    ExportIcon(EX_UP, up.x + 10.f * s, up.y + 8.f * s, 17.f * s, EXPORT_C_TEXT);
    ExportIcon(EX_DOWN, down.x + 10.f * s, down.y + 8.f * s, 17.f * s, EXPORT_C_TEXT);
    int step = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 10 : 1;
    if (upHover && ExportPressed()) ExportChangeDimension(isWidth, step);
    if (downHover && ExportPressed()) ExportChangeDimension(isWidth, -step);
}

static void ExportDrawSizeCard(Rectangle card, float s) {
    ExportPanelCard(card, "Size", EX_RESIZE, s);
    const float x = card.x + 13.f * s;
    const float w = card.width - 26.f * s;
    int before = gExportPreset;
    ExportSegmented((Rectangle){x, card.y + 42.f * s, w, 40.f * s}, gExportPresetLabels, 5,
                    &gExportPreset, &gAnimPreset, s);
    if (gExportPreset != before) ExportApplyPreset(gExportPreset);

    const float y = card.y + 92.f * s;
    const float gap = 6.f * s;
    const float lockW = 30.f * s;
    const float fieldW = (w - lockW - gap * 2.f) * .5f;
    ExportDrawDimensionField((Rectangle){x, y, fieldW, 36.f * s}, "W",
                             gExportWidth, true, s);
    Rectangle lock = {x + fieldW + gap, y + 3.f * s, lockW, 30.f * s};
    bool hover = ExportHover(lock);
    if (hover && ExportPressed()) gExportAspectLock = !gExportAspectLock;
    float on = ExportAnimate(&gAnimLock, gExportAspectLock ? 1.f : 0.f);
    /* Same treatment as the inspector: white when free, blue with a soft round
       glow when linked. */
    Vector2 mid = {lock.x + lock.width * .5f, lock.y + lock.height * .5f};
    if (hover) DrawCircleV(mid, 15.f * s,
                           (Color){255, 255, 255, (unsigned char)(14.f * (1.f - on))});
    if (on > .01f) {
        float a = 34.f * on;
        DrawCircleV(mid, 12.f * s, (Color){59, 130, 246, (unsigned char)a});
        for (int i = 0; i < 9; i++)
            DrawRing(mid, (12.f + i) * s, (13.f + i) * s, 0, 360, 48,
                     (Color){59, 130, 246, (unsigned char)(a * (1.f - (i + .5f) / 9.f))});
    }
    ExportLinkIcon(mid.x, mid.y, 21.f * s,
                   ExportMix(hover ? WHITE : (Color){226, 227, 231, 255}, EXPORT_C_BLUE, on));
    ExportDrawDimensionField((Rectangle){x + w - fieldW, y, fieldW, 36.f * s}, "H",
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

static void ExportDrawSaveCard(Rectangle card, float s) {
    ExportPanelCard(card, "Save to", EX_FOLDER, s);
    ExportInitFolder();
    const float x = card.x + 13.f * s;
    const float w = card.width - 26.f * s;
    const char *ext = gExportTab == 0 ? gExportImageExts[gExportImageFormat] :
                                       gExportVideoExts[gExportVideoFormat];
    Rectangle filename = {x, card.y + 44.f * s, w, 40.f * s};
    ExportFillRR(filename, 10.f * s, EXPORT_C_FIELD);
    float cy = filename.y + filename.height * .5f;
    char extension[24];
    snprintf(extension, sizeof(extension), ".%s", ext);
    float extW = ExportTextWidth(EXPORT_REGULAR, extension, 14.f * s);
    char name[160];
    ExportFitText(name, sizeof(name), gExportName, EXPORT_MEDIUM, 14.f * s,
                  w - extW - 44.f * s, false);
    ExportText(EXPORT_MEDIUM, name, x + 13.f * s, cy, 14.f * s, EXPORT_C_TEXT);
    ExportText(EXPORT_REGULAR, extension, x + w - extW - 12.f * s, cy, 14.f * s,
               EXPORT_C_MUTED);

    Rectangle folder = {x, card.y + 94.f * s, w, 42.f * s};
    ExportFillRR(folder, 10.f * s, EXPORT_C_FIELD);
    cy = folder.y + folder.height * .5f;
    ExportIcon(EX_FOLDER, x + 21.f * s, cy, 17.f * s, EXPORT_C_MUTED);
    Rectangle copy = {x + w - 56.f * s, folder.y + 6.f * s, 50.f * s, 30.f * s};
    bool hover = ExportHover(copy);
    if (hover) ExportFillRR(copy, 8.f * s, (Color){47, 49, 56, 255});
    float copyW = ExportTextWidth(EXPORT_MEDIUM, "Copy", 12.5f * s);
    ExportText(EXPORT_MEDIUM, "Copy", copy.x + (copy.width - copyW) * .5f, cy, 12.5f * s,
               hover ? EXPORT_C_TEXT : EXPORT_C_MUTED);
    char path[1100];
    ExportFitText(path, sizeof(path),
                  gExportFolder[0] ? gExportFolder : "Export folder unavailable",
                  EXPORT_REGULAR, 12.f * s, w - 103.f * s, true);
    ExportText(EXPORT_REGULAR, path, x + 41.f * s, cy, 12.f * s, EXPORT_C_MUTED);
    if (hover && ExportPressed()) ExportCopyFolderPath();
}

static void ExportDrawTabBar(Rectangle rect, float s) {
    ExportFillRR(rect, 13.f * s, EXPORT_C_WELL);
    ExportStrokeRR(rect, 13.f * s, 1.f, (Color){27, 29, 33, 255});
    static const char *const labels[] = {"Image", "Video"};
    const int icons[] = {EX_IMAGE, EX_VIDEO};
    const float pad = 3.f * s;
    const float itemW = (rect.width - pad * 2.f) * .5f;
    for (int i = 0; i < 2; i++) {
        Rectangle item = {rect.x + pad + i * itemW, rect.y + pad,
                          itemW, rect.height - pad * 2.f};
        if (ExportHover(item) && ExportPressed()) ExportSetTab(i);
    }
    float pos = ExportAnimate(&gAnimTab, (float)gExportTab);
    Rectangle pill = {rect.x + pad + pos * itemW, rect.y + pad,
                      itemW, rect.height - pad * 2.f};
    ExportFillRR(pill, 10.f * s, EXPORT_C_PILL);
    ExportStrokeRR(pill, 10.f * s, 1.f, EXPORT_C_PILLED);
    for (int i = 0; i < 2; i++) {
        Rectangle item = {rect.x + pad + i * itemW, rect.y + pad,
                          itemW, rect.height - pad * 2.f};
        Color base = ExportHover(item) ? (Color){205, 207, 213, 255} : EXPORT_C_MUTED;
        Color fg = ExportMix(base, EXPORT_C_TEXT, 1.f - fabsf(pos - i));
        float tw = ExportTextWidth(EXPORT_MEDIUM, labels[i], 13.f * s);
        float groupX = item.x + (item.width - tw - 23.f * s) * .5f;
        float cy = item.y + item.height * .5f;
        ExportIcon(icons[i], groupX + 7.5f * s, cy, 16.f * s, fg);
        ExportText(EXPORT_MEDIUM, labels[i], groupX + 23.f * s, cy, 13.f * s, fg);
    }
}

static void ExportDrawHeader(Rectangle panel, float s) {
    float cy = panel.y + 31.f * s;
    ExportIcon(EX_UPLOAD, panel.x + 28.f * s, cy, 18.f * s, EXPORT_C_TEXT);
    ExportText(EXPORT_SEMIBOLD, "Export", panel.x + 49.f * s, cy, 18.f * s, EXPORT_C_TEXT);
    Rectangle close = {panel.x + panel.width - 47.f * s, cy - 16.f * s, 32.f * s, 32.f * s};
    bool hover = ExportHover(close);
    if (hover) ExportFillRR(close, 9.f * s, (Color){39, 41, 47, 255});
    ExportIcon(EX_CLOSE, close.x + 16.f * s, cy, 17.f * s,
               hover ? EXPORT_C_TEXT : (Color){174, 177, 185, 255});
    if (hover && ExportPressed()) gExportPanelOpen = false;
}

static void ExportDrawFooter(Rectangle footer, float s, double duration) {
    const int percent = (int)(gExportRing * 100.f + .5f);
    const bool busy = gExportState == EXPORT_PREPARING || gExportState == EXPORT_RUNNING;
    const bool failed = gExportState == EXPORT_FAILED;
    const char *summary = gExportFeedback[0] ? gExportFeedback :
                          failed ? (gExportError[0] ? gExportError : "Export failed") :
                          ExportSummary();
    char fitted[192];
    ExportFitText(fitted, sizeof(fitted), summary, EXPORT_REGULAR, 12.5f * s,
                  footer.width, false);
    float summaryW = ExportTextWidth(EXPORT_REGULAR, fitted, 12.5f * s);
    ExportText(EXPORT_REGULAR, fitted, footer.x + (footer.width - summaryW) * .5f,
               footer.y + 7.f * s, 12.5f * s,
               gExportFeedback[0] || failed ? (Color){231, 171, 107, 255} : EXPORT_C_MUTED);

    bool hasVideoFormat = gExportTab == 1 && gExportVideoFormat == 0;
    bool canExport = !busy && hasVideoFormat && duration > 0.0 && ExportBackendAvailable();
    const char *buttonText =
        gExportState == EXPORT_PREPARING ? "Preparing export…" :
        gExportState == EXPORT_RUNNING ? TextFormat("Exporting %d%%", percent) :
        gExportState == EXPORT_DONE ? "Export complete" :
        gExportTab == 0 ? "Image export coming soon" :
        gExportVideoFormat != 0 ? "Format export coming soon" :
        duration <= 0.0 ? "Add a clip to export" :
        !ExportBackendAvailable() ? "Export backend unavailable" : "Export";
    Rectangle button = {footer.x, footer.y + 25.f * s, footer.width, 52.f * s};
    bool hover = canExport && ExportHover(button);
    bool held = hover && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    float press = ExportAnimate(&gAnimPress, held ? 1.f : 0.f);
    Rectangle face = {button.x + 2.f * s * press, button.y + 1.f * s * press,
                      button.width - 4.f * s * press, button.height - 2.f * s * press};
    bool light = canExport || busy || gExportState == EXPORT_DONE;
    ExportFillRR(face, 17.f * s, !light ? (Color){40, 42, 47, 255} :
                 hover ? (Color){226, 228, 234, 255} : (Color){242, 242, 244, 255});
    Color fg = light ? (Color){19, 20, 23, 255} : (Color){139, 142, 151, 255};
    float textW = ExportTextWidth(EXPORT_SEMIBOLD, buttonText, 15.f * s);
    float groupX = face.x + (face.width - textW - 27.f * s) * .5f;
    float cy = face.y + face.height * .5f;
    ExportIcon(EX_UPLOAD, groupX + 9.f * s, cy, 18.f * s, fg);
    ExportText(EXPORT_SEMIBOLD, buttonText, groupX + 27.f * s, cy, 15.f * s, fg);

    if (gExportState != EXPORT_IDLE) {
        Rectangle ring = {button.x - 5.f * s, button.y - 5.f * s,
                          button.width + 10.f * s, button.height + 10.f * s};
        ExportDrawRing(ring, 22.f * s, 0.f, 1.f, 3.f * s, (Color){31, 45, 71, 255});
        if (gExportState == EXPORT_PREPARING)   /* no percentage yet: orbit */
            ExportDrawRing(ring, 22.f * s, fmodf(gExportStateTime * .7f, 1.f), .18f,
                           3.f * s, EXPORT_C_BLUE);
        else
            ExportDrawRing(ring, 22.f * s, 0.f, failed ? 1.f : gExportRing, 3.f * s,
                           failed ? (Color){231, 120, 107, 255} : EXPORT_C_BLUE);
    }

    if (hover && ExportPressed()) {
        gExportFeedback[0] = 0;
        ExportSetState(EXPORT_PREPARING);
        gExportRing = 0.f;
        gExportProgress = 0.f;
        bool ok = PlutoSubmitExport(gExportWidth, gExportHeight,
                                    gExportFpsValues[gExportFpsIndex],
                                    gExportQuality, gExportAudio,
                                    gExportFolder, gExportName);
        if (!ok) {
            ExportSetState(EXPORT_IDLE);
            if (gBackendMessage[0])
                snprintf(gExportFeedback, sizeof(gExportFeedback), "%s", gBackendMessage);
        }
    }
}

static void DrawExportPanel(void) {
    if (gExportPanelT < .005f) return;

    const int screenW = GetScreenWidth();
    const int screenH = GetScreenHeight();
    const float avail = (float)screenH - EXPORT_PANEL_TOP;
    /* Scale in 5% steps; very short windows scroll below 80%. */
    float fit = fminf(avail / EXPORT_PANEL_H, ((float)screenW - 16.f) / EXPORT_PANEL_W);
    float s = ExportClamp(floorf(fit * 20.f + .001f) / 20.f, .8f, 1.f);
    float width = EXPORT_PANEL_W * s;
    float x = (float)screenW - width + (1.f - gExportPanelT) * (width + 24.f);
    Rectangle panel = {roundf(x), EXPORT_PANEL_TOP, width, avail};
    Vector2 mouse = GetMousePosition();
    gExportInput = gExportPanelOpen && gExportPanelT > .9f;
    gExportClip = panel;

    DrawRectangleRec((Rectangle){0.f, 0.f, (float)screenW, (float)screenH},
                     (Color){5, 6, 8, (unsigned char)(54.f * gExportPanelT)});
    for (int i = 4; i >= 1; i--)               /* soft left-edge shadow */
        DrawRectangleRec((Rectangle){panel.x - i * 4.f, panel.y, i * 4.f, panel.height},
                         (Color){0, 0, 0, (unsigned char)(16.f * gExportPanelT)});
    DrawRectangleRec(panel, EXPORT_C_PANEL);
    DrawRectangleRec((Rectangle){panel.x, panel.y, 1.f, panel.height}, EXPORT_C_EDGE);

    ExportDrawHeader(panel, s);
    const float innerX = panel.x + 14.f * s;
    const float innerW = panel.width - 28.f * s;
    ExportDrawTabBar((Rectangle){innerX, panel.y + 56.f * s, innerW, 40.f * s}, s);

    const float contentY = panel.y + 101.f * s;
    Rectangle content = {panel.x + 1.f, contentY, panel.width - 1.f,
                         fmaxf(24.f * s, panel.y + panel.height - contentY)};
    const float formatH = gExportFormatHeight * s;
    const float sizeH = 143.f * s;
    const float saveH = 151.f * s;
    const float footerH = 85.f * s;
    const float gap = 11.f * s;
    const float lead = 6.f * s;
    const float totalContent = lead + formatH + gap + sizeH + gap + saveH + gap +
                               footerH + 12.f * s;
    const float maxScroll = fmaxf(0.f, totalContent - content.height);

    if (ExportHover(content) && fabsf(gWheelDelta) > .001f)
        gExportScroll = ExportClamp(gExportScroll - gWheelDelta * 30.f * s, 0.f, maxScroll);
    else
        gExportScroll = ExportClamp(gExportScroll, 0.f, maxScroll);

    BeginScissorMode((int)content.x, (int)content.y,
                     (int)fmaxf(1.f, content.width), (int)fmaxf(1.f, content.height));
    gExportClip = content;
    float cardY = content.y + lead - gExportScroll;
    float cardX = innerX + gExportTabDir * (1.f - gExportTabE) * EXPORT_TAB_SLIDE_PX * s;
    Rectangle formatCard = {cardX, cardY, innerW, formatH};
    Rectangle sizeCard = {cardX, cardY + formatH + gap, innerW, sizeH};
    Rectangle saveCard = {cardX, sizeCard.y + sizeH + gap, innerW, saveH};
    Rectangle footer = {cardX, saveCard.y + saveH + gap, innerW, footerH};

    ExportDrawFormatCard(formatCard, s);
    ExportDrawSizeCard(sizeCard, s);
    ExportDrawSaveCard(saveCard, s);
    ExportDrawFooter(footer, s, ExportTimelineDuration());
    EndScissorMode();
    gExportClip = panel;

    if (maxScroll > 0.f) {
        float trackH = content.height;
        float thumbH = fmaxf(22.f * s, trackH * (content.height / totalContent));
        float thumbY = content.y + (trackH - thumbH) * (gExportScroll / maxScroll);
        ExportFillRR((Rectangle){panel.x + panel.width - 5.f * s, thumbY,
                                 2.f * s, thumbH}, 1.f, (Color){99, 102, 113, 220});
    }

    /* Don't treat the Export button's opening click as an outside dismissal. */
    if (gExportPanelOpen && gExportPanelT > .82f &&
        GetTime() - gExportPanelOpenedAt > .18 && ExportPressed() &&
        !CheckCollisionPointRec(mouse, panel))
        gExportPanelOpen = false;
}

#endif /* STELLA_EXPORT_PANEL_H */
