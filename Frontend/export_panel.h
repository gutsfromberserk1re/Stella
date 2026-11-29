// Export panel (Image / Video tabs) in Clay + raylib.
// Every size below was measured from the target screenshots (panel = 396 px wide).
//
// Needs next to this file:
//   clay.h, clay_renderer_raylib.c          (from the Clay repo)
//   Inter-Regular.ttf / -Medium.ttf / -SemiBold.ttf   (three DIFFERENT files: weights matter)
//   icons/*.png  - white glyph on transparent background, ~64x64 (see ICON_FILES)
// Written against Clay v0.14 (id is the first CLAY() argument, .clip for scrolling).

#define CLAY_IMPLEMENTATION
#include "clay.h"
#include "clay_renderer_raylib.c"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---------- measurements (px). Tweak here if something is 1 px off ----------
#define WIN_W          396
#define WIN_H          934
#define PANEL_PAD      18     // panel edge -> cards
#define GAP            13     // between header / tabs / cards / footer
#define HEADER_H       28
#define CARD_PAD       14
#define CARD_GAP       10     // between items inside a card
#define CARD_RADIUS    16
#define BAR_PAD        3      // dark selector bar padding
#define PILL_H         32     // -> bar is 38 tall
#define BAR_RADIUS     14
#define PILL_RADIUS    11
#define FIELD_H        40     // project name + folder rows
#define NUM_H          34     // W / H boxes
#define FIELD_RADIUS   10
#define TOGGLE_W       41
#define TOGGLE_H       25
#define KNOB           19
#define ICON_SIZE_PX   16
#define EXPORT_H       52

// font sizes
#define FS_TITLE       18     // "Export"
#define FS_CARD_TITLE  15     // Format / Size / Save to
#define FS_LABEL       15     // toggle labels, project name, W/H numbers
#define FS_SEG         12     // selector labels
#define FS_SUB         12     // "Frame rate (fps)", "Quality", summary, px, Change
#define FS_FOLDER      13     // "Choose a folder..."
#define FS_TAG         11     // "W" / "H"
#define FS_BTN         16     // Export button

// ---------- palette ----------
#define RGB(r, g, b)    ((Clay_Color){ r, g, b, 255 })
#define C_PANEL         RGB(19, 20, 24)
#define C_CARD          RGB(23, 24, 28)
#define C_CARD_BORDER   RGB(35, 36, 42)
#define C_FIELD         RGB(30, 31, 36)
#define C_BAR           RGB(12, 13, 16)
#define C_BAR_BORDER    RGB(30, 31, 36)
#define C_PILL          RGB(44, 45, 52)
#define C_PILL_BORDER   RGB(58, 59, 67)
#define C_TEXT          RGB(242, 242, 244)
#define C_MUTED         RGB(154, 156, 165)
#define C_MUTED_HOVER   RGB(214, 215, 220)
#define C_BLUE          RGB(59, 130, 246)
#define C_BLUE_GLOW     ((Clay_Color){ 59, 130, 246, 38 })
#define C_TOGGLE_OFF    RGB(58, 59, 66)
#define C_WHITE         RGB(255, 255, 255)
#define C_BTN_WHITE     RGB(244, 244, 246)
#define C_BTN_HOVER     RGB(228, 228, 232)
#define C_DARK          RGB(20, 20, 24)
#define C_NONE          ((Clay_Color){ 0, 0, 0, 0 })

enum { FONT_REGULAR, FONT_MEDIUM, FONT_SEMIBOLD, FONT_COUNT };

enum { ICON_UPLOAD, ICON_CLOSE, ICON_IMAGE, ICON_VIDEO, ICON_SIZE, ICON_FOLDER,
       ICON_LINK, ICON_CHEV_UP, ICON_CHEV_DOWN, ICON_COUNT };
static const char *ICON_FILES[ICON_COUNT] = {
    "icons/upload.png", "icons/x.png", "icons/image.png", "icons/video.png",
    "icons/maximize-2.png", "icons/folder.png", "icons/link.png",
    "icons/chevron-up.png", "icons/chevron-down.png" };
static Texture2D g_icons[ICON_COUNT];

// ---------- project + export state ----------
#define PROJ_W 1920
#define PROJ_H 1080
#define PROJ_SECONDS 8.11   // replace with the real timeline length

typedef struct {
    int  tab;                       // 0 Image, 1 Video
    int  imgFmt, colorSpace;        // PNG/JPG/WebP/AVIF, sRGB/P3
    bool transparent, metadata;
    int  vidFmt, fps, quality;      // MP4/WebM/GIF, index into FPS_VALUES, Low..Max
    bool audio;
    int  preset;                    // Original, 4K, 1080p, 720p, Custom
    int  w, h;
    bool lock;                      // keep aspect ratio
    char name[128];
    char folder[512];
} ExportState;

static ExportState g = {
    .tab = 0, .imgFmt = 0, .colorSpace = 0, .transparent = false, .metadata = true,
    .vidFmt = 0, .fps = 1, .quality = 2, .audio = true,
    .preset = 0, .w = PROJ_W, .h = PROJ_H, .lock = true,
    .name = "Untitled Project", .folder = "" };

static const char *IMG_LABEL[] = { "PNG", "JPG", "WebP", "AVIF" };
static const char *IMG_EXT[]   = { "png", "jpg", "webp", "avif" };
static const char *VID_LABEL[] = { "MP4", "WebM", "GIF" };
static const char *VID_EXT[]   = { "mp4", "webm", "gif" };
static const int   FPS_VALUES[] = { 24, 30, 60 };

static bool g_quit = false;
static int  g_uid  = 0;                       // reset every frame
#define AUTO_ID() CLAY_IDI("Auto", g_uid++)   // unique id for elements nobody looks up

static void OnClayError(Clay_ErrorData err) { fprintf(stderr, "Clay error: %s\n", err.errorText.chars); }

// ---------- string helpers ----------
static Clay_String Str(const char *s) { return (Clay_String){ .length = (int32_t)strlen(s), .chars = s }; }

// printf into a small ring of buffers; strings stay valid until the frame is rendered
static const char *Tmp(const char *fmt, ...) {
    static char ring[32][160];
    static int next;
    char *out = ring[next++ & 31];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(out, sizeof ring[0], fmt, ap);
    va_end(ap);
    return out;
}

static bool Pressed(void) { return IsMouseButtonPressed(MOUSE_BUTTON_LEFT); }

// ---------- tiny building blocks ----------
static void Text(Clay_String s, int font, uint16_t size, Clay_Color color) {
    CLAY_TEXT(s, CLAY_TEXT_CONFIG({
        .fontId = (uint16_t)font, .fontSize = size, .textColor = color,
        .wrapMode = CLAY_TEXT_WRAP_NONE }));
}

static void Spacer(void) {
    CLAY(AUTO_ID(), { .layout = { .sizing = { .width = CLAY_SIZING_GROW(0) } } }) {}
}

// Tinted icon. Without a texture it just reserves the space (so layout never shifts).
static void Icon(int id, uint16_t size, Clay_Color tint) {
    if (g_icons[id].id) {
        CLAY(AUTO_ID(), {
            .layout = { .sizing = { CLAY_SIZING_FIXED(size), CLAY_SIZING_FIXED(size) } },
            .backgroundColor = tint,                       // used as the image tint
            .image = { .imageData = &g_icons[id] } }) {}
    } else {
        CLAY(AUTO_ID(), {
            .layout = { .sizing = { CLAY_SIZING_FIXED(size), CLAY_SIZING_FIXED(size) } } }) {}
    }
}

// Pill selector: one dark bar, selected option = gray pill, the rest plain text.
static bool Segmented(Clay_String group, const Clay_String *labels, int n, int *sel, const int *icons) {
    bool changed = false;

    CLAY(AUTO_ID(), {
        .layout = {
            .sizing = { .width = CLAY_SIZING_GROW(0) },
            .padding = { BAR_PAD, BAR_PAD, BAR_PAD, BAR_PAD },
            .childGap = 2 },
        .backgroundColor = C_BAR,
        .cornerRadius = CLAY_CORNER_RADIUS(BAR_RADIUS),
        .border = { .color = C_BAR_BORDER, .width = { 1, 1, 1, 1, 0 } } }) {

        for (int i = 0; i < n; i++) {
            Clay_ElementId id = CLAY_SIDI(group, i);
            bool hov = Clay_PointerOver(id);
            if (hov && Pressed() && *sel != i) { *sel = i; changed = true; }
            bool on = (*sel == i);
            Clay_Color fg = on ? C_TEXT : (hov ? C_MUTED_HOVER : C_MUTED);

            CLAY(id, {
                .layout = {
                    .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(PILL_H) },
                    .childGap = 7,
                    .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER } },
                .backgroundColor = on ? C_PILL : C_NONE,
                .cornerRadius = CLAY_CORNER_RADIUS(PILL_RADIUS),
                .border = { .color = on ? C_PILL_BORDER : C_NONE, .width = { 1, 1, 1, 1, 0 } } }) {
                if (icons) Icon(icons[i], ICON_SIZE_PX - 1, fg);
                Text(labels[i], on ? FONT_SEMIBOLD : FONT_MEDIUM, FS_SEG, fg);
            }
        }
    }
    return changed;
}

// "Include metadata ........ [switch]"
static void Toggle(Clay_String id, Clay_String label, bool *value) {
    Clay_ElementId eid = CLAY_SID(id);
    if (Clay_PointerOver(eid) && Pressed()) *value = !*value;

    CLAY(eid, {
        .layout = {
            .sizing = { .width = CLAY_SIZING_GROW(0) },
            .padding = { 0, 0, 7, 4 },
            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
        Text(label, FONT_MEDIUM, FS_LABEL, C_TEXT);
        Spacer();
        CLAY(AUTO_ID(), {
            .layout = {
                .sizing = { CLAY_SIZING_FIXED(TOGGLE_W), CLAY_SIZING_FIXED(TOGGLE_H) },
                .padding = { 3, 3, 0, 0 },
                .childAlignment = { *value ? CLAY_ALIGN_X_RIGHT : CLAY_ALIGN_X_LEFT, CLAY_ALIGN_Y_CENTER } },
            .backgroundColor = *value ? C_BLUE : C_TOGGLE_OFF,
            .cornerRadius = CLAY_CORNER_RADIUS(TOGGLE_H / 2.0f) }) {
            CLAY(AUTO_ID(), {
                .layout = { .sizing = { CLAY_SIZING_FIXED(KNOB), CLAY_SIZING_FIXED(KNOB) } },
                .backgroundColor = C_WHITE,
                .cornerRadius = CLAY_CORNER_RADIUS(KNOB / 2.0f) }) {}
        }
    }
}

// small muted caption above a selector ("Frame rate (fps)", "Quality")
static void SubLabel(Clay_String s) {
    CLAY(AUTO_ID(), {
        .layout = { .sizing = { .height = CLAY_SIZING_FIXED(15) }, .padding = { 4, 0, 0, 0 },
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
        Text(s, FONT_REGULAR, FS_SUB, C_MUTED);
    }
}

// "W   1920 px  [^v]". Returns the requested change (0 if none); Shift = steps of 10.
static int NumberField(Clay_String id, Clay_String label, int value) {
    int delta = 0;
    int step = (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT)) ? 10 : 1;
    Clay_ElementId up = CLAY_SIDI(id, 1), down = CLAY_SIDI(id, 2);
    bool upHov = Clay_PointerOver(up), downHov = Clay_PointerOver(down);
    if (upHov && Pressed())   delta = step;
    if (downHov && Pressed()) delta = -step;

    CLAY(CLAY_SID(id), {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(NUM_H) },
            .padding = { 10, 6, 0, 0 },
            .childGap = 5,
            .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
        .backgroundColor = C_FIELD,
        .cornerRadius = CLAY_CORNER_RADIUS(FIELD_RADIUS) }) {
        Text(label, FONT_SEMIBOLD, FS_TAG, C_MUTED);
        Spacer();
        Text(Str(Tmp("%d", value)), FONT_SEMIBOLD, FS_LABEL, C_TEXT);
        Text(CLAY_STRING("px"), FONT_REGULAR, FS_SUB, C_MUTED);
        CLAY(AUTO_ID(), { .layout = { .layoutDirection = CLAY_TOP_TO_BOTTOM } }) {
            CLAY(up, {
                .layout = { .sizing = { CLAY_SIZING_FIXED(22), CLAY_SIZING_FIXED(16) },
                            .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER } } }) {
                Icon(ICON_CHEV_UP, 13, upHov ? C_TEXT : C_MUTED);
            }
            CLAY(down, {
                .layout = { .sizing = { CLAY_SIZING_FIXED(22), CLAY_SIZING_FIXED(16) },
                            .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER } } }) {
                Icon(ICON_CHEV_DOWN, 13, downHov ? C_TEXT : C_MUTED);
            }
        }
    }
    return delta;
}

// A bordered section: icon + title, then whatever `body` lays out.
static void Card(int icon, Clay_String title, void (*body)(void)) {
    CLAY(CLAY_SID(title), {
        .layout = {
            .sizing = { .width = CLAY_SIZING_GROW(0) },
            .padding = { CARD_PAD, CARD_PAD, CARD_PAD, CARD_PAD },
            .childGap = CARD_GAP,
            .layoutDirection = CLAY_TOP_TO_BOTTOM },
        .backgroundColor = C_CARD,
        .cornerRadius = CLAY_CORNER_RADIUS(CARD_RADIUS),
        .border = { .color = C_CARD_BORDER, .width = { 1, 1, 1, 1, 0 } } }) {
        CLAY(AUTO_ID(), {
            .layout = { .sizing = { .height = CLAY_SIZING_FIXED(18) },
                        .padding = { 6, 0, 0, 0 }, .childGap = 13,
                        .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
            Icon(icon, ICON_SIZE_PX, C_MUTED);
            Text(title, FONT_SEMIBOLD, FS_CARD_TITLE, C_TEXT);
        }
        body();
    }
}

// ---------- size logic ----------
static int ClampDim(int v) { return v < 16 ? 16 : (v > 8192 ? 8192 : v); }

static void ApplyPreset(void) {
    static const int PW[] = { PROJ_W, 3840, 1920, 1280 };
    static const int PH[] = { PROJ_H, 2160, 1080, 720 };
    if (g.preset < 4) { g.w = PW[g.preset]; g.h = PH[g.preset]; }
}

static void ChangeSize(bool isWidth, int delta) {
    if (isWidth) {
        g.w = ClampDim(g.w + delta);
        if (g.lock) g.h = ClampDim((int)lround((double)g.w * PROJ_H / PROJ_W));
    } else {
        g.h = ClampDim(g.h + delta);
        if (g.lock) g.w = ClampDim((int)lround((double)g.h * PROJ_W / PROJ_H));
    }
    g.preset = 4;   // Custom
}

// Rough size guess so the summary line changes with the settings. Swap for a real estimate.
static double EstimateMB(void) {
    double px = (double)g.w * g.h;
    if (g.tab == 0) {
        static const double bytesPerPx[] = { 1.7, 0.25, 0.2, 0.1 };
        return px * bytesPerPx[g.imgFmt] / 1e6;
    }
    static const double mbps1080p30[] = { 3, 6, 10, 20 };
    static const double fmtMul[] = { 1.0, 0.8, 3.0 };
    double rate = mbps1080p30[g.quality] * (px / (1920.0 * 1080.0)) * pow(FPS_VALUES[g.fps] / 30.0, 0.7);
    return rate * fmtMul[g.vidFmt] * PROJ_SECONDS / 8.0;
}

static const char *SummaryText(void) {
    if (g.tab == 0)
        return Tmp("%d \xC3\x97 %d \xC2\xB7 %s \xC2\xB7 ~%.1f MB", g.w, g.h, IMG_LABEL[g.imgFmt], EstimateMB());
    return Tmp("%d \xC3\x97 %d \xC2\xB7 %s \xC2\xB7 %d fps \xC2\xB7 ~%.1f MB",
               g.w, g.h, VID_LABEL[g.vidFmt], FPS_VALUES[g.fps], EstimateMB());
}

// ---------- hooks you fill in ----------
static void PickFolder(void) {
    // const char *p = tinyfd_selectFolderDialog("Save to", NULL);   // tinyfiledialogs
    // if (p) snprintf(g.folder, sizeof g.folder, "%s", p);
    printf("TODO: open a folder picker\n");
}

static void DoExport(void) {
    if (g.tab == 0)
        printf("export image: %s.%s %dx%d metadata=%d transparent=%d\n",
               g.name, IMG_EXT[g.imgFmt], g.w, g.h, g.metadata, g.transparent);
    else
        printf("export video: %s.%s %dx%d %dfps quality=%d audio=%d\n",
               g.name, VID_EXT[g.vidFmt], g.w, g.h, FPS_VALUES[g.fps], g.quality, g.audio);
}

// ---------- card bodies ----------
static void FormatImageBody(void) {
    const Clay_String fmt[] = { CLAY_STRING("PNG"), CLAY_STRING("JPG"), CLAY_STRING("WebP"), CLAY_STRING("AVIF") };
    const Clay_String cs[]  = { CLAY_STRING("sRGB"), CLAY_STRING("Display P3") };
    Segmented(CLAY_STRING("ImgFmt"), fmt, 4, &g.imgFmt, NULL);
    Toggle(CLAY_STRING("TglTransparent"), CLAY_STRING("Transparent background"), &g.transparent);
    SubLabel(CLAY_STRING("Color space"));
    Segmented(CLAY_STRING("ColorSpace"), cs, 2, &g.colorSpace, NULL);
    Toggle(CLAY_STRING("TglMeta"), CLAY_STRING("Include metadata"), &g.metadata);
}

static void FormatVideoBody(void) {
    const Clay_String fmt[] = { CLAY_STRING("MP4"), CLAY_STRING("WebM"), CLAY_STRING("GIF") };
    const Clay_String fps[] = { CLAY_STRING("24"), CLAY_STRING("30"), CLAY_STRING("60") };
    const Clay_String q[]   = { CLAY_STRING("Low"), CLAY_STRING("Medium"), CLAY_STRING("High"), CLAY_STRING("Max") };
    Segmented(CLAY_STRING("VidFmt"), fmt, 3, &g.vidFmt, NULL);
    SubLabel(CLAY_STRING("Frame rate (fps)"));
    Segmented(CLAY_STRING("Fps"), fps, 3, &g.fps, NULL);
    SubLabel(CLAY_STRING("Quality"));
    Segmented(CLAY_STRING("Quality"), q, 4, &g.quality, NULL);
    Toggle(CLAY_STRING("TglAudio"), CLAY_STRING("Include audio"), &g.audio);
}

static void SizeBody(void) {
    const Clay_String presets[] = { CLAY_STRING("Original"), CLAY_STRING("4K"), CLAY_STRING("1080p"),
                                    CLAY_STRING("720p"), CLAY_STRING("Custom") };
    if (Segmented(CLAY_STRING("Preset"), presets, 5, &g.preset, NULL)) ApplyPreset();

    CLAY(AUTO_ID(), {
        .layout = { .sizing = { .width = CLAY_SIZING_GROW(0) }, .childGap = 4,
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
        int dw = NumberField(CLAY_STRING("FieldW"), CLAY_STRING("W"), g.w);

        // link button: soft blue glow behind a blue icon while the ratio is locked
        Clay_ElementId link = CLAY_ID("LinkBtn");
        if (Clay_PointerOver(link) && Pressed()) g.lock = !g.lock;
        CLAY(link, {
            .layout = { .sizing = { CLAY_SIZING_FIXED(30), CLAY_SIZING_FIXED(30) },
                        .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER } },
            .backgroundColor = g.lock ? C_BLUE_GLOW : C_NONE,
            .cornerRadius = CLAY_CORNER_RADIUS(10) }) {
            Icon(ICON_LINK, 17, g.lock ? C_BLUE : C_MUTED);
        }

        int dh = NumberField(CLAY_STRING("FieldH"), CLAY_STRING("H"), g.h);
        if (dw) ChangeSize(true, dw);
        if (dh) ChangeSize(false, dh);
    }
}

static void SaveBody(void) {
    const char *ext = (g.tab == 0) ? IMG_EXT[g.imgFmt] : VID_EXT[g.vidFmt];

    CLAY(AUTO_ID(), {
        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(FIELD_H) },
                    .padding = { 13, 13, 0, 0 },
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
        .backgroundColor = C_FIELD,
        .cornerRadius = CLAY_CORNER_RADIUS(FIELD_RADIUS) }) {
        Text(Str(g.name), FONT_MEDIUM, FS_LABEL, C_TEXT);
        Spacer();
        Text(Str(Tmp(".%s", ext)), FONT_REGULAR, FS_LABEL, C_MUTED);
    }

    Clay_ElementId change = CLAY_ID("ChangeFolder");
    bool hov = Clay_PointerOver(change);
    if (hov && Pressed()) PickFolder();

    CLAY(AUTO_ID(), {
        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(FIELD_H) },
                    .padding = { 12, 3, 0, 0 },
                    .childGap = 13,
                    .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } },
        .backgroundColor = C_FIELD,
        .cornerRadius = CLAY_CORNER_RADIUS(FIELD_RADIUS) }) {
        Icon(ICON_FOLDER, ICON_SIZE_PX, C_MUTED);
        Text(g.folder[0] ? Str(g.folder) : CLAY_STRING("Choose a folder..."), FONT_REGULAR, FS_FOLDER, C_MUTED);
        Spacer();
        CLAY(change, {
            .layout = { .padding = { 10, 10, 6, 6 } },
            .backgroundColor = hov ? C_PILL : C_NONE,
            .cornerRadius = CLAY_CORNER_RADIUS(8) }) {
            Text(CLAY_STRING("Change"), FONT_MEDIUM, FS_SUB, hov ? C_TEXT : C_MUTED);
        }
    }
}

// ---------- page sections ----------
static void Header(void) {
    CLAY(AUTO_ID(), {
        .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(HEADER_H) },
                    .padding = { 6, 0, 0, 0 },
                    .childGap = 13, .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
        Icon(ICON_UPLOAD, ICON_SIZE_PX, C_TEXT);
        Text(CLAY_STRING("Export"), FONT_SEMIBOLD, FS_TITLE, C_TEXT);
        Spacer();

        Clay_ElementId close = CLAY_ID("Close");
        bool hov = Clay_PointerOver(close);
        if (hov && Pressed()) g_quit = true;
        CLAY(close, {
            .layout = { .sizing = { CLAY_SIZING_FIXED(HEADER_H), CLAY_SIZING_FIXED(HEADER_H) },
                        .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER } },
            .backgroundColor = hov ? C_FIELD : C_NONE,
            .cornerRadius = CLAY_CORNER_RADIUS(10) }) {
            Icon(ICON_CLOSE, 14, hov ? C_TEXT : C_MUTED);
        }
    }
}

// Summary + Export button. They flow right under the last card (not pinned to the bottom).
static void Footer(void) {
    CLAY(AUTO_ID(), {
        .layout = { .sizing = { .width = CLAY_SIZING_GROW(0) }, .childGap = 10,
                    .layoutDirection = CLAY_TOP_TO_BOTTOM,
                    .childAlignment = { .x = CLAY_ALIGN_X_CENTER } } }) {
        CLAY(AUTO_ID(), { .layout = { .sizing = { .height = CLAY_SIZING_FIXED(16) },
                                      .childAlignment = { .y = CLAY_ALIGN_Y_CENTER } } }) {
            Text(Str(SummaryText()), FONT_REGULAR, FS_SUB, C_MUTED);
        }

        Clay_ElementId btn = CLAY_ID("ExportBtn");
        bool hov = Clay_PointerOver(btn);
        if (hov && Pressed()) DoExport();
        CLAY(btn, {
            .layout = { .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_FIXED(EXPORT_H) },
                        .childGap = 8,
                        .childAlignment = { CLAY_ALIGN_X_CENTER, CLAY_ALIGN_Y_CENTER } },
            .backgroundColor = hov ? C_BTN_HOVER : C_BTN_WHITE,
            .cornerRadius = CLAY_CORNER_RADIUS(20) }) {
            Icon(ICON_UPLOAD, ICON_SIZE_PX, C_DARK);
            Text(CLAY_STRING("Export"), FONT_SEMIBOLD, FS_BTN, C_DARK);
        }
    }
}

static Clay_RenderCommandArray BuildUI(void) {
    static const int TAB_ICONS[] = { ICON_IMAGE, ICON_VIDEO };
    const Clay_String tabs[] = { CLAY_STRING("Image"), CLAY_STRING("Video") };

    Clay_BeginLayout();
    g_uid = 0;

    CLAY(CLAY_ID("Panel"), {
        .layout = {
            .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
            .padding = { PANEL_PAD, PANEL_PAD, PANEL_PAD, PANEL_PAD },
            .childGap = GAP,
            .layoutDirection = CLAY_TOP_TO_BOTTOM },
        .backgroundColor = C_PANEL }) {

        Header();
        Segmented(CLAY_STRING("Tab"), tabs, 2, &g.tab, TAB_ICONS);

        // cards + footer scroll together if the window is short
        CLAY(CLAY_ID("Scroll"), {
            .layout = {
                .sizing = { CLAY_SIZING_GROW(0), CLAY_SIZING_GROW(0) },
                .childGap = GAP,
                .layoutDirection = CLAY_TOP_TO_BOTTOM },
            .clip = { .vertical = true, .childOffset = Clay_GetScrollOffset() } }) {
            Card(ICON_IMAGE,  CLAY_STRING("Format"),  g.tab == 0 ? FormatImageBody : FormatVideoBody);
            Card(ICON_SIZE,   CLAY_STRING("Size"),    SizeBody);
            Card(ICON_FOLDER, CLAY_STRING("Save to"), SaveBody);
            Footer();
        }
    }
    return Clay_EndLayout();
}

// ---------- app ----------
// ASCII plus the middle dot and multiplication sign used in the summary line.
static Font LoadUiFont(const char *path) {
    int cps[100], n = 0;
    for (int c = 32; c < 127; c++) cps[n++] = c;
    cps[n++] = 0xB7;
    cps[n++] = 0xD7;
    return LoadFontEx(path, 48, cps, n);
}

int main(void) {
    uint64_t memSize = Clay_MinMemorySize();
    Clay_Arena arena = Clay_CreateArenaWithCapacityAndMemory(memSize, malloc(memSize));
    Clay_Initialize(arena, (Clay_Dimensions){ WIN_W, WIN_H }, (Clay_ErrorHandler){ OnClayError });

    Clay_Raylib_Initialize(WIN_W, WIN_H, "Stella - Export",
                           FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    SetWindowMinSize(340, 520);

    Font fonts[FONT_COUNT];
    fonts[FONT_REGULAR]  = LoadUiFont("Inter-Regular.ttf");
    fonts[FONT_MEDIUM]   = LoadUiFont("Inter-Medium.ttf");
    fonts[FONT_SEMIBOLD] = LoadUiFont("Inter-SemiBold.ttf");
    for (int i = 0; i < FONT_COUNT; i++) SetTextureFilter(fonts[i].texture, TEXTURE_FILTER_BILINEAR);
    Clay_SetMeasureTextFunction(Raylib_MeasureText, fonts);

    for (int i = 0; i < ICON_COUNT; i++) {
        g_icons[i] = LoadTexture(ICON_FILES[i]);          // id == 0 if the file is missing
        if (g_icons[i].id) {
            GenTextureMipmaps(&g_icons[i]);
            SetTextureFilter(g_icons[i], TEXTURE_FILTER_TRILINEAR);
        }
    }

    while (!WindowShouldClose() && !g_quit) {
        Clay_SetLayoutDimensions((Clay_Dimensions){ (float)GetScreenWidth(), (float)GetScreenHeight() });
        Vector2 m = GetMousePosition();
        Clay_SetPointerState((Clay_Vector2){ m.x, m.y }, IsMouseButtonDown(MOUSE_BUTTON_LEFT));
        Clay_UpdateScrollContainers(true, (Clay_Vector2){ 0, GetMouseWheelMove() * 30 }, GetFrameTime());

        Clay_RenderCommandArray cmds = BuildUI();

        BeginDrawing();
        ClearBackground((Color){ 19, 20, 24, 255 });
        Clay_Raylib_Render(cmds, fonts);
        EndDrawing();
    }

    Clay_Raylib_Close();
    return 0;
}
