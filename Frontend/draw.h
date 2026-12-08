/* Pluto frontend drawing: raylib primitives, icons, custom elements and Clay renderer. */
/* ------------------------------------------------------------------ */
/* raylib drawing helpers                                              */
/* ------------------------------------------------------------------ */
static unsigned char U8(float x) { return (unsigned char)(x < 0 ? 0 : x > 255 ? 255 : x + .5f); }
static Color RC(Clay_Color c) { return (Color){U8(c.r), U8(c.g), U8(c.b), U8(c.a)}; }
static Color LerpC(Color a, Color b, float t) {
    return (Color){U8(a.r + (b.r - a.r) * t), U8(a.g + (b.g - a.g) * t), U8(a.b + (b.b - a.b) * t), U8(a.a + (b.a - a.a) * t)};
}
static Color MediaSwatch(const char *key, int fallback) {
    static const Color palette[] = {
        {91, 72, 126, 255}, {63, 88, 132, 255}, {57, 105, 117, 255},
        {62, 112, 86, 255}, {82, 76, 132, 255}, {67, 111, 101, 255},
        {75, 93, 133, 255}, {83, 114, 94, 255}
    };
    uint32_t hash = 2166136261u;
    if (key && *key) {
        for (const unsigned char *p = (const unsigned char *)key; *p; p++) hash = (hash ^ *p) * 16777619u;
    } else hash ^= (uint32_t)fallback;
    return palette[hash % (sizeof(palette) / sizeof(palette[0]))];
}
static Color ShadeMediaColor(Color color, float amount) {
    float scale = 1.f + amount;
    return (Color){U8(color.r * scale), U8(color.g * scale), U8(color.b * scale), color.a};
}

static void FillRR(Rectangle r, float rad, Color c) {
    if (c.a == 0 || r.width <= 0 || r.height <= 0) return;
    float m = fminf(r.width, r.height);
    if (rad <= 0.5f) { DrawRectangleRec(r, c); return; }
    rad = fminf(rad, m * .5f);
    /* DrawRectangleRounded fans overlapping/degenerate triangles on tiny, fully-round shapes (dots, pills),
       which backface-cull into dark specks. Build the shape from non-overlapping pieces instead. */
    if (r.width - 2.f * rad < .5f && r.height - 2.f * rad < .5f) {      /* a perfect circle */
        DrawCircleV((Vector2){r.x + r.width * .5f, r.y + r.height * .5f}, rad, c);
        return;
    }
    int seg = rad < 6.f ? 48 : 128;
    DrawRectangleRec((Rectangle){r.x + rad, r.y, r.width - 2.f * rad, r.height}, c);
    DrawRectangleRec((Rectangle){r.x, r.y + rad, rad, r.height - 2.f * rad}, c);
    DrawRectangleRec((Rectangle){r.x + r.width - rad, r.y + rad, rad, r.height - 2.f * rad}, c);
    DrawCircleSector((Vector2){r.x + rad, r.y + rad},                      rad, 180, 270, seg / 4, c);
    DrawCircleSector((Vector2){r.x + r.width - rad, r.y + rad},            rad, 270, 360, seg / 4, c);
    DrawCircleSector((Vector2){r.x + r.width - rad, r.y + r.height - rad}, rad, 0, 90, seg / 4, c);
    DrawCircleSector((Vector2){r.x + rad, r.y + r.height - rad},           rad, 90, 180, seg / 4, c);
}
static void StrokeRR(Rectangle r, float rad, float t, Color c) {
    if (c.a == 0 || r.width <= 0 || r.height <= 0) return;
    rad = fminf(rad, fminf(r.width, r.height) / 2.f);
    if (rad < 1.f) {
        DrawRectangleRec((Rectangle){r.x, r.y, r.width, t}, c);
        DrawRectangleRec((Rectangle){r.x, r.y + r.height - t, r.width, t}, c);
        DrawRectangleRec((Rectangle){r.x, r.y + t, t, r.height - 2 * t}, c);
        DrawRectangleRec((Rectangle){r.x + r.width - t, r.y + t, t, r.height - 2 * t}, c);
        return;
    }
    DrawRectangleRec((Rectangle){r.x + rad, r.y, r.width - 2 * rad, t}, c);
    DrawRectangleRec((Rectangle){r.x + rad, r.y + r.height - t, r.width - 2 * rad, t}, c);
    DrawRectangleRec((Rectangle){r.x, r.y + rad, t, r.height - 2 * rad}, c);
    DrawRectangleRec((Rectangle){r.x + r.width - t, r.y + rad, t, r.height - 2 * rad}, c);
    DrawRing((Vector2){r.x + rad, r.y + rad},                     rad - t, rad, 180, 270, 48, c);
    DrawRing((Vector2){r.x + r.width - rad, r.y + rad},           rad - t, rad, 270, 360, 48, c);
    DrawRing((Vector2){r.x + r.width - rad, r.y + r.height - rad}, rad - t, rad, 0, 90, 48, c);
    DrawRing((Vector2){r.x + rad, r.y + r.height - rad},          rad - t, rad, 90, 180, 48, c);
}
static void DottedLine(Vector2 a, Vector2 b, float dash, float gap, float thickness, Color color) {
    Vector2 d = {b.x - a.x, b.y - a.y};
    float length = sqrtf(d.x * d.x + d.y * d.y);
    if (length <= .01f) return;
    Vector2 dir = {d.x / length, d.y / length};
    for (float at = 0.f; at < length; at += dash + gap) {
        float end = fminf(length, at + dash);
        DrawLineEx((Vector2){a.x + dir.x * at, a.y + dir.y * at},
                   (Vector2){a.x + dir.x * end, a.y + dir.y * end}, thickness, color);
    }
}
static void DrawDottedRect(Rectangle r, float dash, float gap, float thickness, Color color) {
    Vector2 tl = {r.x, r.y}, tr = {r.x + r.width, r.y};
    Vector2 br = {r.x + r.width, r.y + r.height}, bl = {r.x, r.y + r.height};
    DottedLine(tl, tr, dash, gap, thickness, color);
    DottedLine(tr, br, dash, gap, thickness, color);
    DottedLine(br, bl, dash, gap, thickness, color);
    DottedLine(bl, tl, dash, gap, thickness, color);
}
static void GradRR(Rectangle r, float rad, Color top, Color bot) {
    if (r.width <= 0.f || r.height <= 0.f) return;
    rad = fminf(rad, fminf(r.width, r.height) / 2.f);
    float H = fmaxf(1.f, r.height - 1.f);
    /* Straight middle band: full-width 1px rows. */
    float y0 = rad, y1 = r.height - rad;
    if (y1 > y0) {
        for (float y = y0; y < y1; y += 1.f) {
            float hgt = fminf(1.f, y1 - y);
            DrawRectangleRec((Rectangle){r.x, r.y + y, r.width, hgt}, LerpC(top, bot, fminf(1.f, y / H)));
        }
    }
    /* Corner bands: half-pixel rows with fractional insets, so the arc is smoothed by MSAA
       instead of stepping a whole pixel at a time. */
    for (int band = 0; band < 2; band++) {
        float from = band == 0 ? 0.f : r.height - rad, to = band == 0 ? rad : r.height;
        if (rad <= 0.f) break;
        for (float y = from; y < to; y += .5f) {
            float yc = fminf(to, y + .25f);
            float dy = band == 0 ? rad - yc : yc - (r.height - rad);
            float inset = rad - sqrtf(fmaxf(0.f, rad * rad - dy * dy));
            float hgt = fminf(.5f, to - y);
            DrawRectangleRec((Rectangle){r.x + inset, r.y + y, r.width - 2.f * inset, hgt},
                             LerpC(top, bot, fminf(1.f, yc / H)));
        }
    }
}
static void FilledCapsule(Vector2 a, Vector2 b, float w, Color col) {
    DrawLineEx(a, b, w, col);
    DrawCircleV(a, w * .5f, col);
    DrawCircleV(b, w * .5f, col);
}
static void Ring(Vector2 c, float r, float t, Color col) { DrawRing(c, fmaxf(0, r - t * .5f), r + t * .5f, 0, 360, 96, col); }
static void Arc(Vector2 c, float r, float t, float a0, float a1, Color col) { DrawRing(c, fmaxf(0, r - t * .5f), r + t * .5f, a0, a1, 72, col); }
static void Capsule(Vector2 c, float angDeg, float len, float rad, float t, Color col) {
    float a = angDeg * DEG2RAD;
    Vector2 d = {cosf(a), sinf(a)}, n = {-d.y, d.x};
    Vector2 e0 = {c.x - d.x * len / 2, c.y - d.y * len / 2}, e1 = {c.x + d.x * len / 2, c.y + d.y * len / 2};
    DrawLineEx((Vector2){e0.x + n.x * rad, e0.y + n.y * rad}, (Vector2){e1.x + n.x * rad, e1.y + n.y * rad}, t, col);
    DrawLineEx((Vector2){e0.x - n.x * rad, e0.y - n.y * rad}, (Vector2){e1.x - n.x * rad, e1.y - n.y * rad}, t, col);
    Arc(e1, rad, t, angDeg - 90, angDeg + 90, col);
    Arc(e0, rad, t, angDeg + 90, angDeg + 270, col);
}
static void Tri(Vector2 a, Vector2 b, Vector2 c, Color col) {
    float cr = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (cr > 0) { Vector2 t = b; b = c; c = t; }
    DrawTriangle(a, b, c, col);
}
static void CubicStroke(Vector2 p0, Vector2 p1, Vector2 p2, Vector2 p3, float thick, Color col) {
    Vector2 prev = p0;
    for (int i = 1; i <= 10; i++) {
        float t = i / 10.f, u = 1.f - t;
        Vector2 p = {
            u*u*u*p0.x + 3.f*u*u*t*p1.x + 3.f*u*t*t*p2.x + t*t*t*p3.x,
            u*u*u*p0.y + 3.f*u*u*t*p1.y + 3.f*u*t*t*p2.y + t*t*t*p3.y
        };
        DrawLineEx(prev, p, thick, col);
        prev = p;
    }
    DrawCircleV(p0, thick * .5f, col);
    DrawCircleV(p3, thick * .5f, col);
}
static void TxtAt(int font, const char *s, float x, float y, float size, Color c) {
    int px = PxOf(font, (float)(int)(size + 2.25f));
    float drawSize = (float)px / fmaxf(1.f, gDpiScale);
    DrawTextEx(FontPx(font, px), s, (Vector2){roundf(x), roundf(y)}, drawSize, 0, c);
}
static float TxtW(int font, const char *s, float size) {
    int px = PxOf(font, (float)(int)(size + 2.25f));
    return MeasureTextEx(FontPx(font, px), s, (float)px / fmaxf(1.f, gDpiScale), 0).x;
}

/* ------------------------------------------------------------------ */
/* icons                                                               */
/* ------------------------------------------------------------------ */
static Vector2 IconPoint(float x, float y, float w, float h, float nx, float ny, float rotation) {
    float dx = (nx - .5f) * w, dy = (ny - .5f) * h;
    float a = rotation * DEG2RAD, cs = cosf(a), sn = sinf(a);
    return (Vector2){x + .5f * w + dx * cs - dy * sn, y + .5f * h + dx * sn + dy * cs};
}

/* User-supplied monochrome tool icons; tint at draw time to match the UI theme. */
static Texture2D gToolIcons[10];
static Texture2D gFilmRollIcon;
static const char *gToolIconFiles[10] = {"color-palette.ico", "link.ico", "palm.ico", "selection.ico", "magnet.ico", "library.ico", "Scissors.ico", "Trim.ico", "distort.ico", "pen.ico"};
static Texture2D gKnobTexture, gAppLogo, gAppLogoShine;

static float StellaKnobClamp(float value, float minimum, float maximum) {
    return value < minimum ? minimum : value > maximum ? maximum : value;
}

static void LoadKnobTexture(void) {
    /* Oversample the 64pt control and compute sub-pixel ring coverage instead
       of assigning hard edges at the radius thresholds. This keeps the bezel
       smooth even when the UI is drawn at fractional DPI coordinates. */
    const int size = 1024;
    Image image = GenImageColor(size, size, (Color){0, 0, 0, 0});
    if (!image.data) return;
    Color *pixels = (Color *)image.data;
    const float center = (size - 1) * .5f;
    const float unit = center / 1.08f;
    for (int y = 0; y < size; y++) for (int x = 0; x < size; x++) {
        float dx = (x - center) / unit, dy = (y - center) / unit;
        float radius = sqrtf(dx * dx + dy * dy);
        float base = StellaKnobClamp((.91f - radius) * unit + .5f, 0.f, 1.f);
        float innerDisk = StellaKnobClamp((.945f - radius) * unit + .5f, 0.f, 1.f);
        float rimDisk = StellaKnobClamp((1.0f - radius) * unit + .5f, 0.f, 1.f);
        float shadowDisk = StellaKnobClamp((1.08f - radius) * unit + .5f, 0.f, 1.f);
        float innerRing = fmaxf(0.f, innerDisk - base);
        float rimRing = fmaxf(0.f, rimDisk - innerDisk);
        float shadowRing = fmaxf(0.f, shadowDisk - rimDisk) * .14f;
        float alpha = base + innerRing + rimRing + shadowRing;
        Color color = {0, 0, 0, 0};
        if (alpha > .0001f) {
            float t = (float)y / (float)(size - 1);
            float baseR = 48.f - 25.f * t, baseG = 49.f - 25.f * t, baseB = 55.f - 27.f * t;
            float red = baseR * base + 7.f * innerRing + 88.f * rimRing;
            float green = baseG * base + 8.f * innerRing + 90.f * rimRing;
            float blue = baseB * base + 10.f * innerRing + 98.f * rimRing;
            color = (Color){
                (unsigned char)StellaKnobClamp(red / alpha, 0.f, 255.f),
                (unsigned char)StellaKnobClamp(green / alpha, 0.f, 255.f),
                (unsigned char)StellaKnobClamp(blue / alpha, 0.f, 255.f),
                (unsigned char)StellaKnobClamp(alpha * 255.f, 0.f, 255.f)
            };
        }
        pixels[y * size + x] = color;
    }
    ImageMipmaps(&image);
    gKnobTexture = LoadTextureFromImage(image);
    UnloadImage(image);
    if (gKnobTexture.id) SetTextureFilter(gKnobTexture, TEXTURE_FILTER_TRILINEAR);
}

/* ------------------------------------------------------------------ */
/* colour-grading wheel: ONE baked texture, same recipe as the web UI  */
/*   conic hue ring + centre-fade radial gradient                      */
/*   + inset shadow (0 3px 12px black 55%) + 1px inset rim (white 10%) */
/* Baked once per size (no overlapping rings), drawn as a single quad. */
/* ------------------------------------------------------------------ */
static Texture2D gWheelTex, gPuckTex, gPuckFillTex;
static int gWheelTexN, gPuckTexN;
static float gWheelTexK, gPuckTexK;

/* WHEEL_BAKE_BEGIN  (pure C: no raylib calls, so it can be unit-tested on its own) */
/* The reference design is the web UI rendered at 90%: every CSS length (blur, offsets, rim, puck size) is x0.9. */
#define WHEEL_CSS_SCALE .9f
static float WheelClamp01(float v) { return v < 0.f ? 0.f : v > 1.f ? 1.f : v; }

static void WheelHsl(float h, float s, float l, float rgb[3]) {
    float c = (1.f - fabsf(2.f * l - 1.f)) * s, hp = h / 60.f;
    float x = c * (1.f - fabsf(fmodf(hp, 2.f) - 1.f)), m = l - c * .5f, r = 0.f, g = 0.f, b = 0.f;
    if (hp < 1.f) { r = c; g = x; }
    else if (hp < 2.f) { r = x; g = c; }
    else if (hp < 3.f) { g = c; b = x; }
    else if (hp < 4.f) { g = x; b = c; }
    else if (hp < 5.f) { r = x; b = c; }
    else { r = c; b = x; }
    rgb[0] = (r + m) * 255.f; rgb[1] = (g + m) * 255.f; rgb[2] = (b + m) * 255.f;
}

/* Gaussian-blurred, anti-aliased disc (radius rad, centre cx,cy, in pixels) into a W x W map of 0..1. */
static bool WheelBlurredDisc(float *map, int W, float cx, float cy, float rad, float sigma) {
    int kr = (int)ceilf(3.f * sigma);
    float *tmp = (float *)MemAlloc((unsigned int)(W * W) * (unsigned int)sizeof(float));
    float *ker = (float *)MemAlloc((unsigned int)(2 * kr + 1) * (unsigned int)sizeof(float));
    if (!tmp || !ker) { MemFree(tmp); MemFree(ker); return false; }
    float sum = 0.f;
    for (int i = -kr; i <= kr; i++) { ker[i + kr] = expf(-.5f * (float)(i * i) / (sigma * sigma)); sum += ker[i + kr]; }
    for (int i = 0; i < 2 * kr + 1; i++) ker[i] /= sum;
    for (int y = 0; y < W; y++) for (int x = 0; x < W; x++)
        map[y * W + x] = WheelClamp01(rad + .5f - hypotf((float)x + .5f - cx, (float)y + .5f - cy));
    for (int y = 0; y < W; y++) for (int x = 0; x < W; x++) {
        float a = 0.f;
        for (int i = -kr; i <= kr; i++) { int xx = x + i; if (xx >= 0 && xx < W) a += ker[i + kr] * map[y * W + xx]; }
        tmp[y * W + x] = a;
    }
    for (int y = 0; y < W; y++) for (int x = 0; x < W; x++) {
        float a = 0.f;
        for (int i = -kr; i <= kr; i++) { int yy = y + i; if (yy >= 0 && yy < W) a += ker[i + kr] * tmp[yy * W + x]; }
        map[y * W + x] = a;
    }
    MemFree(tmp); MemFree(ker);
    return true;
}

static float WheelSampleMap(const float *map, int W, float u, float v) {
    int x0 = (int)floorf(u), y0 = (int)floorf(v);
    float fx = u - (float)x0, fy = v - (float)y0;
    int x1 = x0 + 1, y1 = y0 + 1;
    x0 = x0 < 0 ? 0 : x0 > W - 1 ? W - 1 : x0; x1 = x1 < 0 ? 0 : x1 > W - 1 ? W - 1 : x1;
    y0 = y0 < 0 ? 0 : y0 > W - 1 ? W - 1 : y0; y1 = y1 < 0 ? 0 : y1 > W - 1 ? W - 1 : y1;
    float top = map[y0 * W + x0] * (1.f - fx) + map[y0 * W + x1] * fx;
    float bot = map[y1 * W + x0] * (1.f - fx) + map[y1 * W + x1] * fx;
    return top * (1.f - fy) + bot * fy;
}

/* The wheel itself. N = texture size in pixels, k = pixels per UI point (1 normally, 2 on a 2x display).
   Straight (non-premultiplied) RGBA out. */
static bool WheelBake(unsigned char *px, int N, float k) {
    /* hue stops, clockwise from the top, evenly spaced every 60 degrees */
    static const float stops[7][3] = {{0, 62, 46}, {60, 62, 44}, {120, 55, 38}, {180, 58, 40}, {240, 62, 54}, {300, 58, 46}, {360, 62, 46}};
    float hue[7][3];
    for (int i = 0; i < 7; i++) WheelHsl(stops[i][0], stops[i][1] / 100.f, stops[i][2] / 100.f, hue[i]);

    const float u = k * WHEEL_CSS_SCALE;                              /* one CSS px, in texture pixels */
    const float R = (float)N * .5f, sigma = 6.f * u;                  /* blur 12px -> sigma 6px */
    const int pad = (int)ceilf(3.f * sigma) + (int)ceilf(3.f * u) + 2, W = N + 2 * pad;
    float *hole = (float *)MemAlloc((unsigned int)(W * W) * (unsigned int)sizeof(float));
    if (!hole) return false;
    /* inset shadow = everything OUTSIDE the box shifted down by 3px, blurred */
    if (!WheelBlurredDisc(hole, W, R + (float)pad, R + 3.f * u + (float)pad, R, sigma)) { MemFree(hole); return false; }

    enum { SS = 4 };
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        float sum[3] = {0, 0, 0}, all[3] = {0, 0, 0};
        int inside = 0;
        for (int sy = 0; sy < SS; sy++) for (int sx = 0; sx < SS; sx++) {
            float fx = (float)x + ((float)sx + .5f) / SS, fy = (float)y + ((float)sy + .5f) / SS;
            float dx = fx - R, dy = fy - R, rho = hypotf(dx, dy), rc = rho < R ? rho : R;
            /* conic gradient: 0deg at the top, clockwise, sRGB blend between stops */
            float ang = atan2f(dx, -dy) * (180.f / 3.14159265f);
            if (ang < 0.f) ang += 360.f;
            float seg = ang / 60.f; int si = (int)seg; if (si > 5) si = 5;
            float sf = seg - (float)si, col[3];
            for (int c = 0; c < 3; c++) col[c] = hue[si][c] + (hue[si + 1][c] - hue[si][c]) * sf;
            /* radial gradient on top: #232427 -> 85% at 18% -> transparent at 72% (of the farthest-corner distance) */
            float t = rc / (R * 1.41421356f), a = t <= .18f ? 1.f - .15f * (t / .18f) : t <= .72f ? .85f * (1.f - (t - .18f) / .54f) : 0.f;
            col[0] += (35.f - col[0]) * a; col[1] += (36.f - col[1]) * a; col[2] += (39.f - col[2]) * a;
            /* inset shadow 0 3px 12px rgba(0,0,0,.55) */
            float sh = .55f * (1.f - WheelSampleMap(hole, W, fx - .5f + (float)pad, fy - .5f + (float)pad));
            for (int c = 0; c < 3; c++) col[c] *= 1.f - sh;
            /* inset 0 0 0 1px rgba(255,255,255,.1) */
            if (rho > R - u) for (int c = 0; c < 3; c++) col[c] += (255.f - col[c]) * .1f;
            for (int c = 0; c < 3; c++) { all[c] += col[c]; if (rho <= R) sum[c] += col[c]; }
            if (rho <= R) inside++;
        }
        unsigned char *o = px + 4 * (y * N + x);
        for (int c = 0; c < 3; c++) {
            float v = inside ? sum[c] / (float)inside : all[c] / (float)(SS * SS);
            o[c] = (unsigned char)(v < 0.f ? 0.f : v > 255.f ? 255.f : v + .5f);
        }
        o[3] = (unsigned char)(255.f * (float)inside / (float)(SS * SS) + .5f);
    }
    MemFree(hole);
    return true;
}

/* Puck sprite: soft drop shadow (0 2px 8px black 70%) under a white disc of radius 10 (the 2.5px border).
   Sprite is 52 x 52 points, centred on the puck. */
#define PUCK_SPRITE_PT 52
static bool PuckBake(unsigned char *px, int N, float k) {
    float *map = (float *)MemAlloc((unsigned int)(N * N) * (unsigned int)sizeof(float));
    if (!map) return false;
    const float u = k * WHEEL_CSS_SCALE, C = (float)N * .5f;
    if (!WheelBlurredDisc(map, N, C, C + 2.f * u, 10.f * u, 4.f * u)) { MemFree(map); return false; }
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        float cd = WheelClamp01(10.f * u + .5f - hypotf((float)x + .5f - C, (float)y + .5f - C));
        float sh = .7f * map[y * N + x], oa = cd + sh * (1.f - cd);
        unsigned char *o = px + 4 * (y * N + x);
        o[0] = o[1] = o[2] = (unsigned char)(oa > 0.f ? 255.f * cd / oa + .5f : 0.f);
        o[3] = (unsigned char)(255.f * oa + .5f);
    }
    MemFree(map);
    return true;
}

/* Anti-aliased white disc of radius 7.5 CSS px (the puck's colour fill); tinted when drawn. */
#define PUCK_FILL_PT 18
static void PuckFillBake(unsigned char *px, int N, float k) {
    const float u = k * WHEEL_CSS_SCALE, C = (float)N * .5f;
    for (int y = 0; y < N; y++) for (int x = 0; x < N; x++) {
        unsigned char *o = px + 4 * (y * N + x);
        o[0] = o[1] = o[2] = 255;
        o[3] = (unsigned char)(255.f * WheelClamp01(7.5f * u + .5f - hypotf((float)x + .5f - C, (float)y + .5f - C)) + .5f);
    }
}
/* WHEEL_BAKE_END */

static Texture2D WheelUpload(int N, bool (*fill)(unsigned char *, int, float), float k) {
    Texture2D tex = {0};
    Image img = GenImageColor(N, N, (Color){0, 0, 0, 0});
    if (!img.data) return tex;
    if (fill((unsigned char *)img.data, N, k)) {
        tex = LoadTextureFromImage(img);
        if (tex.id) { GenTextureMipmaps(&tex); SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR); }
    }
    UnloadImage(img);
    return tex;
}
static bool PuckFillBakeB(unsigned char *px, int N, float k) { PuckFillBake(px, N, k); return true; }

/* (Re)bake only when the size or display scale changes. */
static void EnsureWheelTextures(float diameter, float k) {
    int N = (int)roundf(diameter * k);
    if (N >= 16 && (gWheelTexN != N || gWheelTexK != k)) {
        if (gWheelTex.id) UnloadTexture(gWheelTex);
        gWheelTexN = N; gWheelTexK = k;
        gWheelTex = WheelUpload(N, WheelBake, k);
    }
    if (gPuckTexK != k || !gPuckTexN) {
        if (gPuckTex.id) UnloadTexture(gPuckTex);
        if (gPuckFillTex.id) UnloadTexture(gPuckFillTex);
        gPuckTexK = k; gPuckTexN = 1;
        gPuckTex = WheelUpload((int)roundf(PUCK_SPRITE_PT * k), PuckBake, k);
        gPuckFillTex = WheelUpload((int)roundf(PUCK_FILL_PT * k), PuckFillBakeB, k);
    }
}

static Texture2D LoadToolIconIco(const char *path) {
    Texture2D texture = {0};
#ifdef _WIN32
    const int size = 128;
    HICON icon = (HICON)LoadImageA(NULL, path, IMAGE_ICON, size, size, LR_LOADFROMFILE);
    if (!icon) return texture;
    HDC dc = CreateCompatibleDC(NULL);
    if (!dc) { DestroyIcon(icon); return texture; }
    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *dibPixels = NULL;
    HBITMAP dib = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &dibPixels, NULL, 0);
    if (!dib || !dibPixels) {
        if (dib) DeleteObject(dib);
        DeleteDC(dc); DestroyIcon(icon); return texture;
    }
    HGDIOBJ previous = SelectObject(dc, dib);
    RECT bounds = {0, 0, size, size};
    FillRect(dc, &bounds, (HBRUSH)GetStockObject(WHITE_BRUSH));
    DrawIconEx(dc, 0, 0, icon, size, size, 0, NULL, DI_NORMAL);

    Color *rgba = (Color *)malloc((size_t)size * size * sizeof(Color));
    if (rgba) {
        const unsigned char *bgra = (const unsigned char *)dibPixels;
        for (int i = 0; i < size * size; i++) {
            unsigned luminance = (bgra[i * 4 + 2] * 30u + bgra[i * 4 + 1] * 59u + bgra[i * 4] * 11u) / 100u;
            rgba[i] = (Color){255, 255, 255, (unsigned char)(255u - luminance)};
        }
        Image image = {rgba, size, size, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        texture = LoadTextureFromImage(image);
        free(rgba);
    }
    SelectObject(dc, previous);
    DeleteObject(dib);
    DeleteDC(dc);
    DestroyIcon(icon);
#else
    (void)path;
#endif
    return texture;
}

static Texture2D LoadAppLogoIco(const char *path) {
    Texture2D texture = {0};
#ifdef _WIN32
    const int size = 256;
    HICON icon = (HICON)LoadImageA(NULL, path, IMAGE_ICON, size, size, LR_LOADFROMFILE);
    if (!icon) return texture;
    HDC dc = CreateCompatibleDC(NULL);
    if (!dc) { DestroyIcon(icon); return texture; }
    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = size;
    info.bmiHeader.biHeight = -size;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void *dibPixels = NULL;
    HBITMAP dib = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &dibPixels, NULL, 0);
    if (!dib || !dibPixels) {
        if (dib) DeleteObject(dib);
        DeleteDC(dc); DestroyIcon(icon); return texture;
    }
    HGDIOBJ previous = SelectObject(dc, dib);
    memset(dibPixels, 0, (size_t)size * size * 4);
    DrawIconEx(dc, 0, 0, icon, size, size, 0, NULL, DI_NORMAL);
    Color *rgba = (Color *)malloc((size_t)size * size * sizeof(Color));
    Color *shinePixels = (Color *)malloc((size_t)size * size * sizeof(Color));
    if (rgba) {
        const unsigned char *bgra = (const unsigned char *)dibPixels;
        for (int i = 0; i < size * size; i++) {
            unsigned char alpha = bgra[i * 4 + 3];
            if (alpha == 0 && (bgra[i * 4] || bgra[i * 4 + 1] || bgra[i * 4 + 2])) alpha = 255;
            rgba[i] = (Color){bgra[i * 4 + 2], bgra[i * 4 + 1], bgra[i * 4], alpha};
            if (shinePixels) shinePixels[i] = (Color){255, 255, 255, alpha};
        }
        Image image = {rgba, size, size, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        texture = LoadTextureFromImage(image);
        if (shinePixels) {
            Image shineImage = {shinePixels, size, size, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            gAppLogoShine = LoadTextureFromImage(shineImage);
        }
        free(rgba);
    }
    free(shinePixels);
    SelectObject(dc, previous);
    DeleteObject(dib);
    DeleteDC(dc);
    DestroyIcon(icon);
#else
    (void)path;
#endif
    return texture;
}

static bool DrawAssetIcon(int k, Rectangle r, Color tint) {
    int slot = k == I_PALETTE ? 0 : k == I_LINK ? 1 : k == I_HAND ? 2 : k == I_POINTER ? 3 :
               k == I_MAGNET ? 4 : k == I_LIBRARY ? 5 : k == I_BLADE ? 6 :
               k == I_PLAYHEAD_CUT ? 7 : k == I_DISTORT ? 8 : k == I_PEN ? 9 : -1;
    if (slot < 0 || gToolIcons[slot].id == 0) return false;
    Texture2D tex = gToolIcons[slot];
    if (k == I_LINK) { r.x += r.width * .08f; r.y += r.height * .08f; r.width *= .84f; r.height *= .84f; }
    if (k == I_BLADE || k == I_PLAYHEAD_CUT) { r.x += r.width * .08f; r.y += r.height * .08f; r.width *= .84f; r.height *= .84f; }
    DrawTexturePro(tex, (Rectangle){0, 0, (float)tex.width, (float)tex.height}, r, (Vector2){0, 0}, 0.f, tint);
    return true;
}

static void LoadUiIcons(void) {
    const char *appDir = GetApplicationDirectory();
    for (int i = 0; i < 10; i++) {
        const char *path = TextFormat("%sIcons/Tools/%s", appDir, gToolIconFiles[i]);
        if (!FileExists(path)) path = TextFormat("Icons/Tools/%s", gToolIconFiles[i]);
        if (FileExists(path)) {
            gToolIcons[i] = LoadToolIconIco(path);
            if (gToolIcons[i].id) {   /* Mipmaps + trilinear keep every downscaled icon crisp. */
                GenTextureMipmaps(&gToolIcons[i]);
                SetTextureFilter(gToolIcons[i], TEXTURE_FILTER_TRILINEAR);
            }
        }
    }
    const char *filmPath = TextFormat("%sIcons/Tools/film-roll.ico", appDir);
    if (!FileExists(filmPath)) filmPath = "Icons/Tools/film-roll.ico";
    if (FileExists(filmPath)) {
        gFilmRollIcon = LoadToolIconIco(filmPath);
        if (gFilmRollIcon.id) { GenTextureMipmaps(&gFilmRollIcon); SetTextureFilter(gFilmRollIcon, TEXTURE_FILTER_TRILINEAR); }
    }
    const char *logoPath = TextFormat("%sIcons/Logo/Stella.ico", appDir);
    if (!FileExists(logoPath)) logoPath = "Icons/Logo/Stella.ico";
    if (FileExists(logoPath)) {
        gAppLogo = LoadAppLogoIco(logoPath);
        if (gAppLogo.id) { GenTextureMipmaps(&gAppLogo); SetTextureFilter(gAppLogo, TEXTURE_FILTER_TRILINEAR); }
        if (gAppLogoShine.id) { GenTextureMipmaps(&gAppLogoShine); SetTextureFilter(gAppLogoShine, TEXTURE_FILTER_TRILINEAR); }
    }
}

static void UnloadUiIcons(void) {
    for (int i = 0; i < 10; i++) if (gToolIcons[i].id) UnloadTexture(gToolIcons[i]);
    if (gFilmRollIcon.id) UnloadTexture(gFilmRollIcon);
    if (gKnobTexture.id) UnloadTexture(gKnobTexture);
    if (gWheelTex.id) UnloadTexture(gWheelTex);
    if (gPuckTex.id) UnloadTexture(gPuckTex);
    if (gPuckFillTex.id) UnloadTexture(gPuckFillTex);
    if (gAppLogo.id) UnloadTexture(gAppLogo);
    if (gAppLogoShine.id) UnloadTexture(gAppLogoShine);
}

static void DrawIcon(int k, Rectangle r, Color c, float v) {
    if (k == I_FILM && gFilmRollIcon.id) {
        DrawTexturePro(gFilmRollIcon, (Rectangle){0, 0, (float)gFilmRollIcon.width, (float)gFilmRollIcon.height},
                       r, (Vector2){0, 0}, 0.f, c);
        return;
    }
    /* Keep direct-drawn controls (notably the export aspect-ratio lock) on the
       exact same source artwork as the toolbar. Fall back to vectors if an ICO
       is unavailable, so non-Windows development builds remain usable. */
    if ((k == I_LINK || k == I_BLADE || k == I_PLAYHEAD_CUT || k == I_DISTORT || k == I_PEN) && DrawAssetIcon(k, r, c)) return;
    float x = roundf(r.x), y = roundf(r.y), w = roundf(r.width), h = roundf(r.height);
    float t = fmaxf(1.3f, w / 11.0f);
#define P(a, b) IconPoint(x, y, w, h, a, b, (k == I_RESET || k == I_ROT) ? v : 0.f)
#define LN(a, b, c2, d) DrawLineEx(P(a, b), P(c2, d), t, c)
    switch (k) {
    case I_PLUS:    LN(.22, .5, .78, .5); if (v > 0.01f) LN(.5, .5 - .28 * v, .5, .5 + .28 * v); break;
    case I_CHEV_R:  LN(.38, .2, .66, .5); LN(.66, .5, .38, .8); break;
    case I_CHEV_L:  LN(.62, .2, .34, .5); LN(.34, .5, .62, .8); break;
    case I_CHEV_UP: LN(.25, .62, .5, .38); LN(.5, .38, .75, .62); break;
    case I_CHEV_DN: LN(.25, .38, .5, .62); LN(.5, .62, .75, .38); break;
    case I_SEARCH:  Ring(P(.44, .44), .28 * w, t, c); LN(.65, .65, .88, .88); break;
    case I_LIBRARY: StrokeRR((Rectangle){x + .1f * w, y + .15f * h, .8f * w, .7f * h}, .12f * w, t, c);
                    LN(.31, .15, .31, .85); LN(.31, .38, .87, .38); LN(.31, .62, .87, .62); break;
    case I_UNDO:    Arc(P(.5, .58), .3f * w, t, 215, 450, c); LN(.254, .408, .254, .2); LN(.254, .408, .47, .408); break;
    case I_REDO:    Arc(P(.5, .58), .3f * w, t, 90, 325, c);  LN(.746, .408, .746, .2); LN(.746, .408, .53, .408); break;
    case I_EXPORT:  LN(.5, .62, .5, .14); LN(.5, .14, .32, .32); LN(.5, .14, .68, .32);
                    LN(.2, .6, .2, .86); LN(.2, .86, .8, .86); LN(.8, .86, .8, .6); break;
    case I_NOTE:    DrawCircleV(P(.3, .76), .13f * w, c); DrawCircleV(P(.72, .66), .13f * w, c);
                    LN(.4, .76, .4, .2); LN(.82, .66, .82, .1); LN(.4, .2, .82, .1); break;
    case I_PALETTE: Ring(P(.5, .5), .4f * w, t, c);
                    DrawCircleV(P(.34, .4), .06f * w, c); DrawCircleV(P(.52, .3), .06f * w, c);
                    DrawCircleV(P(.7, .42), .06f * w, c); DrawCircleV(P(.38, .65), .06f * w, c);
                    Ring(P(.66, .72), .1f * w, t * .8f, c); break;
    case I_GRADING: Ring(P(.5, .5), .4f * w, t, c);
                    DrawCircleV(P(.5, .32), .08f * w, c); DrawCircleV(P(.33, .62), .08f * w, c); DrawCircleV(P(.67, .62), .08f * w, c); break;
    case I_SLIDERS: LN(.1, .3, .9, .3); LN(.1, .7, .9, .7);
                    DrawCircleV(P(.65, .3), .11f * w, c); DrawCircleV(P(.35, .7), .11f * w, c); break;
    case I_SUN:     Ring(P(.5, .5), .2f * w, t, c);
                    for (int i = 0; i < 8; i++) { float a = i * PI / 4; float s = sinf(a), co = cosf(a);
                        DrawLineEx((Vector2){x + (.5f + .32f * co) * w, y + (.5f + .32f * s) * h},
                                   (Vector2){x + (.5f + .45f * co) * w, y + (.5f + .45f * s) * h}, t, c); } break;
    case I_DROP:    Arc(P(.5, .64), .30f * w, t, 327.6f, 572.4f, c); LN(.5, .08, .247, .479); LN(.5, .08, .753, .479); break;
    case I_MOUNTAIN:LN(.08, .8, .4, .28); LN(.4, .28, .7, .8); LN(.08, .8, .92, .8); LN(.6, .55, .72, .4); LN(.72, .4, .92, .8); break;
    case I_CROP:    LN(.3, .1, .3, .7); LN(.3, .7, .9, .7); LN(.1, .3, .7, .3); LN(.7, .3, .7, .9); break;
    case I_POS:     LN(.5, .08, .5, .36); LN(.5, .64, .5, .92); LN(.08, .5, .36, .5); LN(.64, .5, .92, .5); DrawCircleV(P(.5, .5), .05f * w, c); break;
    case I_SCALE:   LN(.12, .88, .88, .12); LN(.55, .12, .88, .12); LN(.88, .12, .88, .45); LN(.12, .55, .12, .88); LN(.12, .88, .45, .88); break;
    case I_RESET:
    case I_ROT: {
                    /* Rotate the complete circular-arrow mark as one unit.
                       The arrowhead points already use P(...), but the arc is
                       generated from angles, so its sweep must receive the
                       same rotation offset or it appears to stay stationary. */
                    Arc(P(.5, .5), .34f * w, t, 210.f + v, 500.f + v, c);
                    LN(.2, .33, .2, .1);
                    LN(.2, .33, .42, .33);
                } break;
    case I_LINK: {
                    /* Two open, interlocking chain links, drawn with a clean rounded stroke. */
                    CubicStroke(P(.43, .47), P(.50, .37), P(.58, .27), P(.65, .22), t, c);
                    CubicStroke(P(.65, .22), P(.78, .12), P(.90, .23), P(.85, .39), t, c);
                    CubicStroke(P(.85, .39), P(.81, .48), P(.72, .56), P(.65, .63), t, c);
                    CubicStroke(P(.35, .37), P(.27, .45), P(.19, .53), P(.15, .62), t, c);
                    CubicStroke(P(.15, .62), P(.10, .79), P(.24, .90), P(.39, .80), t, c);
                    CubicStroke(P(.39, .80), P(.47, .73), P(.54, .64), P(.57, .56), t, c);
                } break;
    case I_DISTORT: StrokeRR((Rectangle){x + .1f * w, y + .15f * h, .8f * w, .7f * h}, .14f * w, t, c);
                    LN(.1, .5, .9, .5); LN(.5, .15, .5, .5); break;
    case I_SKIP_B:  LN(.28, .2, .28, .8); LN(.76, .2, .4, .5); LN(.4, .5, .76, .8); break;
    case I_SKIP_F:  LN(.72, .2, .72, .8); LN(.24, .2, .6, .5); LN(.6, .5, .24, .8); break;
    case I_PLAY:    Tri(P(.3, .16), P(.3, .84), P(.84, .5), c); break;
    case I_PAUSE:  FillRR((Rectangle){x + .27f * w, y + .2f * h, .16f * w, .6f * h}, 1.f, c);
                    FillRR((Rectangle){x + .58f * w, y + .2f * h, .16f * w, .6f * h}, 1.f, c); break;
    case I_LOOP:    LN(.25, .35, .75, .35); LN(.75, .35, .75, .48); LN(.75, .65, .25, .65); LN(.25, .65, .25, .52);
                    LN(.66, .24, .78, .35); LN(.78, .35, .66, .46); LN(.34, .54, .22, .65); LN(.22, .65, .34, .76); break;
    case I_GRID: {
                    /* Minimal 2 x 2 layout glyph: independent rounded cells stay
                       distinct at small toolbar sizes and avoid the noisy 3 x 3 box. */
                    float cw = .29f * w, ch = .29f * h;
                    float cr = .065f * fminf(w, h);
                    StrokeRR((Rectangle){x + .16f * w, y + .16f * h, cw, ch}, cr, t, c);
                    StrokeRR((Rectangle){x + .55f * w, y + .16f * h, cw, ch}, cr, t, c);
                    StrokeRR((Rectangle){x + .16f * w, y + .55f * h, cw, ch}, cr, t, c);
                    StrokeRR((Rectangle){x + .55f * w, y + .55f * h, cw, ch}, cr, t, c);
                } break;
    case I_POINTER: LN(.28, .1, .28, .8); LN(.28, .8, .45, .64); LN(.45, .64, .7, .64); LN(.7, .64, .28, .1); break;
    case I_HAND:    StrokeRR((Rectangle){x + .28f * w, y + .42f * h, .44f * w, .42f * h}, .1f * w, t, c);
                    LN(.34, .42, .34, .16); LN(.45, .42, .45, .1); LN(.56, .42, .56, .16); LN(.66, .42, .66, .26); break;
    case I_BLADE:  LN(.16, .82, .74, .24); LN(.74, .24, .91, .07); LN(.91, .07, .78, .31);
                    LN(.78, .31, .28, .81); LN(.28, .81, .16, .82); LN(.32, .69, .44, .81); break;
    case I_PLAYHEAD_CUT: LN(.5, .08, .5, .92); LN(.13, .28, .38, .46); LN(.13, .72, .38, .54);
                    LN(.62, .46, .87, .28); LN(.62, .54, .87, .72); break;
    case I_CURVE: LN(.16,.78,.34,.75); LN(.34,.75,.42,.61); LN(.42,.61,.5,.5); LN(.5,.5,.58,.39); LN(.58,.39,.66,.25); LN(.66,.25,.84,.22); break;
    case I_TEXT:    LN(.2, .2, .8, .2); LN(.5, .2, .5, .84); LN(.2, .2, .2, .3); LN(.8, .2, .8, .3); LN(.38, .84, .62, .84); break;
    case I_PEN:     LN(.18, .82, .72, .28); LN(.72, .28, .84, .16); LN(.84, .16, .78, .42); LN(.78, .42, .18, .82); LN(.18, .82, .10, .90); DrawCircleV(P(.72, .28), t * 1.1f, c); break;
    case I_TRASH:   LN(.15, .25, .85, .25); LN(.4, .25, .4, .14); LN(.4, .14, .6, .14); LN(.6, .14, .6, .25);
                    LN(.25, .25, .3, .88); LN(.3, .88, .7, .88); LN(.7, .88, .75, .25); LN(.43, .4, .43, .75); LN(.57, .4, .57, .75); break;
    case I_KF_PREV: LN(.62, .2, .34, .5); LN(.34, .5, .62, .8); break;
    case I_KF_NEXT: LN(.38, .2, .66, .5); LN(.66, .5, .38, .8); break;
    case I_KF_MINUS_NEXT:
    case I_KF_PLUS_NEXT:
                    LN(.06, .5, .30, .5);
                    if (k == I_KF_PLUS_NEXT) LN(.18, .30, .18, .70);
                    LN(.43, .23, .58, .5); LN(.58, .5, .43, .77);
                    LN(.67, .23, .82, .5); LN(.82, .5, .67, .77); break;
    case I_KF_DIAMOND:
    case I_KF_DIAMOND_MINUS:
                    LN(.5, .0, .86, .5); LN(.86, .5, .5, 1.0);
                    LN(.5, 1.0, .14, .5); LN(.14, .5, .5, .0); break;
    case I_ZOOM_OUT:Ring(P(.44, .44), .3f * w, t, c); LN(.66, .66, .9, .9); LN(.3, .44, .58, .44); break;
    case I_ZOOM_IN: Ring(P(.44, .44), .3f * w, t, c); LN(.66, .66, .9, .9); LN(.3, .44, .58, .44); LN(.44, .3, .44, .58); break;
    case I_MAGNET:  {
                    float mt = fmaxf(2.f, t * 1.35f);
                    CubicStroke(P(.22, .25), P(.22, .58), P(.36, .79), P(.5, .79), mt, c);
                    CubicStroke(P(.5, .79), P(.64, .79), P(.78, .58), P(.78, .25), mt, c);
                    LN(.22, .28, .39, .28); LN(.61, .28, .78, .28);
                } break;
    case I_FILM: {
                    /* A proper film-frame mark: sprocket holes at both edges,
                       with a clear central frame rather than three bare bars. */
                    Rectangle body = {x + .13f * w, y + .08f * h, .74f * w, .84f * h};
                    StrokeRR(body, .09f * w, t, c);
                    LN(.32, .10, .32, .90); LN(.68, .10, .68, .90);
                    for (int row = 0; row < 3; row++) {
                        float cy = .24f + row * .26f;
                        FillRR((Rectangle){x + .17f * w, y + (cy - .045f) * h, .09f * w, .09f * h}, .025f * w, c);
                        FillRR((Rectangle){x + .74f * w, y + (cy - .045f) * h, .09f * w, .09f * h}, .025f * w, c);
                    }
                } break;
    case I_BOWTIE:  LN(.1, .22, .1, .78); LN(.1, .22, .5, .5); LN(.1, .78, .5, .5);
                    LN(.9, .22, .9, .78); LN(.9, .22, .5, .5); LN(.9, .78, .5, .5); break;
    case I_SPARKLE: {
        /* Four-point star with concave curved sides, drawn as one closed smooth path with round joins. */
        static const float tip[4][2] = {{.5f, .06f}, {.94f, .5f}, {.5f, .94f}, {.06f, .5f}};
        Vector2 prev = P(tip[0][0], tip[0][1]);
        float st = fmaxf(1.4f, w / 14.f);
        for (int q = 0; q < 4; q++) {
            const float *p0 = tip[q], *p2 = tip[(q + 1) & 3];
            float cx = .5f + (p0[0] + p2[0] - 1.f) * .12f, cy = .5f + (p0[1] + p2[1] - 1.f) * .12f;
            for (int sgm = 1; sgm <= 12; sgm++) {
                float u = sgm / 12.f, iu = 1.f - u;
                Vector2 cur = P(iu * iu * p0[0] + 2.f * iu * u * cx + u * u * p2[0],
                                iu * iu * p0[1] + 2.f * iu * u * cy + u * u * p2[1]);
                DrawLineEx(prev, cur, st, c);
                DrawCircleV(cur, st * .5f, c);
                prev = cur;
            }
        }
    } break;
    case I_BLUR: {
        Vector2 c0 = P(.5, .5);
        DrawCircleV(c0, w * .07f, c);
        for (int ring = 0; ring < 2; ring++) {
            float rad = w * (ring ? .46f : .26f); int n = ring ? 12 : 6;
            for (int d = 0; d < n; d++) {
                float ang = 6.2832f * d / n + (ring ? .26f : 0.f);
                DrawCircleV((Vector2){c0.x + cosf(ang) * rad, c0.y + sinf(ang) * rad}, w * (ring ? .05f : .06f), c);
            }
        }
    } break;
    case I_MINIMIZE: LN(.18, .5, .82, .5); break;
    case I_MAXIMIZE: StrokeRR((Rectangle){x + .2f * w, y + .2f * h, .6f * w, .6f * h}, 1.5f, t, c); break;
    case I_CLOSE: LN(.22, .22, .78, .78); LN(.78, .22, .22, .78); break;
    case I_ALIGN_LEFT:  LN(.18, .25, .82, .25); LN(.18, .45, .60, .45); LN(.18, .65, .76, .65); LN(.18, .82, .48, .82); break;
    case I_ALIGN_CENTER: LN(.15, .25, .85, .25); LN(.30, .45, .70, .45); LN(.20, .65, .80, .65); LN(.36, .82, .64, .82); break;
    case I_ALIGN_RIGHT: LN(.18, .25, .82, .25); LN(.40, .45, .82, .45); LN(.24, .65, .82, .65); LN(.52, .82, .82, .82); break;
    case I_BOLD: {
        Font iconFont = FontPx(2, 34);
        Vector2 textSize = MeasureTextEx(iconFont, "B", 34.f, 0.f);
        DrawTextEx(iconFont, "B", (Vector2){x + (w - textSize.x) * .5f, y + (h - textSize.y) * .5f}, 34.f, 0.f, c);
    } break;
    case I_ITALIC: {
        /* A compact italic-I mark: one oblique stem with short horizontal
           serif caps. Keeping both caps flat prevents the icon reading as Z. */
        float iconStroke = fmaxf(2.0f, t * 1.15f);
        DrawLineEx(P(.64, .20), P(.36, .80), iconStroke, c);
        DrawLineEx(P(.42, .20), P(.72, .20), iconStroke, c);
        DrawLineEx(P(.28, .80), P(.58, .80), iconStroke, c);
    } break;
    case I_UNDERLINE: {
        /* Match the typography toolbar: a readable U glyph with a separate
           baseline, not a tiny geometric bowl. */
        Font iconFont = FontPx(2, 34);
        const char *label = "U";
        Vector2 textSize = MeasureTextEx(iconFont, label, 34.f, 0.f);
        float fontX = x + (w - textSize.x) * .5f;
        float fontY = y + (h - textSize.y) * .5f - 1.f;
        DrawTextEx(iconFont, label, (Vector2){fontX, fontY}, 34.f, 0.f, c);
        DrawLineEx(P(.18, .91), P(.82, .91), fmaxf(1.5f, t * .95f), c);
    } break;
    default: break;
    }
#undef P
#undef LN
}


/* ------------------------------------------------------------------ */
/* custom elements                                                     */
/* ------------------------------------------------------------------ */
/* Draw the audio waveform for source time [srcStart, srcEnd] across `band`, one column per pixel,
   only for the columns that are on screen. Cost is bounded by the screen width, not the clip length. */
static void DrawWavePeaks(const WavePeaks *w, Rectangle band, float srcStart, float srcEnd) {
    if (!w || w->levels <= 0 || band.width < 1.f || band.height < 3.f || srcEnd <= srcStart) return;
    float x0 = fmaxf(band.x, 0.f), x1 = fminf(band.x + band.width, (float)GetScreenWidth());
    if (x1 <= x0) return;
    float span = srcEnd - srcStart, midY = band.y + band.height * .5f, maxH = (band.height - 2.f) * .5f;
    int first = (int)floorf(x0), last = (int)ceilf(x1);
    for (int x = first; x < last; x++) {
        float t0 = srcStart + ((float)x - band.x) / band.width * span;
        float t1 = srcStart + ((float)x + 1.f - band.x) / band.width * span;
        long b0 = (long)floorf(t0 * w->perSec), b1 = (long)ceilf(t1 * w->perSec);
        if (b1 <= b0) b1 = b0 + 1;
        if (b1 <= 0 || b0 >= w->count[0]) continue;
        if (b0 < 0) b0 = 0;
        if (b1 > w->count[0]) b1 = w->count[0];
        long n = b1 - b0; int k = 0;
        while (k + 1 < w->levels && (2L << k) <= n) k++;
        long i0 = b0 >> k, i1 = (b1 - 1) >> k;
        if (i1 >= w->count[k]) i1 = w->count[k] - 1;
        unsigned char peak = 0;
        for (long i = i0; i <= i1; i++) if (w->level[k][i] > peak) peak = w->level[k][i];
        float h = fmaxf(1.f, (float)peak / 255.f * maxH);
        DrawRectangleRec((Rectangle){(float)x, midY - h, 1.f, h * 2.f}, (Color){255, 255, 255, 235});
    }
}

/* The custom icon sheen temporarily narrows the active scissor. Keep the
   renderer's enclosing Clay clip in scope so the highlight never escapes a panel. */
static Rectangle gScis[16];
/* Clay element id owning each stack entry (0 = custom PushDrawScissor entry).
   Lets RenderUI ignore SCISSOR_END commands whose START was culled/skipped
   instead of popping an unrelated enclosing clip (e.g. the inspector viewport). */
static uint32_t gScisId[16];
static int gScisN;
static void ApplyScissor(void);

/* Temporarily intersect a custom preview with its own bounds while preserving
   any enclosing Clay panel/scroll clip. Used by animated transition thumbnails. */
static bool PushDrawScissor(Rectangle clip) {
    if (gScisN >= (int)(sizeof(gScis) / sizeof(gScis[0]))) return false;
    float x0 = floorf(clip.x), y0 = floorf(clip.y);
    float x1 = ceilf(clip.x + clip.width), y1 = ceilf(clip.y + clip.height);
    if (gScisN > 0) {
        Rectangle parent = gScis[gScisN - 1];
        x0 = fmaxf(x0, parent.x);
        y0 = fmaxf(y0, parent.y);
        x1 = fminf(x1, parent.x + parent.width);
        y1 = fminf(y1, parent.y + parent.height);
    }
    gScisId[gScisN] = 0;
    gScis[gScisN++] = (Rectangle){x0, y0, fmaxf(0.f, x1 - x0), fmaxf(0.f, y1 - y0)};
    ApplyScissor();
    return true;
}
static void PopDrawScissor(void) {
    if (gScisN > 0) gScisN--;
    EndScissorMode();
    ApplyScissor();
}

static void DrawToolbarIconArtwork(int icon, Rectangle bounds, Color tint) {
    if (!DrawAssetIcon(icon, bounds, tint)) DrawIcon(icon, bounds, tint, 1.f);
}

static void DrawClipCornerMask(Rectangle r, float radius, Color background) {
    if (r.width <= 0.f || r.height <= 0.f || radius <= 0.f) return;
    float rad = fminf(radius, fminf(r.width, r.height) * .5f);
    const int segments = 24;
    /* Paint only the four outside-corner wedges. The source thumbnail and
       waveform remain untouched, but now terminate on the same rounded edge
       as the clip body and selection border. */
    for (int corner = 0; corner < 4; corner++) {
        Vector2 center;
        Vector2 outside;
        float a0, a1;
        if (corner == 0) { center = (Vector2){r.x + rad, r.y + rad}; outside = (Vector2){r.x, r.y}; a0 = PI; a1 = 1.5f * PI; }
        else if (corner == 1) { center = (Vector2){r.x + r.width - rad, r.y + rad}; outside = (Vector2){r.x + r.width, r.y}; a0 = -0.5f * PI; a1 = 0.f; }
        else if (corner == 2) { center = (Vector2){r.x + r.width - rad, r.y + r.height - rad}; outside = (Vector2){r.x + r.width, r.y + r.height}; a0 = 0.f; a1 = 0.5f * PI; }
        else { center = (Vector2){r.x + rad, r.y + r.height - rad}; outside = (Vector2){r.x, r.y + r.height}; a0 = 0.5f * PI; a1 = PI; }
        Vector2 previous = {center.x + cosf(a0) * rad, center.y + sinf(a0) * rad};
        for (int segment = 1; segment <= segments; segment++) {
            float angle = a0 + (a1 - a0) * ((float)segment / (float)segments);
            Vector2 next = {center.x + cosf(angle) * rad, center.y + sinf(angle) * rad};
            DrawTriangle(outside, previous, next, background);
            previous = next;
        }
    }
}


/* ---- hover filter preview: tiny colour-grade shader, with a tint fallback if it cannot compile ---- */
static Shader gFilterShader;
static int gFilterShaderState;            /* 0 = not tried, 1 = ready, -1 = unavailable */
static int gFsSat, gFsCon, gFsBri, gFsMul, gFsAdd, gFsVig;
typedef struct { float sat, con, bri, mul[3], add[3], vig; } FilterGrade;
static const FilterGrade kFilterGrades[8] = {
    {1.00f, 1.00f,  0.00f, {1.00f, 1.00f, 1.00f}, {0.000f, 0.000f, 0.000f}, 0.00f},   /* none   */
    {1.45f, 1.12f,  0.02f, {1.02f, 1.00f, 1.00f}, {0.000f, 0.000f, 0.000f}, 0.00f},   /* vivid  */
    {0.00f, 1.25f, -0.02f, {1.00f, 1.00f, 1.00f}, {0.000f, 0.000f, 0.000f}, 0.18f},   /* noir   */
    {0.72f, 0.82f,  0.06f, {1.00f, 1.00f, 1.02f}, {0.030f, 0.030f, 0.045f}, 0.00f},   /* fade   */
    {1.06f, 1.02f,  0.01f, {1.10f, 1.00f, 0.86f}, {0.000f, 0.000f, 0.000f}, 0.00f},   /* warm   */
    {1.04f, 1.02f,  0.00f, {0.88f, 1.00f, 1.12f}, {0.000f, 0.000f, 0.000f}, 0.00f},   /* cool   */
    {0.90f, 1.20f, -0.02f, {1.07f, 1.00f, 0.92f}, {0.000f, 0.015f, 0.035f}, 0.22f},   /* cinema */
    {0.68f, 0.92f,  0.02f, {1.09f, 0.98f, 0.84f}, {0.035f, 0.018f, 0.000f}, 0.14f},   /* retro  */
};
static void StellaFilterShaderInit(void) {
    if (gFilterShaderState) return;
    static const char *fs =
        "#version 330\n"
        "in vec2 fragTexCoord; in vec4 fragColor; out vec4 finalColor;\n"
        "uniform sampler2D texture0; uniform vec4 colDiffuse;\n"
        "uniform float uSat, uCon, uBri, uVig; uniform vec3 uMul, uAdd;\n"
        "void main(){ vec4 t = texture(texture0, fragTexCoord); vec3 c = t.rgb;\n"
        "  float l = dot(c, vec3(0.2126, 0.7152, 0.0722)); c = mix(vec3(l), c, uSat);\n"
        "  c = (c - 0.5) * uCon + 0.5 + uBri; c = c * uMul + uAdd;\n"
        "  vec2 d = fragTexCoord - 0.5; c *= 1.0 - uVig * smoothstep(0.25, 0.75, length(d) * 1.35);\n"
        "  finalColor = vec4(clamp(c, 0.0, 1.0), t.a) * colDiffuse * fragColor; }\n";
    gFilterShader = LoadShaderFromMemory(NULL, fs);
    gFsSat = GetShaderLocation(gFilterShader, "uSat");
    gFsCon = GetShaderLocation(gFilterShader, "uCon");
    gFsBri = GetShaderLocation(gFilterShader, "uBri");
    gFsMul = GetShaderLocation(gFilterShader, "uMul");
    gFsAdd = GetShaderLocation(gFilterShader, "uAdd");
    gFsVig = GetShaderLocation(gFilterShader, "uVig");
    gFilterShaderState = (gFsSat >= 0 && gFsCon >= 0 && gFsMul >= 0) ? 1 : -1;
}
/* Draw the selected media thumbnail "cover"-fitted inside r with rounded corners and look idx applied. */
static void StellaFilterThumbDraw(Rectangle r, float rad, int idx, float alpha) {
    Texture2D tex = gFilterPreviewTex;
    if (!tex.id || tex.width <= 0 || tex.height <= 0) return;
    if (idx < 0 || idx > 7) idx = 0;
    const FilterGrade *g = &kFilterGrades[idx];
    float ta = (float)tex.width / (float)tex.height, ra = r.width / r.height;
    Rectangle src = {0, 0, (float)tex.width, (float)tex.height};
    if (ta > ra) { src.width = tex.height * ra; src.x = (tex.width - src.width) * .5f; }
    else         { src.height = tex.width / ra; src.y = (tex.height - src.height) * .5f; }
    Color tint = (Color){255, 255, 255, U8(255.f * alpha)};
    StellaFilterShaderInit();
    if (gFilterShaderState == 1) {
        SetShaderValue(gFilterShader, gFsSat, &g->sat, SHADER_UNIFORM_FLOAT);
        SetShaderValue(gFilterShader, gFsCon, &g->con, SHADER_UNIFORM_FLOAT);
        SetShaderValue(gFilterShader, gFsBri, &g->bri, SHADER_UNIFORM_FLOAT);
        SetShaderValue(gFilterShader, gFsVig, &g->vig, SHADER_UNIFORM_FLOAT);
        SetShaderValue(gFilterShader, gFsMul, g->mul, SHADER_UNIFORM_VEC3);
        SetShaderValue(gFilterShader, gFsAdd, g->add, SHADER_UNIFORM_VEC3);
        BeginShaderMode(gFilterShader);
        DrawTexturePro(tex, src, r, (Vector2){0, 0}, 0.f, tint);
        EndShaderMode();
    } else {
        /* Fallback: approximate the look with a multiplicative tint (noir = grey). */
        Color m = idx == 2 ? (Color){150, 150, 150, tint.a}
                           : (Color){U8(255.f * fminf(1.f, g->mul[0])), U8(255.f * fminf(1.f, g->mul[1])), U8(255.f * fminf(1.f, g->mul[2])), tint.a};
        DrawTexturePro(tex, src, r, (Vector2){0, 0}, 0.f, m);
    }
    DrawClipCornerMask(r, rad, (Color){25, 26, 30, 255});
}

static Color TimelineClipLaneBackground(int track) {
    (void)track;
    return (Color){25, 26, 29, 255};   /* single flat lane colour, matches TimelineTrackRow */
}

/* Library-panel gradient colour at a given screen y (for corner masks). */
static Color LibraryPanelColorAt(float y) {
    Clay_BoundingBox bb = Clay_GetElementData(CLAY_ID("Library")).boundingBox;
    float t = bb.height > 1.f ? (y - bb.y) / bb.height : 0.f;
    t = t < 0.f ? 0.f : t > 1.f ? 1.f : t;
    return (Color){(unsigned char)(28 + (21 - 28) * t + .5f), (unsigned char)(29 + (22 - 29) * t + .5f),
                   (unsigned char)(32 + (24 - 32) * t + .5f), 255};
}

typedef struct { unsigned rgb; Texture2D texture; bool ready; } StellaTextSwatchCache;
static StellaTextSwatchCache gTextSwatchCache[4];

static Texture2D StellaTextSwatchTexture(Color fill, int slot) {
    unsigned rgb = ((unsigned)fill.r << 16) | ((unsigned)fill.g << 8) | fill.b;
    slot = slot < 0 ? 0 : slot % 4;
    StellaTextSwatchCache *cache = &gTextSwatchCache[slot];
    if (cache->texture.id && cache->ready && cache->rgb == rgb) return cache->texture;
    const int swatchSize = 128;
    const int coverage = 8;
    Image image = GenImageColor(swatchSize, swatchSize, (Color){fill.r, fill.g, fill.b, 0});
    Color *pixels = (Color *)image.data;
    const float scale = (float)swatchSize / 64.f;
    const float cx = 31.5f * scale, cy = 31.5f * scale, outer = 30.f * scale, inner = 24.5f * scale;
    for (int y = 0; y < swatchSize; y++) for (int x = 0; x < swatchSize; x++) {
        unsigned rim = 0, red = 0, green = 0, blue = 0;
        for (int sy = 0; sy < coverage; sy++) for (int sx = 0; sx < coverage; sx++) {
            float dx = x + (sx + .5f) / coverage - cx, dy = y + (sy + .5f) / coverage - cy;
            float d2 = dx * dx + dy * dy;
            if (d2 <= outer * outer) {
                rim++;
                Color sample = d2 < inner * inner ? fill : (Color){246,247,250,255};
                red += sample.r; green += sample.g; blue += sample.b;
            }
        }
        Color c = rim ? (Color){(unsigned char)(red/rim),(unsigned char)(green/rim),(unsigned char)(blue/rim),255}
                      : (Color){fill.r,fill.g,fill.b,0};
        c.a = (unsigned char)(rim * 255u / (coverage * coverage));
        pixels[y * swatchSize + x] = c;
    }
    if (cache->texture.id) UpdateTexture(cache->texture,image.data);
    else cache->texture = LoadTextureFromImage(image);
    UnloadImage(image);
    if (cache->texture.id) SetTextureFilter(cache->texture, TEXTURE_FILTER_BILINEAR);
    cache->rgb = rgb; cache->ready = true;
    return cache->texture;
}

static void DrawCustom(Cust *cu, Rectangle r) {
    if (cu->kind == K_APP_LOGO) {
        if (gAppLogo.id) {
            Rectangle source = {0, 0, (float)gAppLogo.width, (float)gAppLogo.height};
            DrawTexturePro(gAppLogo, source, r, (Vector2){0, 0}, 0.f, WHITE);
            /* The highlight uses a white copy of the logo's alpha mask, so the
               moving sheen stays on the artwork and never flashes outside it. */
            if (gAppLogoShine.id && cu->v >= 0.f && cu->v <= 1.f && r.width > 1.f && r.height > 1.f) {
                const int slices = 11;
                float bandWidth = fmaxf(4.f, r.width * .38f);
                float step = bandWidth / (float)slices;
                float bandStart = r.x - bandWidth + cu->v * (r.width + bandWidth);
                for (int i = 0; i < slices; i++) {
                    float left = bandStart + step * (float)i;
                    float alpha = 138.f * sinf(((float)i + .5f) / (float)slices * PI);
                    BeginScissorMode((int)floorf(left), (int)floorf(r.y),
                                     (int)ceilf(step + 1.f), (int)ceilf(r.height));
                    DrawTexturePro(gAppLogoShine,
                                   (Rectangle){0, 0, (float)gAppLogoShine.width, (float)gAppLogoShine.height},
                                   r, (Vector2){0, 0}, 0.f, (Color){255, 255, 255, U8(alpha)});
                    EndScissorMode();
                    ApplyScissor();
                }
            }
        } else {
            FillRR(r, 7.f, (Color){20, 21, 25, 255});
            StrokeRR(r, 7.f, 1.f, (Color){64, 66, 73, 255});
        }
        return;
    }
    if (cu->kind < K_THUMB) {
        if (!DrawAssetIcon(cu->kind, r, RC(cu->a))) DrawIcon(cu->kind, r, RC(cu->a), cu->v);
        return;
    }
    switch (cu->kind) {
    case K_TOOL_ICON: {
        /* Only K_APP_LOGO carries the animated sweep; ordinary icons remain
           crisp and steady on hover. */
        DrawToolbarIconArtwork(cu->i, r, RC(cu->a));
    } break;

    case K_TEXT_SWATCH: {
        Texture2D texture = StellaTextSwatchTexture(RC(cu->a),cu->i);
        if (texture.id) DrawTexturePro(texture, (Rectangle){0,0,(float)texture.width,(float)texture.height},
            (Rectangle){r.x+1.f,r.y+1.f,r.width-2.f,r.height-2.f},(Vector2){0,0},0.f,WHITE);
    } break;

    case K_MEDIA_FOLDER: {
        /* Dark folder: near-black back panel with a rounded tab, grey front panel. */
        int binIndex = cu->i;
        if (binIndex < 0 || binIndex >= gMediaBinCount) break;
        float hover = cu->f;
        float fh = r.height - 6.f;
        float fw = fminf(r.width - 8.f, fh * 1.17f);
        fh = fw * .852f;
        Rectangle box = {r.x + (r.width - fw) * .5f, r.y + (r.height - fh) * .5f, fw, fh};
        float rad = fmaxf(3.f, fw * .075f);
        float backTop = box.y + fh * .097f;          /* top edge of the back panel (right of the tab) */
        float frontTop = box.y + fh * .174f;         /* top edge of the front panel */
        float tabEnd = box.x + fw * .40f;            /* where the tab starts to slope down */
        float slopeW = fw * .09f;
        Color backCol = (Color){30, 30, 32, 255};
        Color frontTopCol = (Color){88, 88, 90, 255};
        Color frontBotCol = (Color){74, 74, 76, 255};
        FillRR((Rectangle){box.x + 3.f, box.y + fh - 3.f, fw - 6.f, 7.f}, 4.f, (Color){0, 0, 0, 80});   /* soft shadow */
        /* back panel: rounded tab on the left, smooth slope, then the long back */
        FillRR((Rectangle){box.x, box.y, rad * 2.f + 2.f, backTop - box.y + rad * 2.f}, rad, backCol);
        DrawRectangleRec((Rectangle){box.x + rad, box.y, tabEnd - box.x - rad, backTop - box.y + rad}, backCol);
        int cols = (int)ceilf(slopeW);
        for (int c = 0; c < cols; c++) {
            float t0 = (float)c / cols, t1 = (float)(c + 1) / cols;
            float tm = (t0 + t1) * .5f, e = tm * tm * (3.f - 2.f * tm);      /* smoothstep */
            float top = box.y + (backTop - box.y) * e;
            DrawRectangleRec((Rectangle){tabEnd + t0 * slopeW, top, slopeW / cols + .6f, backTop - top + rad}, backCol);
        }
        FillRR((Rectangle){box.x, backTop, fw, box.y + fh - backTop}, rad, backCol);
        /* front panel */
        Rectangle front = {box.x, frontTop, fw, box.y + fh - frontTop};
        GradRR(front, rad, frontTopCol, frontBotCol);
        DrawLineEx((Vector2){front.x + rad, front.y + .5f}, (Vector2){front.x + front.width - rad, front.y + .5f},
                   1.f, (Color){120, 120, 124, 140});
        /* faint darker band along the bottom edge, like the reference */
        Rectangle band = {front.x + 1.f, front.y + front.height - fh * .11f, front.width - 2.f, fh * .11f - 1.f};
        FillRR(band, rad * .6f, (Color){0, 0, 0, 28});
        if (hover > .03f) StrokeRR(front, rad, 1.5f, (Color){232, 235, 242, U8(120 * hover)});
    } break;

    case K_THUMB: {
        int idx = (cu->i >> 4) & 255;
        bool selected = (cu->i & 1) != 0;
        bool imported = (cu->i & 0x1000) != 0;
        const char *key = imported && idx < gImportedCount ? gImported[idx].path : NULL;
        Color swatch = MediaSwatch(key, idx);
        Texture2D thumbnail = imported && idx < gImportedCount ? gImported[idx].thumbnail : (Texture2D){0};
        if (thumbnail.id) {
            DrawTexturePro(thumbnail, (Rectangle){0, 0, (float)thumbnail.width, (float)thumbnail.height}, r,
                           (Vector2){0, 0}, 0.f, WHITE);
            FillRR(r, 10, (Color){10, 12, 16, 25});
        } else GradRR(r, 10, ShadeMediaColor(swatch, .18f), ShadeMediaColor(swatch, -.22f));
        FillRR(r, 10, (Color){255, 255, 255, U8(20 * cu->f)});
        StrokeRR(r, 10, 1, (Color){255, 255, 255, U8(20 + 60 * cu->f)});
        if (cu->v > .5f) {
            /* Keep missing library items visible for diagnosis, but clearly unavailable. */
            FillRR(r, 10.f, (Color){18, 19, 22, 188});
            StrokeRR(r, 10.f, 1.f, (Color){91, 94, 103, 220});
            float badgeWidth = fminf(72.f, fmaxf(52.f, r.width - 16.f));
            Rectangle badge = {r.x + 8.f, r.y + r.height - 25.f, badgeWidth, 17.f};
            FillRR(badge, 5.f, (Color){42, 44, 50, 238});
            TxtAt(0, "MISSING", badge.x + 6.f, badge.y + 2.f, 10.f, (Color){174, 177, 185, 255});
        } else if (cu->f > .03f) {
            Rectangle pb = {r.x + r.width - 30, r.y + 6, 24, 24};
            FillRR(pb, 7, (Color){246, 246, 249, U8(255 * fminf(1.f, cu->f * 1.4f))});
            Color d = (Color){30, 31, 36, U8(255 * fminf(1.f, cu->f * 1.4f))};
            DrawLineEx((Vector2){pb.x + 7, pb.y + 12}, (Vector2){pb.x + 17, pb.y + 12}, 2.f, d);
            DrawLineEx((Vector2){pb.x + 12, pb.y + 7}, (Vector2){pb.x + 12, pb.y + 17}, 2.f, d);
        }
        /* Texture pixels are rectangular; paint the four corner wedges back to
           the exact panel colour before drawing the rounded selection contour. */
        DrawClipCornerMask(r, 10.f, LibraryPanelColorAt(r.y + r.height * .5f));
        if (selected) StrokeRR(r, 10.f, 2.25f, (Color){246, 246, 250, 235});
    } break;

    case K_IMPORT: {
        /* Ghost media tile: black placeholder that fills left -> right as the import
           progresses, revealing the preview frame as soon as it exists, with the
           clip duration badge shown in the same spot as on the finished tile. */
        int jobIndex = cu->i;
        ImportJob *job = jobIndex >= 0 && jobIndex < gImportJobCount ? &gImportJobs[jobIndex] : NULL;
        bool failed = cu->f > .5f;
        float progress = fmaxf(0.f, fminf(1.f, cu->v));
        const Color accent = {120, 170, 255, 255};

        FillRR(r, 10, (Color){0, 0, 0, 255});                       /* black placeholder */
        float fw = floorf(r.width * progress);
        if (!failed && fw > 1.f) {
            if (job && job->thumbnail.id) {
                /* Reveal only the already-loaded fraction of the preview, left to right. */
                Rectangle src = {0, 0, (float)job->thumbnail.width * progress, (float)job->thumbnail.height};
                Rectangle dst = {r.x, r.y, fw, r.height};
                DrawTexturePro(job->thumbnail, src, dst, (Vector2){0, 0}, 0.f, (Color){255, 255, 255, 235});
            } else {
                DrawRectangleGradientH((int)r.x, (int)r.y, (int)fw, (int)r.height,
                                       (Color){22, 23, 28, 255}, (Color){50, 53, 62, 255});
            }
            /* Soft leading edge so the wipe reads as motion. */
            float gw = fminf(18.f, fw);
            DrawRectangleGradientH((int)(r.x + fw - gw), (int)r.y, (int)gw, (int)r.height,
                                   (Color){accent.r, accent.g, accent.b, 0}, (Color){accent.r, accent.g, accent.b, 70});
            DrawRectangle((int)(r.x + fw - 1.f), (int)r.y, 2, (int)r.height, (Color){accent.r, accent.g, accent.b, 200});
        }
        /* Centre: percentage (or failure) with the current stage underneath. */
        char line[96];
        if (failed) snprintf(line, sizeof(line), "Import failed");
        else snprintf(line, sizeof(line), "%d%%", (int)(progress * 100.f + .5f));
        float lw = TxtW(1, line, 15.f);
        float cy = r.y + r.height * .5f - 12.f;
        TxtAt(1, line, r.x + (r.width - lw) * .5f + 1.f, cy + 1.f, 15.f, (Color){0, 0, 0, 160});   /* shadow keeps it legible over the preview */
        TxtAt(1, line, r.x + (r.width - lw) * .5f, cy, 15.f, failed ? (Color){226, 150, 150, 255} : (Color){240, 242, 247, 255});
        if (!failed && job && job->stage[0]) {
            float sw = TxtW(0, job->stage, 10.f);
            TxtAt(0, job->stage, r.x + (r.width - sw) * .5f + 1.f, cy + 21.f, 10.f, (Color){0, 0, 0, 160});
            TxtAt(0, job->stage, r.x + (r.width - sw) * .5f, cy + 20.f, 10.f, (Color){190, 194, 204, 255});
        }

        /* File name, trimmed on a character boundary so it always fits the tile. */
        char label[260];
        snprintf(label, sizeof(label), "%s", job ? job->name : "");
        float maxW = r.width - 12.f;
        while (TxtW(0, label, 9.5f) > maxW && strlen(label) > 4) {
            size_t n = strlen(label) - 1;
            while (n > 0 && ((unsigned char)label[n] & 0xC0) == 0x80) n--;   /* skip UTF-8 continuation bytes */
            label[n] = 0;
            if (n >= 3 && TxtW(0, label, 9.5f) <= maxW - TxtW(0, "...", 9.5f)) { strcat(label, "..."); break; }
        }
        TxtAt(0, label, r.x + 7.f, r.y + 7.f + 1.f, 9.5f, (Color){0, 0, 0, 170});
        TxtAt(0, label, r.x + 6.f, r.y + 7.f, 9.5f, (Color){200, 203, 212, 255});

        /* Duration badge: identical placement/style to a finished media tile. */
        if (!failed && job && job->hasDuration) {
            char dur[24];
            snprintf(dur, sizeof(dur), "%d:%02d", (int)job->duration / 60, (int)job->duration % 60);
            float tw = TxtW(1, dur, 12.5f);
            Rectangle badge = {r.x + 6.f, r.y + r.height - 6.f - 18.f, tw + 10.f, 18.f};
            FillRR(badge, 5, (Color){0, 0, 0, 150});
            TxtAt(1, dur, badge.x + 5.f, badge.y + 2.f, 12.5f, (Color){235, 237, 242, 255});
        }
        /* Clip the in-progress preview itself, not just its border, so its
           white/bright pixels cannot leave square corners during import. */
        DrawClipCornerMask(r, 10.f, LibraryPanelColorAt(r.y + r.height * .5f));
        StrokeRR(r, 10.f, 1.f, failed ? (Color){190, 96, 96, 200} : (Color){255, 255, 255, 38});
    } break;

    case K_TRANSITION: {
        /* Transition thumbnails are square. Clip every animated primitive to
           the rounded preview viewport so Iris/Spin/Slide never escape a tile. */
        const float inset = 1.5f;
        Rectangle frame = {r.x + inset, r.y + inset,
                           fmaxf(2.f, r.width - inset * 2.f),
                           fmaxf(2.f, r.height - inset * 2.f)};
        FillRR(frame, 6.f, (Color){236, 237, 241, 255});
        bool clipped = PushDrawScissor(frame);
        float t = fmaxf(0.f, fminf(1.f, cu->v));
        int kind = cu->i;
        if (kind == 0) {
            DrawRectangleRec((Rectangle){frame.x + frame.width * .5f, frame.y,
                                          frame.width * .5f, frame.height}, (Color){20, 21, 25, 255});
        } else if (kind == 1) {
            unsigned char shade = U8(236.f - 216.f * t);
            DrawRectangleRec(frame, (Color){shade, U8(237.f - 216.f * t), U8(241.f - 216.f * t), 255});
        } else if (kind == 2) {
            float blackAlpha = 255.f * (t < .5f ? t * 2.f : 1.f - (t - .5f) * 2.f);
            DrawRectangleRec(frame, (Color){0, 0, 0, U8(blackAlpha)});
        } else if (kind == 3 || kind == 5) {
            float reveal = frame.width * t;
            if (kind == 5) {
                float slideX = frame.x + (t - 1.f) * frame.width;
                DrawRectangleRec((Rectangle){slideX, frame.y, frame.width, frame.height}, (Color){20, 21, 25, 255});
            } else {
                DrawRectangleRec((Rectangle){frame.x, frame.y, reveal, frame.height}, (Color){20, 21, 25, 255});
            }
        } else if (kind == 4) {
            /* The radius reaches just past the square's farthest corner; the
               scissor creates a clean iris reveal without any out-of-tile paint. */
            float radius = sqrtf(frame.width * frame.width + frame.height * frame.height) * .52f * t;
            DrawCircleV((Vector2){frame.x + frame.width * .5f, frame.y + frame.height * .5f},
                        radius, (Color){20, 21, 25, 255});
        } else if (kind == 6) {
            float scale = .1f + .9f * t;
            Rectangle zoom = {frame.x + frame.width * (1.f - scale) * .5f,
                              frame.y + frame.height * (1.f - scale) * .5f,
                              frame.width * scale, frame.height * scale};
            DrawRectangleRec(zoom, (Color){20, 21, 25, 255});
        } else if (kind == 7) {
            float side = fmaxf(3.f, frame.height * (.08f + t * .78f));
            DrawRectanglePro((Rectangle){frame.x + frame.width * .5f, frame.y + frame.height * .5f, side, side},
                             (Vector2){side * .5f, side * .5f}, t * 360.f, (Color){20, 21, 25, 255});
        } else if (kind == 8) {
            for (int i = 0; i < 6; i++) {
                float alpha = 35.f + 25.f * sinf((float)i + t * 6.f);
                DrawRectangleRec((Rectangle){frame.x + frame.width * (float)i / 6.f, frame.y,
                                             frame.width / 6.f + 1.f, frame.height},
                                 (Color){20, 21, 25, U8(alpha)});
            }
        } else if (kind == 9) {
            const int cols = 8, rows = 8;
            for (int y = 0; y < rows; y++) for (int x = 0; x < cols; x++) {
                float revealAt = ((float)((x + y) % 2) * .45f) +
                                 ((float)(x + y) / (float)(cols + rows)) * .45f;
                if (t > revealAt)
                    DrawRectangleRec((Rectangle){frame.x + frame.width * (float)x / cols,
                                                 frame.y + frame.height * (float)y / rows,
                                                 frame.width / cols + 1.f, frame.height / rows + 1.f},
                                     (Color){20, 21, 25, 255});
            }
        }
        if (kind == 10) {
            /* Push: the incoming frame shoves the outgoing one out to the left. */
            float edge = frame.x + frame.width * (1.f - t);
            DrawRectangleRec((Rectangle){edge, frame.y, frame.x + frame.width - edge, frame.height}, (Color){20, 21, 25, 255});
            DrawRectangleRec((Rectangle){edge - 1.f, frame.y, 2.f, frame.height}, (Color){120, 124, 134, 255});
        } else if (kind == 11) {
            /* Flash: a bright burst peaks mid-way while the incoming frame fades in. */
            DrawRectangleRec(frame, (Color){20, 21, 25, U8(255.f * t)});
            float burst = sinf(t * PI);
            float cx = frame.x + frame.width * .5f, hw = frame.width * (.18f + .5f * burst);
            DrawRectangleGradientH((int)(cx - hw), (int)frame.y, (int)hw, (int)frame.height, (Color){255, 255, 255, 0}, (Color){255, 255, 255, U8(235.f * burst)});
            DrawRectangleGradientH((int)cx, (int)frame.y, (int)hw, (int)frame.height, (Color){255, 255, 255, U8(235.f * burst)}, (Color){255, 255, 255, 0});
        }
        if (clipped) PopDrawScissor();
        DrawClipCornerMask(frame, 6.f, RC(cu->a));
        StrokeRR(frame, 6.f, 1.f, (Color){255, 255, 255, 42});
    } break;

    case K_KNOB: {
        Vector2 c = {r.x + r.width / 2, r.y + r.height / 2};
        float scale = cu->b.r;
        float rad = (fminf(r.width, r.height) / 2 - 1) * scale;
        float hv = cu->f;
        float drawSize = fminf(r.width, r.height) * scale;
        Rectangle dst = {roundf(c.x - drawSize * .5f), roundf(c.y - drawSize * .5f),
                          roundf(drawSize), roundf(drawSize)};
        if (gKnobTexture.id)
            DrawTexturePro(gKnobTexture, (Rectangle){0, 0, (float)gKnobTexture.width, (float)gKnobTexture.height}, dst,
                           (Vector2){0, 0}, 0.f, WHITE);
        else {
            DrawCircleV(c, rad, (Color){31, 32, 36, 255});
            Ring(c, rad - .5f, 1.2f, (Color){88, 90, 98, 255});
        }
        float ang = (cu->v - .5f) * 4.7f;
        Vector2 d = {sinf(ang), -cosf(ang)};
        Vector2 p0 = {c.x + d.x * rad * .66f, c.y + d.y * rad * .66f};
        Vector2 p1 = {c.x + d.x * rad * .84f, c.y + d.y * rad * .84f};
        DrawLineEx((Vector2){p0.x + .8f, p0.y + .9f}, (Vector2){p1.x + .8f, p1.y + .9f}, 3.4f, (Color){0, 0, 0, 86});
        DrawLineEx(p0, p1, 3.2f, (Color){235, 237, 242, 72});
        DrawLineEx(p0, p1, 1.8f, (Color){245, 246, 249, 255});
        DrawCircleV(p0, 1.35f, (Color){245, 246, 249, 255});
        DrawCircleV(p1, 1.35f, (Color){245, 246, 249, 255});
    } break;

    case K_WHEEL: {
        /* b.r / b.g = puck position (unit disk), c = puck colour, v = coloured?, f = hover/drag */
        Vector2 c = {r.x + r.width / 2, r.y + r.height / 2};
        float rad = fminf(r.width, r.height) / 2 - 1;
        float k = fmaxf(1.f, gDpiScale);
        Color wt = {255, 255, 255, U8(fmaxf(0.f, fminf(255.f, cu->a.a)))};   /* a.a = fade alpha (255 = opaque) */
        float wal = wt.a / 255.f;
        EnsureWheelTextures(2.f * rad, k);
        /* The whole wheel is a single pre-baked texture (hue ring + soft centre + inset shadow + rim). */
        if (gWheelTex.id) {
            float dw = (float)gWheelTex.width / k;
            DrawTexturePro(gWheelTex, (Rectangle){0, 0, (float)gWheelTex.width, (float)gWheelTex.height},
                           (Rectangle){roundf(c.x - dw * .5f), roundf(c.y - dw * .5f), dw, dw}, (Vector2){0, 0}, 0.f, wt);
        } else DrawCircleV(c, rad, (Color){40, 41, 46, wt.a});
        /* Text colour wheels get the same crisp white edge as their round swatches. */
        if (cu->i != 0)
            DrawRing(c, fmaxf(0.f, rad - 1.0f), rad + .35f, 0.f, 360.f, 96, (Color){248, 249, 252, U8(245.f * wal)});
        /* Puck: soft shadow + white border + fill. Grows a little on hover and more while dragging. */
        Vector2 p = {c.x + cu->b.r * rad, c.y + cu->b.g * rad};
        float s = 1.f + .2f * cu->f;
        if (gPuckTex.id) {
            float sw = (float)gPuckTex.width / k * s;
            DrawTexturePro(gPuckTex, (Rectangle){0, 0, (float)gPuckTex.width, (float)gPuckTex.height},
                           (Rectangle){p.x - sw * .5f, p.y - sw * .5f, sw, sw}, (Vector2){0, 0}, 0.f, wt);
        } else DrawCircleV(p, 9.f * s, wt);
        Color fill = cu->v > .5f ? RC(cu->c) : (Color){220, 221, 226, 255};
        fill.a = U8(fill.a * wal);
        if (gPuckFillTex.id) {
            float fw = (float)gPuckFillTex.width / k * s;
            DrawTexturePro(gPuckFillTex, (Rectangle){0, 0, (float)gPuckFillTex.width, (float)gPuckFillTex.height},
                           (Rectangle){p.x - fw * .5f, p.y - fw * .5f, fw, fw}, (Vector2){0, 0}, 0.f, fill);
        } else DrawCircleV(p, 6.75f * s, fill);
    } break;

    case K_SWITCH: {
        float rad = r.height / 2;
        FillRR(r, rad, RC(Mix(RGB(44, 45, 51), C_ACCENT, cu->v)));
        StrokeRR(r, rad, 1, (Color){56, 58, 65, 255});
        float kx = r.x + rad + (r.width - 2 * rad) * cu->v;
        DrawCircleV((Vector2){kx, r.y + rad}, rad - 3.f + cu->f, (Color){226, 227, 231, 255});
    } break;

    case K_VSLIDER: {
        float x = r.x + r.width * .5f;
        float top = r.y + 9.f, bottom = r.y + r.height - 9.f;
        if (bottom < top) bottom = top;
        float y = bottom - (bottom - top) * fmaxf(0.f, fminf(1.f, cu->v));
        float hover = fmaxf(0.f, fminf(1.f, cu->f));
        /* rounded track + progress fill from the bottom up to the knob */
        FillRR((Rectangle){x - 2.f, top - 2.f, 4.f, bottom - top + 4.f}, 2.f, (Color){45, 47, 54, 255});
        if (bottom - y > .5f)
            FillRR((Rectangle){x - 2.f, y, 4.f, bottom - y + 2.f}, 2.f, (Color){150, 152, 160, 255});
        DrawCircleV((Vector2){x, y + 1.f}, 7.f + hover * .4f, (Color){0, 0, 0, 95});
        DrawCircleV((Vector2){x, y}, 6.f + hover * .4f, (Color){220, 222, 228, 255});
        DrawCircleV((Vector2){x, y}, 3.f, (Color){244, 245, 248, 255});
    } break;

    case K_SLIDER: {
        /* i bit0 = big, bit1 = gradient (a -> b), bit2 = rainbow,
           bit3 = progress fill from the CENTRE (bipolar), bit4 = 3-stop gradient (a -> c -> b).
           No gradient bits: dark track (a) + progress fill (b) from the left. */
        bool big = cu->i & 1, grad = cu->i & 2, rainbow = cu->i & 4, bip = cu->i & 8, tri = cu->i & 16;
        float th = big ? 6.f : 4.f, kr = big ? 8.5f : 7.f;
        float cy = r.y + r.height / 2;
        Rectangle tr = {r.x, cy - th / 2, r.width, th};
        Rectangle gr = {tr.x + th / 2, tr.y, tr.width - th, th};      /* gradient body, caps are round */
        if (rainbow) {
            Color cs[7] = {{240,60,60,255},{240,220,60,255},{60,220,90,255},{60,220,230,255},{70,100,250,255},{230,70,230,255},{240,60,60,255}};
            float sw = gr.width / 6.f;
            for (int i = 0; i < 6; i++)
                DrawRectangleGradientH((int)(gr.x + sw * i), (int)gr.y, (int)ceilf(sw), (int)th, cs[i], cs[i + 1]);
            DrawCircleV((Vector2){gr.x, cy}, th / 2, cs[0]);
            DrawCircleV((Vector2){gr.x + gr.width, cy}, th / 2, cs[6]);
        } else if (grad) {
            Color ca = RC(cu->a), cb = RC(cu->b), cm = RC(cu->c);
            if (tri) {
                int hw = (int)(gr.width / 2);
                DrawRectangleGradientH((int)gr.x, (int)gr.y, hw, (int)th, ca, cm);
                DrawRectangleGradientH((int)gr.x + hw, (int)gr.y, (int)(gr.width - hw), (int)th, cm, cb);
            } else {
                DrawRectangleGradientH((int)gr.x, (int)gr.y, (int)gr.width, (int)th, ca, cb);
            }
            DrawCircleV((Vector2){gr.x, cy}, th / 2, ca);
            DrawCircleV((Vector2){gr.x + gr.width, cy}, th / 2, cb);
        } else {
            FillRR(tr, th / 2, RC(cu->a));
            float kx = kr + (r.width - 2 * kr) * cu->v;
            if (bip) {
                float cx = r.width / 2.f, x0 = fminf(cx, kx), x1 = fmaxf(cx, kx);
                if (x1 - x0 > .5f) FillRR((Rectangle){r.x + x0, cy - th / 2, x1 - x0, th}, th / 2, RC(cu->b));
            } else {
                FillRR((Rectangle){r.x, cy - th / 2, kx, th}, th / 2, RC(cu->b));
            }
        }
        Vector2 kc = {r.x + kr + (r.width - 2 * kr) * cu->v, cy};
        DrawCircleV((Vector2){kc.x, kc.y + 1.f}, kr + cu->f + 1.f, (Color){0, 0, 0, 70});
        DrawCircleV(kc, kr + cu->f, (Color){244, 244, 246, 255});
    } break;

    case K_ROTRULER: {
        /* v = normalised marker position 0..1; box is 322 x 49, labels + pointer sit underneath */
        Rectangle box = {r.x, r.y, r.width, 49};
        GradRR(box, 14, (Color){11, 12, 14, 255}, (Color){15, 16, 18, 255});
        float x0 = box.x + RULER_L, x1 = box.x + box.width - RULER_R, cy = box.y + 24.5f;
        for (int i = 0; i <= 36; i++) {
            float px = x0 + (x1 - x0) * i / 36.f;
            if (i % 9 == 0)       DrawLineEx((Vector2){px, cy - 13.5f}, (Vector2){px, cy + 13.5f}, 1.7f, (Color){237, 237, 240, 255});
            else if (i % 3 == 0)  DrawLineEx((Vector2){px, cy - 7.5f},  (Vector2){px, cy + 7.5f},  1.7f, (Color){122, 123, 128, 255});
            else                  DrawLineEx((Vector2){px, cy - 5.f},   (Vector2){px, cy + 5.f},   1.5f, (Color){99, 100, 104, 255});
        }
        const char *lab[5] = {"-180\xC2\xB0", "-90\xC2\xB0", "0\xC2\xB0", "90\xC2\xB0", "180\xC2\xB0"};
        for (int i = 0; i < 5; i++) {
            float px = x0 + (x1 - x0) * (i * 9) / 36.f;
            TxtAt(0, lab[i], px - TxtW(0, lab[i], 17) / 2, box.y + 57, 17, RC(C_ICON));
        }
        float mx = x0 + (x1 - x0) * cu->v, my = cy + .5f;
        /* soft red glow: stacked translucent capsules */
        for (int k = 7; k >= 1; k--)
            FillRR((Rectangle){mx - 2 - k, my - 19 - k, 4 + 2 * k, 38 + 2 * k}, 2 + k, (Color){255, 59, 59, 7});
        FillRR((Rectangle){mx - 2, my - 19, 4, 38}, 2, (Color){255, 59, 59, 255});
        Tri((Vector2){mx, r.y + 79}, (Vector2){mx - 7, r.y + 89}, (Vector2){mx + 7, r.y + 89}, (Color){244, 244, 246, 255});
    } break;

    case K_RULER: {
        const float pps = TimelinePps();
        float bottom = r.y + r.height;
        int startSec = (int)floorf(-gTimelinePan / pps);
        if (startSec < 0) startSec = 0;
        for (int s = startSec;; s++) {
            float px = r.x + gTimelinePan + s * pps;
            if (px > r.x + r.width) break;
            if (px < r.x) continue;
            bool major = (s % 5 == 0);
            DrawLineEx((Vector2){px, bottom - (major ? 10 : 5)}, (Vector2){px, bottom}, 1.f, (Color){72, 75, 84, 255});
            if (major) { char b[16]; snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); TxtAt(0, b, px + 3, r.y + 3, 12, RC(C_MUTED)); }
        }
        gTimelineRulerOriginX = r.x;
        gPHPos = (Vector2){r.x + gTimelinePan + gPlayhead * pps, r.y + 4};
        gPH = gPHPos.x >= r.x && gPHPos.x <= r.x + r.width;
        gPHLen = r.height - 4 + cu->f;
    } break;

    case K_PREVIEW: {
        DrawRectangleRec(r, BLACK);
        if (gPreviewFrame.id) {
            DrawTexturePro(gPreviewFrame, (Rectangle){0, 0, (float)gPreviewFrame.width, (float)gPreviewFrame.height},
                           r, (Vector2){0, 0}, 0.f, WHITE);
        }
        if (gTimelineGrid) {
            Color grid = (Color){210, 214, 224, 70};
            DrawLineEx((Vector2){r.x + r.width / 3.f, r.y}, (Vector2){r.x + r.width / 3.f, r.y + r.height}, 1.f, grid);
            DrawLineEx((Vector2){r.x + 2.f * r.width / 3.f, r.y}, (Vector2){r.x + 2.f * r.width / 3.f, r.y + r.height}, 1.f, grid);
            DrawLineEx((Vector2){r.x, r.y + r.height / 3.f}, (Vector2){r.x + r.width, r.y + r.height / 3.f}, 1.f, grid);
            DrawLineEx((Vector2){r.x, r.y + 2.f * r.height / 3.f}, (Vector2){r.x + r.width, r.y + 2.f * r.height / 3.f}, 1.f, grid);
        }
        /* Text-frame handles belong to the Text tool. Keep Select-tool title hit-testing
           in UpdateTextToolBox, but hide the blue editor frame once T is deselected.
           During an in-progress drag, keep the overlay visible until release. */
        if (gTimelineTool == 3) {
            Rectangle textBox = gTextBoxDragging ? gTextBoxDragRect : gTextBoxScreenRect;
            bool showTextBox = gTextBoxDragging || (gTextTitleSelected && gTextBoxScreenRectValid);
            if (showTextBox && textBox.width > 1.f && textBox.height > 1.f) {
                /* Never paint outside the preview frame (a box hanging off the
                   frame used to spill over the neighbouring panels). */
                Rectangle limit = {r.x - 4.f, r.y - 4.f, r.width + 8.f, r.height + 8.f};
                Rectangle vis = GetCollisionRec(textBox, limit);
                if (vis.width > 1.f && vis.height > 1.f) {
                    DrawRectangleRec(vis, (Color){104, 157, 255, 18});
                    DrawRectangleLinesEx(vis, 1.5f, (Color){151, 187, 255, 235});
                    Vector2 corners[4] = {
                        {textBox.x, textBox.y}, {textBox.x + textBox.width, textBox.y},
                        {textBox.x, textBox.y + textBox.height},
                        {textBox.x + textBox.width, textBox.y + textBox.height}
                    };
                    for (int i = 0; i < 4; i++)
                        if (CheckCollisionPointRec(corners[i], limit))
                            DrawCircleV(corners[i], 3.5f, (Color){224, 235, 255, 255});
                }
                if (gTextInputFocused && gTextTitleSelected) PlutoDrawTextCaret();
            }
            if (gTextBoxMoving) {
                Color guide = (Color){255, 214, 102, 230};
                if (gTextSnapGuideX >= 0.f) DrawLineEx((Vector2){gTextSnapGuideX, r.y}, (Vector2){gTextSnapGuideX, r.y + r.height}, 1.f, guide);
                if (gTextSnapGuideY >= 0.f) DrawLineEx((Vector2){r.x, gTextSnapGuideY}, (Vector2){r.x + r.width, gTextSnapGuideY}, 1.f, guide);
            }
        }
        bool maskOwnerSelected = false;
        if (gPenClipId[0] && gMediaSelected < 0 && gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount) {
            const TimelineClipUi *maskOwner = &gTimelineClips[gTimelineSelected];
            const float playheadEpsilon = 0.5f / (float)fmaxf(1, gPreviewFps);
            bool playheadInsideOwner = gPlayhead >= maskOwner->start - playheadEpsilon &&
                gPlayhead <= maskOwner->start + maskOwner->duration + playheadEpsilon;
            maskOwnerSelected = maskOwner->track < TIMELINE_MAX_VIDEO_TRACKS && playheadInsideOwner &&
                strcmp(gPenClipId, maskOwner->id) == 0;
        }
        bool maskPathInProgress = maskOwnerSelected && gTimelineTool == 4 && !gPenPathClosed;
        bool showAppliedMaskOutline = maskOwnerSelected && gPenMaskEnabled && gPenPathClosed && gPenMaskOutlineVisible;
        if ((maskPathInProgress || showAppliedMaskOutline) && gPenPointCount > 0) {
            Color pen = (Color){255, 116, 170, 245};
            bool showNodes = maskOwnerSelected && gTimelineTool == 4 && (maskPathInProgress || gPenMaskOutlineVisible);
            bool nodeTool = showNodes && gCtrlDown;
            for (int i = 0; i < gPenPointCount; i++) {
                Vector2 point = {r.x + gPenPoints[i].x * r.width, r.y + gPenPoints[i].y * r.height};
                if (i > 0) {
                    Vector2 previous = {r.x + gPenPoints[i - 1].x * r.width, r.y + gPenPoints[i - 1].y * r.height};
                    DrawLineEx(previous, point, 2.f, pen);
                }
                if (showNodes) {
                    if (nodeTool) {
                        DrawCircleV(point, 7.f, (Color){14, 15, 18, 245});
                        DrawCircleLines((int)point.x, (int)point.y, 6.f, (Color){242, 244, 250, 245});
                        DrawCircleV(point, 2.8f, pen);
                    } else {
                        DrawCircleV(point, 4.f, (Color){18, 19, 23, 230});
                        DrawCircleV(point, 2.5f, pen);
                    }
                }
            }
            if (gPenPathClosed && gPenPointCount > 2) {
                Vector2 first = {r.x + gPenPoints[0].x * r.width, r.y + gPenPoints[0].y * r.height};
                Vector2 last = {r.x + gPenPoints[gPenPointCount - 1].x * r.width, r.y + gPenPoints[gPenPointCount - 1].y * r.height};
                DrawLineEx(last, first, 2.f, pen);
            }
        }
        DrawRectangleLinesEx(r, 1.5f, WHITE);
        Vector2 q[4] = {{r.x, r.y}, {r.x + r.width, r.y}, {r.x, r.y + r.height}, {r.x + r.width, r.y + r.height}};
        for (int i = 0; i < 4; i++) { DrawCircleV(q[i], 5.5f, WHITE); }
    } break;

    case K_CLIP: {
        int clipIndex = cu->i >> 1;
        TimelineClipUi *clip = clipIndex >= 0 && clipIndex < gTimelineClipCount ? &gTimelineClips[clipIndex] : NULL;
        bool audioOnly = clip && clip->track >= TIMELINE_MAX_VIDEO_TRACKS;
        bool hasAudio = clip && (clip->track >= TIMELINE_MAX_VIDEO_TRACKS || clip->hasAudio);
        bool mediaMissing = clip && !clip->isSubtitle && !clip->isTitle && clip->path[0] && !FileExists(clip->path);
        const char *mediaKey = clip ? (clip->groupId[0] ? clip->groupId : clip->path) : NULL;
        Color swatch = clip && clip->isAdjustment
            ? (Color){204, 105, 158, 255}
            : MediaSwatch(mediaKey, clipIndex);
        Texture2D wave = {0};
        if (clip && clip->mediaIndex >= 0 && clip->mediaIndex < gImportedCount)
            wave = gImported[clip->mediaIndex].waveform;

        Rectangle audioBand = {0};
        Rectangle thumbnailBand = r;
        if (audioOnly) {
            /* Match the separate-audio clip treatment exactly. */
            GradRR(r, 6, (Color){7, 21, 43, 255}, (Color){8, 69, 94, 255});
            audioBand = (Rectangle){r.x + 2.f, r.y + 2.f, fmaxf(0.f, r.width - 4.f), fmaxf(0.f, r.height - 4.f)};
        } else if (hasAudio && r.height >= 30.f) {
            /* Video thumbnails stop at the divider; the audio waveform gets its
               own blue gradient strip instead of being painted over the image. */
            float waveHeight = fminf(21.f, fmaxf(17.f, r.height * .38f));
            float splitY = r.y + r.height - waveHeight;
            thumbnailBand = (Rectangle){r.x, r.y, r.width, fmaxf(1.f, splitY - r.y)};
            audioBand = (Rectangle){r.x, splitY, r.width, waveHeight};
            GradRR(audioBand, 4.f, (Color){7, 21, 43, 255}, (Color){8, 69, 94, 255});
        } else if (!audioOnly) {
            GradRR(r, 6, ShadeMediaColor(swatch, .18f), ShadeMediaColor(swatch, -.22f));
        }

        if (!audioOnly) {
            bool drewThumb = false;
            if (clip && clip->mediaIndex >= 0 && clip->mediaIndex < gImportedCount) {
                Texture2D thumb = gImported[clip->mediaIndex].thumbnail;
                if (thumb.id && r.width >= 42.f && thumbnailBand.height >= 20.f) {
                    float tileW = fmaxf(48.f, thumbnailBand.height * ((float)thumb.width / fmaxf(1.f, (float)thumb.height)));
                    for (float tx = thumbnailBand.x; tx < thumbnailBand.x + thumbnailBand.width; tx += tileW) {
                        Rectangle dest = {tx, thumbnailBand.y, tileW + .5f, thumbnailBand.height};
                        DrawTexturePro(thumb, (Rectangle){0, 0, (float)thumb.width, (float)thumb.height}, dest,
                                       (Vector2){0, 0}, 0.f, (Color){255, 255, 255, 210});
                    }
                    FillRR(thumbnailBand, 5.f, (Color){8, 12, 20, 84});
                    drewThumb = true;
                }
            }
            if (!drewThumb && !hasAudio)
                GradRR(r, 6, ShadeMediaColor(swatch, .18f), ShadeMediaColor(swatch, -.22f));
        }

        /* Render the waveform before the fade overlay: drawing it afterwards
           used to hide the fade completely. Keep the video/audio split crisp. */
        if (hasAudio && clip && clip->mediaIndex >= 0 && clip->mediaIndex < gImportedCount &&
            gImported[clip->mediaIndex].peaks.levels > 0 && audioBand.width > 0.f && audioBand.height > 0.f) {
            float sp = clip->speed > 0.f ? clip->speed : 1.f;
            DrawWavePeaks(&gImported[clip->mediaIndex].peaks, audioBand, clip->sourceOffset,
                          clip->sourceOffset + clip->duration * sp);
        } else         if (wave.id && hasAudio && audioBand.width > 0.f && audioBand.height > 0.f) {
            /* Waveform pixels represent the full source file. A timeline trim
               changes sourceOffset + duration, so crop the source rectangle to
               that exact range instead of stretching the full waveform into
               the shorter on-timeline clip. */
            float sourceDuration = clip && clip->sourceDuration > 0.001f
                ? clip->sourceDuration
                : (clip ? clip->sourceOffset + clip->duration * (clip->speed > 0.f ? clip->speed : 1.f) : 0.f);
            float sourceStart = sourceDuration > 0.001f && clip
                ? fmaxf(0.f, fminf(1.f, clip->sourceOffset / sourceDuration)) : 0.f;
            float sourceEnd = sourceDuration > 0.001f && clip
                ? fmaxf(sourceStart, fminf(1.f, (clip->sourceOffset + clip->duration * (clip->speed > 0.f ? clip->speed : 1.f)) / sourceDuration)) : 1.f;
            float sourceWidth = fmaxf(1.f, (sourceEnd - sourceStart) * (float)wave.width);
            Rectangle waveformSource = {sourceStart * (float)wave.width, 0.f,
                                         fminf(sourceWidth, (float)wave.width - sourceStart * (float)wave.width),
                                         (float)wave.height};
            DrawTexturePro(wave, waveformSource, audioBand,
                           (Vector2){0, 0}, 0.f, (Color){255, 255, 255, 255});
        }
        if (!audioOnly && hasAudio && audioBand.height > 0.f) {
            DrawLineEx((Vector2){audioBand.x, audioBand.y},
                       (Vector2){audioBand.x + audioBand.width, audioBand.y},
                       1.f, (Color){190, 205, 225, 110});
        }

        /* A clear white 35% overlay makes audio fades readable against the
           dark waveform strip, without obscuring the thumbnail above it. */
        if (clip && hasAudio && audioBand.width > 12.f && audioBand.height > 4.f) {
            float pps = TimelinePps();
            Color fadeOverlay = (Color){255, 255, 255, 89};
            if (clip->audioFadeIn) {
                float fw = fminf(audioBand.width * .5f, fmaxf(0.f, clip->audioFadeInDuration) * pps);
                if (fw > 1.f) DrawTriangle((Vector2){audioBand.x, audioBand.y},
                                           (Vector2){audioBand.x, audioBand.y + audioBand.height},
                                           (Vector2){audioBand.x + fw, audioBand.y + audioBand.height * .5f}, fadeOverlay);
            }
            if (clip->audioFadeOut) {
                float fw = fminf(audioBand.width * .5f, fmaxf(0.f, clip->audioFadeOutDuration) * pps);
                if (fw > 1.f) DrawTriangle((Vector2){audioBand.x + audioBand.width, audioBand.y},
                                           (Vector2){audioBand.x + audioBand.width, audioBand.y + audioBand.height},
                                           (Vector2){audioBand.x + audioBand.width - fw, audioBand.y + audioBand.height * .5f}, fadeOverlay);
            }
        }

        if (clip) DrawClipCornerMask(r, 6.f, TimelineClipLaneBackground(clip->track));

        if (mediaMissing) {
            /* A restrained desaturated veil marks offline source media while
               retaining clip boundaries, timing, and selection affordances. */
            FillRR(r, 6.f, (Color){18, 19, 22, 150});
            StrokeRR(r, 6.f, 1.f, (Color){105, 108, 116, 210});
            if (r.width >= 58.f) {
                Rectangle offlineBadge = {r.x + 7.f, r.y + 5.f, fminf(64.f, r.width - 14.f), 16.f};
                FillRR(offlineBadge, 5.f, (Color){35, 37, 42, 230});
                TxtAt(0, "MISSING", offlineBadge.x + 5.f, offlineBadge.y + 2.f, 9.5f, (Color){184, 186, 192, 255});
            }
        }
        FillRR(r, 6, (Color){255, 255, 255, U8(18 * cu->f)});
        /* A subtle outline makes the selected clip visible without fighting
           the thumbnails, waveform or keyframe diamonds. */
        bool clipSelected = (cu->i & 1) != 0;
        if (clipSelected) StrokeRR(r, 6.f, 2.5f, (Color){245, 245, 250, 215});
        if (clip && clip->hasMask && !audioOnly && r.width >= 34.f && r.height >= 24.f) {
            /* Bookmark ribbon: a narrow vertical tag with a notched tail,
               rather than the old square badge with a downward pointer. */
            Rectangle ribbon = {r.x + r.width - 19.f, r.y + 3.f, 12.f, 18.f};
            bool outlineVisible = TimelineMaskOutlineVisible(clip->id);
            Color ribbonColor = outlineVisible ? (Color){223, 157, 192, 255} : (Color){111, 91, 108, 255};
            Vector2 a = {ribbon.x, ribbon.y};
            Vector2 b = {ribbon.x + ribbon.width, ribbon.y};
            Vector2 c = {ribbon.x + ribbon.width, ribbon.y + ribbon.height};
            Vector2 d = {ribbon.x + ribbon.width * .5f, ribbon.y + ribbon.height - 4.f};
            Vector2 e = {ribbon.x, ribbon.y + ribbon.height};
            DrawTriangle(a, b, d, ribbonColor);
            DrawTriangle(a, d, e, ribbonColor);
            DrawTriangle(b, c, d, ribbonColor);
            Color edge = outlineVisible ? (Color){255, 225, 241, 235} : (Color){167, 148, 164, 210};
            DrawLineEx(a, b, 1.f, edge);
            DrawLineEx(b, c, 1.f, edge);
            DrawLineEx(c, d, 1.f, edge);
            DrawLineEx(d, e, 1.f, edge);
            DrawLineEx(e, a, 1.f, edge);
        }
        if (clip && !audioOnly && r.width >= 26.f && (clipSelected || cu->f > .12f)) {
            /* Premiere-style trim affordances: softly rounded handles sit just
               inside the edge, keeping the hit target readable without making
               the clip border look like a square white frame. */
            float gripH = fminf(25.f, fmaxf(14.f, r.height - 12.f));
            float gripY = r.y + (r.height - gripH) * .5f;
            float alpha = 112.f + 72.f * fmaxf(cu->f, clipSelected ? .55f : 0.f);
            Rectangle leftGrip = {r.x + 2.f, gripY, 5.f, gripH};
            Rectangle rightGrip = {r.x + r.width - 7.f, gripY, 5.f, gripH};
            Color gripFill = (Color){238, 239, 244, U8(alpha)};
            Color gripEdge = (Color){24, 25, 29, U8(115.f + 70.f * cu->f)};
            FillRR(leftGrip, 2.5f, gripFill);
            FillRR(rightGrip, 2.5f, gripFill);
            StrokeRR(leftGrip, 2.5f, .8f, gripEdge);
            StrokeRR(rightGrip, 2.5f, .8f, gripEdge);
        }
    } break;

    case K_SCROLLBAR: {
        /* v = scroll position 0..1, f = visible fraction (>=1 means nothing to scroll) */
        if (cu->f >= .999f) break;
        float th = fmaxf(30.f, r.height * cu->f);
        float ty = r.y + (r.height - th) * cu->v;
        FillRR((Rectangle){r.x, ty, r.width, th}, r.width / 2, (Color){84, 87, 96, 255});
    } break;

    case K_PILL: {
        int n = cu->i > 0 ? cu->i : 4;
        FillRR(r, 14, (Color){12, 13, 15, 255});
        if (n == 2) StrokeRR(r, 14, 1, (Color){30, 32, 37, 255});
        float tw = (r.width - 8.f - 4.f * (n - 1)) / (float)n;
        Rectangle p = {r.x + 4.f + cu->v * (tw + 4.f), r.y + 4.f, tw, r.height - 8.f};
        GradRR(p, 11, (Color){52, 54, 61, 255}, (Color){38, 39, 45, 255});
        DrawRectangle((int)(p.x + 7.f), (int)p.y + 1, (int)fmaxf(1.f, p.width - 14.f), 1, (Color){255, 255, 255, 26});
        StrokeRR(p, 11, 1, (Color){58, 60, 67, 255});
    } break;

    case K_RAISED: {
        /* Raised surface: soft drop shadow, top-lit gradient, bright inner top edge, 1px outline.
           a = top colour, b = bottom colour, c = outline (alpha 0 = none), v = corner radius, f = hover 0..1.
           i = 1: flat card (just a hairline gradient + outline, no shadow). */
        float rad = cu->v;
        if (cu->i == 1) {
            GradRR(r, rad, RC(cu->a), RC(cu->b));
            StrokeRR(r, rad, 1, RC(cu->c));
            break;
        }
        FillRR((Rectangle){r.x, r.y + 3.f, r.width, r.height}, rad, (Color){0, 0, 0, 60});
        FillRR((Rectangle){r.x, r.y + 2.f, r.width, r.height}, rad, (Color){0, 0, 0, 110});
        GradRR(r, rad, RC(cu->a), RC(cu->b));
        GradRR((Rectangle){r.x, r.y + r.height * .6f, r.width, r.height * .4f}, rad, (Color){0, 0, 0, 0}, (Color){0, 0, 0, 40});
        DrawRectangle((int)(r.x + rad * .6f), (int)r.y + 1, (int)fmaxf(1.f, r.width - rad * 1.2f), 1,
                      (Color){255, 255, 255, U8(46 + 20 * cu->f)});
        StrokeRR(r, rad, 1, RC(cu->c));
    } break;

    case K_FILTER: {
        /* a,b gradient, c sun colour, f hover, i = selected | (filter index << 1).
           Hovering shows the selected media's thumbnail with the look applied; otherwise the gradient tile. */
        float rad = 13.f;
        int sel = cu->i & 1, idx = cu->i >> 1;
        float pv = cu->f * cu->f * (3.f - 2.f * cu->f);                  /* eased hover */
        bool hasThumb = gFilterPreviewTex.id != 0 && pv > .01f;
        FillRR((Rectangle){r.x, r.y + 3.f, r.width, r.height}, rad, (Color){0, 0, 0, 90});
        GradRR(r, rad, RC(cu->a), RC(cu->b));
        if (!hasThumb || pv < .99f)
            DrawCircleV((Vector2){r.x + r.width * .72f, r.y + r.height * .26f}, r.width * .12f, RC(cu->c));
        if (hasThumb) {
            StellaFilterThumbDraw(r, rad, idx, pv);
        } else {
            GradRR((Rectangle){r.x, r.y, r.width, r.height * .5f}, rad, (Color){255, 255, 255, 30}, (Color){255, 255, 255, 0});
            GradRR((Rectangle){r.x, r.y + r.height * .55f, r.width, r.height * .45f}, rad, (Color){0, 0, 0, 0}, (Color){0, 0, 0, 55});
        }
        FillRR(r, rad, (Color){255, 255, 255, U8(22 * cu->f * (hasThumb ? .25f : 1.f))});
        StrokeRR(r, rad, 1.f, (Color){255, 255, 255, 34});
        if (sel) {
            StrokeRR((Rectangle){r.x - 2, r.y - 2, r.width + 4, r.height + 4}, rad + 2.f, 2, (Color){240, 241, 245, 255});
        }
    } break;

    case K_CHIP: {
        Vector2 c = {r.x + r.width / 2, r.y + r.height / 2};
        float rad = r.width / 2;
        if (cu->i) {
            for (int i = 0; i < 36; i++)
                DrawCircleSector(c, rad, i * 10.f, i * 10.f + 11.f, 3, ColorFromHSV(fmodf(i * 10.f + 90.f, 360.f), .72f, .92f));
            DrawCircleV(c, rad * .42f, (Color){240, 240, 244, 30});
        } else {
            DrawCircleV(c, rad, RC(cu->a));
        }
    } break;

    case K_SPLIT: {
        /* v = activity 0..1 (hover/drag), i = 1 for a vertical bar (resizes width) */
        if (cu->v < .01f) break;
        Color ac = (Color){64, 120, 255, U8(230 * cu->v)};
        if (cu->i) FillRR((Rectangle){r.x + r.width / 2 - 1.f, r.y, 2.f, r.height}, 1.f, ac);
        else       FillRR((Rectangle){r.x, r.y + r.height / 2 - 1.f, r.width, 2.f}, 1.f, ac);
    } break;

    case K_GLOW: {
        /* link toggle backdrop. v = linked amount 0..1 (soft blue glow), f = white hover/press alpha */
        Vector2 c = {r.x + r.width / 2, r.y + r.height / 2};
        if (cu->f > .5f) DrawCircleV(c, r.width / 2, (Color){255, 255, 255, U8(cu->f * (1.f - cu->v))});
        if (cu->v > .01f) {
            Color g = RC(cu->a);
            float a = 36.f * cu->v;
            DrawCircleV(c, 14.f, (Color){g.r, g.g, g.b, U8(a)});
            for (int i = 0; i < 10; i++)
                DrawRing(c, 14.f + i, 15.f + i, 0, 360, 48, (Color){g.r, g.g, g.b, U8(a * (1.f - (i + .5f) / 10.f))});
        }
    } break;

    case K_BLIP: {
        /* small status dot with a soft halo */
        Vector2 c = {r.x + r.width / 2, r.y + r.height / 2};
        Color g = RC(cu->a);
        for (int i = 0; i < 7; i++)
            DrawCircleV(c, 3.f + i * 1.1f, (Color){g.r, g.g, g.b, U8(26.f * (1.f - i / 7.f))});
        DrawCircleV(c, 3.f, g);
    } break;

    case K_ROT_ICON:
        DrawIcon(cu->i, r, RC(cu->a), cu->v);
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Clay -> raylib renderer (with nested scissor stack)                 */
/* ------------------------------------------------------------------ */
/* ---- dragging a media tile out of the library: a card with its thumbnail and name follows the pointer,
   and the cursor becomes a closed "grabbing" hand. The timeline draws its own drop preview, so the card
   steps aside once that preview is visible. ---- */
static bool gMediaDragCardActive;           /* true while a library drag is under way (pointer has moved) */
static void DrawMediaDragCard(void) {
    static int lastIndex = -1;
    static Vector2 pressAt;
    static bool moved;
    int idx = gMediaDragIndex;
    bool valid = idx >= 0 && idx < gImportedCount && IsMouseButtonDown(MOUSE_BUTTON_LEFT);
    if (!valid) { lastIndex = -1; moved = false; }
    Vector2 m = GetMousePosition();
    if (valid) {
        if (idx != lastIndex) { lastIndex = idx; pressAt = m; moved = false; }
        if (!moved && fabsf(m.x - pressAt.x) + fabsf(m.y - pressAt.y) > 6.f) moved = true;   /* a plain click is not a drag */
    }
    gMediaDragCardActive = valid && moved;
    if (!gMediaDragCardActive) return;
    /* The main loop maps this to Windows' native pointing-hand cursor. */
    gHand = true;

    if (!gMediaDropPreviewVisible) {
        ImportedMedia *media = &gImported[idx];
        const float cw = 184.f, ch = 46.f, pad = 6.f, thumbW = 44.f, thumbH = ch - pad * 2.f;
        float x = m.x + 20.f, y = m.y + 16.f;
        if (x + cw > (float)GetScreenWidth() - 8.f) x = m.x - 20.f - cw;
        if (y + ch > (float)GetScreenHeight() - 8.f) y = m.y - 16.f - ch;
        Rectangle card = {x, y, cw, ch};
        FillRR((Rectangle){card.x, card.y + 3.f, card.width, card.height}, 12.f, (Color){0, 0, 0, 90});
        FillRR(card, 12.f, (Color){28, 29, 34, 245});
        StrokeRR(card, 12.f, 1.f, (Color){62, 64, 72, 255});
        Rectangle thumb = {card.x + pad, card.y + pad, thumbW, thumbH};
        if (media->thumbnail.id) {
            Texture2D t = media->thumbnail;
            DrawTexturePro(t, (Rectangle){0, 0, (float)t.width, (float)t.height}, thumb, (Vector2){0, 0}, 0.f, WHITE);
        } else GradRR(thumb, 7, (Color){92, 112, 166, 255}, (Color){53, 82, 139, 255});
        StrokeRR(thumb, 7, 1.f, (Color){255, 255, 255, 28});
        char label[96];                       /* room for the "..." appended to a 63-char name */
        snprintf(label, 64, "%s", media->name);
        const float size = 15.f, maxW = cw - pad * 2.f - thumbW - 10.f - 6.f;
        size_t n = strlen(label);
        if (TxtW(0, label, size) > maxW) {
            while (n > 1 && TxtW(0, label, size) > maxW) {
                n--;
                while (n > 1 && ((unsigned char)label[n] & 0xC0) == 0x80) n--;
                label[n] = 0;
                strcat(label, "...");
                if (TxtW(0, label, size) <= maxW) break;
                label[n] = 0;
            }
        }
        TxtAt(0, label, thumb.x + thumbW + 10.f, card.y + (ch - size) * .5f - 1.f, size, (Color){236, 236, 240, 255});
    }
}

static void ApplyScissor(void) {
    if (gScisN > 0) {
        Rectangle s = gScis[gScisN - 1];
        BeginScissorMode((int)s.x, (int)s.y, (int)s.width, (int)s.height);
    }
}

static void DrawTimelinePlayhead(float x, float top, float height) {
    Color red = {240, 62, 72, 255};
    Vector2 origin = {x, top + 4.f};
    DrawLineEx(origin, (Vector2){x, origin.y + height}, 1.6f, red);
    DrawRectangleRec((Rectangle){x - 5.f, top, 10.f, 8.f}, red);
    Tri((Vector2){x - 5.f, top + 8.f}, (Vector2){x + 5.f, top + 8.f},
        (Vector2){x, top + 14.f}, red);
}

static void DrawTimelineKeyframeDiamond(Vector2 center, float radius, Color fill) {
    const Color outline = {13, 14, 17, 255};
    const float border = fminf(2.4f, radius * .3f);
    const int stepsPerCorner = 8;
    Vector2 corners[4] = {
        {center.x, center.y - radius}, {center.x + radius, center.y},
        {center.x, center.y + radius}, {center.x - radius, center.y}
    };
    Vector2 outer[32], inner[32];
    for (int corner = 0; corner < 4; corner++) {
        Vector2 vertex = corners[corner];
        Vector2 previous = corners[(corner + 3) & 3];
        Vector2 next = corners[(corner + 1) & 3];
        float previousLength = hypotf(previous.x - vertex.x, previous.y - vertex.y);
        float nextLength = hypotf(next.x - vertex.x, next.y - vertex.y);
        float outerRound = fminf(3.4f, radius * .28f);
        float innerRadius = radius - border;
        float innerRound = fminf(2.5f, innerRadius * .28f);
        Vector2 outerStart = {
            vertex.x + (previous.x - vertex.x) * outerRound / previousLength,
            vertex.y + (previous.y - vertex.y) * outerRound / previousLength
        };
        Vector2 outerEnd = {
            vertex.x + (next.x - vertex.x) * outerRound / nextLength,
            vertex.y + (next.y - vertex.y) * outerRound / nextLength
        };
        Vector2 innerVertex = {
            center.x + (vertex.x - center.x) * innerRadius / radius,
            center.y + (vertex.y - center.y) * innerRadius / radius
        };
        Vector2 innerPrevious = {
            center.x + (previous.x - center.x) * innerRadius / radius,
            center.y + (previous.y - center.y) * innerRadius / radius
        };
        Vector2 innerNext = {
            center.x + (next.x - center.x) * innerRadius / radius,
            center.y + (next.y - center.y) * innerRadius / radius
        };
        Vector2 innerStart = {
            innerVertex.x + (innerPrevious.x - innerVertex.x) * innerRound / (previousLength * innerRadius / radius),
            innerVertex.y + (innerPrevious.y - innerVertex.y) * innerRound / (previousLength * innerRadius / radius)
        };
        Vector2 innerEnd = {
            innerVertex.x + (innerNext.x - innerVertex.x) * innerRound / (nextLength * innerRadius / radius),
            innerVertex.y + (innerNext.y - innerVertex.y) * innerRound / (nextLength * innerRadius / radius)
        };
        for (int step = 0; step < stepsPerCorner; step++) {
            float t = (float)step / (float)stepsPerCorner;
            float oneMinusT = 1.f - t;
            int point = corner * stepsPerCorner + step;
            outer[point] = (Vector2){
                oneMinusT * oneMinusT * outerStart.x + 2.f * oneMinusT * t * vertex.x + t * t * outerEnd.x,
                oneMinusT * oneMinusT * outerStart.y + 2.f * oneMinusT * t * vertex.y + t * t * outerEnd.y
            };
            inner[point] = (Vector2){
                oneMinusT * oneMinusT * innerStart.x + 2.f * oneMinusT * t * innerVertex.x + t * t * innerEnd.x,
                oneMinusT * oneMinusT * innerStart.y + 2.f * oneMinusT * t * innerVertex.y + t * t * innerEnd.y
            };
        }
    }
    /* Fill each perimeter wedge directly. This keeps the diamond visible on
       raylib versions whose triangle-fan API differs, while preserving the
       rounded outline and inset fill. */
    /* Outline-only diamond: a thin dark rim keeps it readable over any
       thumbnail, then the coloured ring sits on top and the middle stays open. */
    for (int i = 0; i < 32; i++) {
        int next = (i + 1) & 31;
        DrawLineEx(outer[i], outer[next], 1.6f, outline);
    }
    for (int i = 0; i < 32; i++) {
        int next = (i + 1) & 31;
        Tri(outer[i], outer[next], inner[i], fill);
        Tri(outer[next], inner[next], inner[i], fill);
    }
    /* Fill the center as well, so the keyframe remains easy to spot over clip art. */
    for (int i = 0; i < 32; i++) {
        int next = (i + 1) & 31;
        Tri(center, inner[i], inner[next], fill);
    }
}

static void RenderUI(Clay_RenderCommandArray cmds) {
    gPH = false;
    gScisN = 0;
    for (int i = 0; i < cmds.length; i++) {
        Clay_RenderCommand *rc = Clay_RenderCommandArray_Get(&cmds, i);
        Clay_BoundingBox bb = rc->boundingBox;
        Rectangle r = {bb.x, bb.y, bb.width, bb.height};
        switch (rc->commandType) {
        case CLAY_RENDER_COMMAND_TYPE_RECTANGLE: {
            Clay_RectangleRenderData *d = &rc->renderData.rectangle;
            Clay_Color bc = d->backgroundColor;
            if (bc.r == 27 && bc.g == 28 && bc.b == 31 && bc.a == 255)
                GradRR(r, d->cornerRadius.topLeft, (Color){28, 29, 32, 255}, (Color){21, 22, 24, 255});
            else FillRR(r, d->cornerRadius.topLeft, RC(bc));
        } break;
        case CLAY_RENDER_COMMAND_TYPE_BORDER: {
            Clay_BorderRenderData *d = &rc->renderData.border;
            Color c = RC(d->color);
            float rad = d->cornerRadius.topLeft;
            if (d->width.left && d->width.left == d->width.right && d->width.left == d->width.top && d->width.left == d->width.bottom) {
                StrokeRR(r, rad, d->width.left, c);
            } else {
                if (d->width.top)    DrawRectangleRec((Rectangle){r.x, r.y, r.width, d->width.top}, c);
                if (d->width.bottom) DrawRectangleRec((Rectangle){r.x, r.y + r.height - d->width.bottom, r.width, d->width.bottom}, c);
                if (d->width.left)   DrawRectangleRec((Rectangle){r.x, r.y, d->width.left, r.height}, c);
                if (d->width.right)  DrawRectangleRec((Rectangle){r.x + r.width - d->width.right, r.y, d->width.right, r.height}, c);
            }
        } break;
        case CLAY_RENDER_COMMAND_TYPE_TEXT: {
            Clay_TextRenderData *d = &rc->renderData.text;
            char buf[512]; int n = d->stringContents.length < 511 ? d->stringContents.length : 511;
            memcpy(buf, d->stringContents.chars, n); buf[n] = 0;
            int px = PxOf(d->fontId, (float)d->fontSize);
            DrawTextEx(FontPx(d->fontId, px), buf, (Vector2){roundf(r.x), roundf(r.y)}, (float)px / fmaxf(1.f, gDpiScale), d->letterSpacing, RC(d->textColor));
        } break;
        case CLAY_RENDER_COMMAND_TYPE_SCISSOR_START: {
            float x0 = rc->renderData.clip.horizontal ? roundf(r.x) : 0.f;
            float y0 = rc->renderData.clip.vertical ? roundf(r.y) : 0.f;
            float x1 = rc->renderData.clip.horizontal ? roundf(r.x + r.width) : (float)GetScreenWidth();
            float y1 = rc->renderData.clip.vertical ? roundf(r.y + r.height) : (float)GetScreenHeight();
            if (gScisN > 0) {
                Rectangle p = gScis[gScisN - 1];
                x0 = fmaxf(x0, p.x); y0 = fmaxf(y0, p.y);
                x1 = fminf(x1, p.x + p.width); y1 = fminf(y1, p.y + p.height);
            }
            Rectangle n = {x0, y0, fmaxf(0.f, x1 - x0), fmaxf(0.f, y1 - y0)};
            if (gScisN < 16) { gScisId[gScisN] = rc->id; gScis[gScisN++] = n; }
            ApplyScissor();
        } break;
        case CLAY_RENDER_COMMAND_TYPE_SCISSOR_END: {
            /* Pop only the entry that this END belongs to. If its START was
               never pushed (culled off-screen, or stack full) leave the
               enclosing clips alone; popping here is what made scrolled
               content escape the inspector panel. */
            int match = -1;
            for (int k = gScisN - 1; k >= 0; k--) {
                if (gScisId[k] == rc->id && rc->id != 0) { match = k; break; }
            }
            if (match >= 0) {
                gScisN = match;
                EndScissorMode();
                ApplyScissor();
            }
        } break;
        case CLAY_RENDER_COMMAND_TYPE_CUSTOM: {
            Cust *cu = (Cust *)rc->renderData.custom.customData;
            if (cu) DrawCustom(cu, r);
        } break;
        default: break;
        }
    }
    if (gScisN > 0) { gScisN = 0; EndScissorMode(); }
    if (gMediaDropPreviewVisible && gMediaDropPreview.width > 0.f) {
        /* This overlay is drawn after Clay's scissor stack is closed, so apply
           the timeline viewport clip explicitly; otherwise it paints over a
           docked panel when the ghost extends past the timeline's right edge. */
        Clay_BoundingBox viewportBox = Clay_GetElementData(CLAY_ID("TrackViewport")).boundingBox;
        if (viewportBox.width > 0.f && viewportBox.height > 0.f) {
            BeginScissorMode((int)viewportBox.x, (int)viewportBox.y,
                             (int)viewportBox.width, (int)viewportBox.height);
            Rectangle ghost = gMediaDropPreview;
            bool audioGhost = gMediaDropPreviewClip >= 0
                ? (gMediaDropPreviewClip < gTimelineClipCount && gTimelineClips[gMediaDropPreviewClip].track >= TIMELINE_MAX_VIDEO_TRACKS)
                : (gMediaDropPreviewMedia >= 0 && gMediaDropPreviewMedia < gImportedCount && strcmp(gImported[gMediaDropPreviewMedia].kind, "audio") == 0);
            int mediaIndex = gMediaDropPreviewClip >= 0 && gMediaDropPreviewClip < gTimelineClipCount
                ? gTimelineClips[gMediaDropPreviewClip].mediaIndex : gMediaDropPreviewMedia;
            if (audioGhost) GradRR(ghost, 6, (Color){7, 21, 43, 142}, (Color){8, 69, 94, 142});
            else if (mediaIndex >= 0 && mediaIndex < gImportedCount && gImported[mediaIndex].thumbnail.id) {
                Texture2D thumb = gImported[mediaIndex].thumbnail;
                DrawTexturePro(thumb, (Rectangle){0, 0, (float)thumb.width, (float)thumb.height}, ghost,
                               (Vector2){0, 0}, 0.f, (Color){255, 255, 255, 118});
                FillRR(ghost, 6, (Color){14, 18, 28, 105});
            } else GradRR(ghost, 6, (Color){92, 112, 166, 128}, (Color){53, 82, 139, 128});
            FillRR(ghost, 6, (Color){255, 255, 255, 24});
            StrokeRR(ghost, 6, 1.f, (Color){220, 226, 244, 130});
            EndScissorMode();
        }
    }
    /* Keyframe diamonds are an overlay pass so clip titles, thumbnails and
       other timeline content can never paint over them. */
    {
        Clay_BoundingBox viewportBox = Clay_GetElementData(CLAY_ID("TrackViewport")).boundingBox;
        if (viewportBox.width > 0.f && viewportBox.height > 0.f)
            BeginScissorMode((int)viewportBox.x, (int)viewportBox.y,
                             (int)viewportBox.width, (int)viewportBox.height);
        for (int clipIndex = 0; clipIndex < gTimelineClipCount; clipIndex++) {
            if (!gTimelineClipDeclared[clipIndex]) continue;
            TimelineClipUi *clip = &gTimelineClips[clipIndex];
            Clay_BoundingBox bb = Clay_GetElementData(CLAY_IDI("TimelineClip", clipIndex)).boundingBox;
            if (bb.width <= 0.f || bb.height <= 0.f) continue;
            Rectangle r = {bb.x, bb.y, bb.width, bb.height};
            Clay_BoundingBox ruler = Clay_GetElementData(CLAY_ID("Ruler")).boundingBox;
            Clay_BoundingBox lane = Clay_GetElementData(CLAY_IDI("TrackLane", clip->track)).boundingBox;
            for (int k = 0; k < clip->keyframeCount; k++) {
                float time = clip->keyframes[k].time;
                if (time < clip->start - .001f || time > clip->start + clip->duration + .001f) continue;
                /* Keep diamonds on the same pixel-per-second axis as the
                   playhead, even when a short clip is drawn wider than its
                   actual duration at low timeline zoom. */
                float originX = ruler.width > 0.f ? ruler.x : lane.x;
                float x = (ruler.width > 0.f || lane.width > 0.f) ? originX + gTimelinePan + time * TimelinePps()
                                           : r.x + (time - clip->start) * TimelinePps();
                float y = r.y + r.height * .5f;
                static const Color tabColors[KF_TAB_COUNT] = {
                    {42, 77, 136, 255},    /* Transform: Deep Blue    #2A4D88 */
                    {177, 187, 200, 255},  /* Colors:    Glacial Salt #B1BBC8 */
                    {124, 148, 184, 255},  /* Effects:   Ocean City   #7C94B8 */
                    {217, 217, 216, 255}   /* Text:      Concerto     #D9D9D8 */
                };
                unsigned tabMask = TimelineKeyframeTabMask(&clip->keyframes[k]);
                for (int tab = 0; tab < KF_TAB_COUNT; tab++)
                    if (tabMask & (1u << tab))
                        DrawTimelineKeyframeDiamond((Vector2){x, y + TimelineKeyframeTabOffsetY(tab)}, 8.f, tabColors[tab]);
            }
        }
        if (viewportBox.width > 0.f && viewportBox.height > 0.f) EndScissorMode();
    }
    /* Draw the playhead over the keyframe markers so it stays visible at intersections. */
    if (gPH) DrawTimelinePlayhead(gPHPos.x, gPHPos.y - 4.f, gPHLen);
    for (int i = 0; i < gTransitionButtonCount; i++) {
        TransitionButton *button = &gTransitionButtons[i];
        Rectangle r = button->rect;                       /* 24px badge centred on the cut */
        Vector2 mouse = GetMousePosition();
        Vector2 centre = {r.x + r.width * .5f, r.y + r.height * .5f};
        float radius = r.width * .5f;
        float dx = mouse.x - centre.x, dy = mouse.y - centre.y;
        bool overBadge = dx * dx + dy * dy <= radius * radius;
        /* Unapplied joins only reveal their plus while hovered (small grace zone + quick fade). */
        static float plusFade[64];
        float graceR = radius + 4.f;
        bool nearBadge = dx * dx + dy * dy <= graceR * graceR;
        float *fade = &plusFade[i & 63];
        *fade += ((nearBadge ? 1.f : 0.f) - *fade) * fminf(1.f, fmaxf(0.f, gDt) * 16.f);
        if (!button->applied && *fade < .02f) continue;
        float reveal = button->applied ? 1.f : *fade;
        bool overBar = button->applied && CheckCollisionPointRec(mouse, button->durationRect);
        if (button->applied) {
            Rectangle span = button->durationRect;
            if (span.width > 1.f && span.height > 2.f) {
                /* Soft range that fades in towards the cut instead of an outlined box:
                   its width is the effective duration and it meets the badge at the edit. */
                unsigned char hi = (overBar || overBadge) ? 120 : 92;
                DrawRectangleGradientH((int)span.x, (int)span.y, (int)span.width, (int)span.height,
                                       (Color){94, 160, 220, 0}, (Color){94, 160, 220, hi});
                DrawRectangleRec((Rectangle){span.x + span.width - 1.5f, span.y, 1.5f, span.height},
                                 (Color){205, 225, 247, 220});
            }
        }
        {
            /* Unapplied joins show a plus; once a transition is applied it becomes the
               hollow bow-tie. Both are outline-only (no disc fill) with a soft glow. */
            bool on = button->applied;
            float k = overBadge ? 1.f : (on ? .85f : .6f);
            Color ink = {236, 238, 243, U8(255.f * k * reveal)};
            for (int g = 0; g < 5; g++)
                DrawRing(centre, radius + g, radius + g + 1.f, 0, 360, 40,
                         (Color){200, 215, 240, U8((on ? 34.f : 18.f) * (overBadge ? 1.5f : 1.f) * (1.f - g / 5.f) * reveal)});
            DrawCircleV(centre, radius, (Color){0, 0, 0, U8(70.f * reveal)});
            DrawRing(centre, radius - 1.2f, radius, 0, 360, 40, ink);
            if (on) {
                float h = 4.6f, w = 5.6f;
                Vector2 a1 = {centre.x - w, centre.y - h}, a2 = {centre.x - w, centre.y + h}, a3 = {centre.x - .8f, centre.y};
                Vector2 b1 = {centre.x + w, centre.y - h}, b2 = {centre.x + w, centre.y + h}, b3 = {centre.x + .8f, centre.y};
                DrawLineEx(a1, a2, 1.4f, ink); DrawLineEx(a1, a3, 1.4f, ink); DrawLineEx(a2, a3, 1.4f, ink);
                DrawLineEx(b1, b2, 1.4f, ink); DrawLineEx(b1, b3, 1.4f, ink); DrawLineEx(b2, b3, 1.4f, ink);
            } else {
                DrawLineEx((Vector2){centre.x - 5.f, centre.y}, (Vector2){centre.x + 5.f, centre.y}, 1.5f, ink);
                DrawLineEx((Vector2){centre.x, centre.y - 5.f}, (Vector2){centre.x, centre.y + 5.f}, 1.5f, ink);
            }
        }
    }
    if (gLFadeA > 2.f && gLFadeR.width > 0.f)
        FillRR(gLFadeR, 0, (Color){23, 24, 28, U8(gLFadeA)});   /* = C_PANEL */
    if (gSB) FillRR(gSBR, 2, (Color){92, 95, 104, 255});
    if (gMediaHoverName[0] && gMediaHoverRect.width > 0.f) {
        Vector2 mouse = GetMousePosition();
        /* Measure with the same size TxtAt draws with, and ellipsize so the label never leaves the box. */
        static char shown[272];
        snprintf(shown, sizeof(shown), "%s", gMediaHoverName);
        const float maxText = 330.f;
        if (TxtW(0, shown, 13.f) > maxText) {
            size_t n = strlen(shown);
            while (n > 1) {
                n--;
                while (n > 0 && ((unsigned char)shown[n] & 0xC0) == 0x80) n--;
                shown[n] = 0;
                char probe[280];
                snprintf(probe, sizeof(probe), "%s...", shown);
                if (TxtW(0, probe, 13.f) <= maxText) { strcat(shown, "..."); break; }
            }
        }
        float tw = TxtW(0, shown, 13.f), th = 24.f;
        Rectangle tip = {mouse.x + 14.f, mouse.y + 16.f, tw + 22.f, th};
        if (tip.x + tip.width > GetScreenWidth() - 6.f) tip.x = mouse.x - tip.width - 12.f;
        if (tip.y + tip.height > GetScreenHeight() - 6.f) tip.y = mouse.y - tip.height - 12.f;
        FillRR(tip, 6.f, (Color){27, 28, 32, 245});
        StrokeRR(tip, 6.f, 1.f, (Color){68, 70, 78, 245});
        TxtAt(0, shown, tip.x + 11.f, tip.y + 4.f, 13.f, (Color){237, 237, 240, 255});
    }
}

static void DrawPreviewQualityDropdown(void) {
    float t = gPreviewMenuT;
    if (t < .01f || gPreviewQualityRect.width <= 0.f) return;
    const int options[] = {240, 480, 720, 1080};
    Rectangle box = {gPreviewQualityRect.x + gPreviewQualityRect.width - 96.f,
                     gPreviewQualityRect.y - 134.f + 8.f * (1.f - t), 96.f, 128.f};
    Vector2 mouse = GetMousePosition();
    bool over = mouse.x >= box.x && mouse.x <= box.x + box.width && mouse.y >= box.y && mouse.y <= box.y + box.height;
    if (over && gPreviewMenuOpen) gHand = true;
    FillRR(box, 9.f, (Color){24, 25, 28, U8(255.f * t)});
    StrokeRR(box, 9.f, 1.f, (Color){54, 56, 62, U8(255.f * t)});
    for (int i = 0; i < 4; i++) {
        Rectangle row = {box.x + 4.f, box.y + 4.f + i * 30.f, box.width - 8.f, 28.f};
        bool rowHover = gPreviewMenuOpen && mouse.x >= row.x && mouse.x <= row.x + row.width && mouse.y >= row.y && mouse.y <= row.y + row.height;
        if (options[i] == gPreviewRes) FillRR(row, 6.f, (Color){45, 47, 53, U8(255.f * t)});
        else if (rowHover) FillRR(row, 6.f, (Color){37, 39, 44, U8(255.f * t)});
        char label[16]; snprintf(label, sizeof(label), "%dp", options[i]);
        Color txt = options[i] == gPreviewRes ? RC(C_TEXT) : RC(C_DIM); txt.a = U8(txt.a * t);
        TxtAt(0, label, row.x + 12.f, row.y + 6.f, 14.f, txt);
        if (options[i] == gPreviewRes) {
            Color check = (Color){224, 226, 231, U8(255.f * t)};
            DrawLineEx((Vector2){row.x + row.width - 17.f, row.y + 14.f}, (Vector2){row.x + row.width - 13.f, row.y + 18.f}, 1.6f, check);
            DrawLineEx((Vector2){row.x + row.width - 13.f, row.y + 18.f}, (Vector2){row.x + row.width - 7.f, row.y + 10.f}, 1.6f, check);
        }
    }
}

static void DrawPreviewFpsDropdown(void) {
    float t = gPreviewFpsMenuT;
    if (t < .01f || gPreviewFpsRect.width <= 0.f) return;
    const int options[] = {24, 30, 60};
    Rectangle box = {gPreviewFpsRect.x + gPreviewFpsRect.width - 88.f,
                     gPreviewFpsRect.y - 102.f + 8.f * (1.f - t), 88.f, 98.f};
    Vector2 mouse = GetMousePosition();
    bool over = mouse.x >= box.x && mouse.x <= box.x + box.width && mouse.y >= box.y && mouse.y <= box.y + box.height;
    if (over && gPreviewFpsMenuOpen) gHand = true;
    FillRR(box, 9.f, (Color){24, 25, 28, U8(255.f * t)});
    StrokeRR(box, 9.f, 1.f, (Color){54, 56, 62, U8(255.f * t)});
    for (int i = 0; i < 3; i++) {
        Rectangle row = {box.x + 4.f, box.y + 4.f + i * 30.f, box.width - 8.f, 28.f};
        bool rowHover = gPreviewFpsMenuOpen && mouse.x >= row.x && mouse.x <= row.x + row.width && mouse.y >= row.y && mouse.y <= row.y + row.height;
        if (options[i] == gPreviewFps) FillRR(row, 6.f, (Color){45, 47, 53, U8(255.f * t)});
        else if (rowHover) FillRR(row, 6.f, (Color){37, 39, 44, U8(255.f * t)});
        char label[16]; snprintf(label, sizeof(label), "%d fps", options[i]);
        Color txt = options[i] == gPreviewFps ? RC(C_TEXT) : RC(C_DIM); txt.a = U8(txt.a * t);
        TxtAt(0, label, row.x + 11.f, row.y + 6.f, 13.f, txt);
        if (options[i] == gPreviewFps) {
            Color check = (Color){224, 226, 231, U8(255.f * t)};
            DrawLineEx((Vector2){row.x + row.width - 17.f, row.y + 14.f}, (Vector2){row.x + row.width - 13.f, row.y + 18.f}, 1.6f, check);
            DrawLineEx((Vector2){row.x + row.width - 13.f, row.y + 18.f}, (Vector2){row.x + row.width - 7.f, row.y + 10.f}, 1.6f, check);
        }
    }
}

static Clay_Dimensions MeasureTxt(Clay_StringSlice t, Clay_TextElementConfig *cfg, void *u) {
    (void)u;
    char buf[512]; int n = t.length < 511 ? t.length : 511;
    memcpy(buf, t.chars, n); buf[n] = 0;
    int px = PxOf(cfg->fontId, (float)cfg->fontSize);
    Vector2 v = MeasureTextEx(FontPx(cfg->fontId, px), buf, (float)px / fmaxf(1.f, gDpiScale), cfg->letterSpacing);
    return (Clay_Dimensions){v.x, v.y};
}
static void OnClayError(Clay_ErrorData e) { printf("Clay error: %.*s\n", e.errorText.length, e.errorText.chars); }


/* Phase 1: preview timing overlay, toggled with F3. Budget at 30 fps is 33.3 ms per frame. */
static void DrawPerfOverlay(void) {
    if (!gPerfOverlay) return;
    char line[8][112];
    const double budget = 1000.0 / (double)(gPreviewFps > 0 ? gPreviewFps : 30);
    static const char *reasons[] = {"", "transition", "still image", "reserved", "missing source", "decoder error", "GPU error"};
    const int reason = (int)gPerfFallbackReason;
    snprintf(line[0], sizeof(line[0]), "Preview %dp @ %dfps   shown %.1f fps   interval med %.1f / p95 %.1f ms", gPreviewRes, gPreviewFps, gPerfDisplayFps, gPerfIntervalMedMs, gPerfIntervalP95Ms);
    snprintf(line[1], sizeof(line[1]), "end-to-end %.1f ms (budget %.1f)", gPerfEndToEndMs, budget);
    snprintf(line[2], sizeof(line[2]), "queue %.1f   setup %.1f   decode wait %.1f", gPerfQueueMs, gPerfSetupMs, gPerfDecodeMs);
    snprintf(line[3], sizeof(line[3]), "  of which: hw transfer %.1f   convert+scale %.1f", gPerfTransferMs, gPerfConvertMs);
    snprintf(line[4], sizeof(line[4]), "backend %.1f   upload %.1f   decoded-ahead %.1f frames", gPerfBackendMs, gPerfUploadMs, gPerfRingDepth);
    snprintf(line[5], sizeof(line[5]), "gpu submit %.1f   async readback %.1f   publish %.1f", gPerfCompositeMs, gPerfReadbackMs, gPerfPublishMs);
    snprintf(line[6], sizeof(line[6]), "frames shown %u   discarded %u", gPerfShownFrames, gPerfDiscardedFrames);
    if (gPerfPath >= 1.5)
        snprintf(line[7], sizeof(line[7]), "decode: %s   path: FFMPEG fallback (%s)   F3 hides", gPerfHwDecode >= .5 ? "HW" : "SW", (reason >= 0 && reason <= 6) ? reasons[reason] : "?");
    else if (gPerfSharedGl)
        snprintf(line[7], sizeof(line[7]), "decode: %s   output: WGPU-GL ZERO-COPY   F3 hides", gPerfHwDecode >= .5 ? "HW" : "SW");
    else
        snprintf(line[7], sizeof(line[7]), "decode: %s   output: WGPU CPU readback   F3 hides", gPerfHwDecode >= .5 ? "HW" : "SW");
    const int rows = 8; const float w = 440.f, h = 16.f * rows + 14.f;
    Rectangle box = {(float)GetScreenWidth() - w - 12.f, 44.f, w, h};
    DrawRectangleRec(box, (Color){0, 0, 0, 190});
    bool over = gPerfEndToEndMs > budget;
    for (int i = 0; i < rows; i++) {
        Color c = ((i == 1 && over) || (i == 7 && gPerfPath >= 1.5)) ? (Color){255, 120, 100, 255} : (Color){225, 225, 230, 255};
        TxtAt(0, line[i], box.x + 8.f, box.y + 7.f + 16.f * i, 12.f, c);
    }
}
