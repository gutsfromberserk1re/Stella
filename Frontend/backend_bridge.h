#ifndef PLUTO_BACKEND_BRIDGE_H
#define PLUTO_BACKEND_BRIDGE_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static bool gTimelinePropertyEditOpen;
static bool PlutoTimelineHydrateInspectorAt(float at);
/* Recovery prompt state is drawn by the themed frontend, not a native Windows dialog. */
static bool gStellaRecoveryPromptOpen;
static char gStellaRecoveryPromptStatus[256];
#ifdef _WIN32
static char gPendingRelinkClipId[64];
#endif

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>

typedef char *(__cdecl *PlutoBackendRequestFn)(const char *json);
typedef uint64_t(__cdecl *PlutoBackendSubmitFn)(const char *json);
typedef char *(__cdecl *PlutoBackendPollFn)(void);
typedef void(__cdecl *PlutoBackendFreeFn)(char *value);
typedef int32_t(__cdecl *PlutoBackendCopyPreviewFn)(uint64_t requestId, uint8_t *destination, size_t capacity,
                                                    uint32_t *width, uint32_t *height, size_t *byteLength, double *at);
typedef int32_t(__cdecl *PlutoBackendTakePreviewFn)(uint64_t requestId, const uint8_t **pixels, size_t *byteLength,
                                                    uint32_t *width, uint32_t *height, double *at, void **owner);
typedef void(__cdecl *PlutoBackendReleasePreviewPixelsFn)(void *owner);
typedef int32_t(__cdecl *PlutoBackendSetGLShareContextFn)(void *context, void *deviceContext);
typedef int32_t(__cdecl *PlutoBackendDisableGLShareFn)(void);
typedef int32_t(__cdecl *PlutoBackendTakeGLPreviewFn)(uint64_t requestId, uint32_t *textureId,
    uint32_t *width, uint32_t *height, double *at, uint64_t *slotToken, void **readyFence);
typedef int32_t(__cdecl *PlutoBackendDiscardGLPreviewFn)(uint64_t requestId);
typedef int32_t(__cdecl *PlutoBackendFinishGLPreviewFn)(uint64_t slotToken);
typedef int32_t(__cdecl *PlutoBackendReleaseGLPreviewFencedFn)(uint64_t slotToken, void *uiFence);
typedef int32_t(__cdecl *PlutoBackendReleaseGLPreviewFn)(uint64_t slotToken);

typedef struct {
    HMODULE module;
    PlutoBackendRequestFn request;
    PlutoBackendSubmitFn submit;
    PlutoBackendPollFn poll;
    PlutoBackendFreeFn release;
    PlutoBackendCopyPreviewFn copyPreview;
    PlutoBackendTakePreviewFn takePreview;
    PlutoBackendReleasePreviewPixelsFn releasePreviewPixels;
    PlutoBackendSetGLShareContextFn setGlShareContext;
    PlutoBackendDisableGLShareFn disableGlShare;
    PlutoBackendTakeGLPreviewFn takeGlPreview;
    PlutoBackendDiscardGLPreviewFn discardGlPreview;
    PlutoBackendFinishGLPreviewFn finishGlPreview;
    PlutoBackendReleaseGLPreviewFencedFn releaseGlPreviewFenced;
    PlutoBackendReleaseGLPreviewFn releaseGlPreview;
} PlutoBackend;

static PlutoBackend gBackend;
static void PlutoHydrateInspector(const char *clipBegin, const char *clipEnd);
static bool PlutoTimelineSetPropertiesJson(const char *propertiesJson);

static bool PlutoBackendLoad(void) {
    if (gBackend.module) return true;
    char modulePath[MAX_PATH] = {0};
    const char *appDir = GetApplicationDirectory();
    snprintf(modulePath, sizeof(modulePath), "%spluto_backend.dll", appDir);
    gBackend.module = LoadLibraryA(modulePath);
    if (!gBackend.module) gBackend.module = LoadLibraryA("pluto_backend.dll");
    if (!gBackend.module) return false;
    gBackend.request = (PlutoBackendRequestFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_request");
    gBackend.submit = (PlutoBackendSubmitFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_submit");
    gBackend.poll = (PlutoBackendPollFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_poll");
    gBackend.release = (PlutoBackendFreeFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_free");
    gBackend.copyPreview = (PlutoBackendCopyPreviewFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_copy_preview_frame");
    gBackend.takePreview = (PlutoBackendTakePreviewFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_take_preview_frame");
    gBackend.releasePreviewPixels = (PlutoBackendReleasePreviewPixelsFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_release_preview_pixels");
    gBackend.setGlShareContext = (PlutoBackendSetGLShareContextFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_set_gl_share_context");
    gBackend.disableGlShare = (PlutoBackendDisableGLShareFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_disable_gl_share");
    gBackend.takeGlPreview = (PlutoBackendTakeGLPreviewFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_take_gl_preview_frame");
    gBackend.discardGlPreview = (PlutoBackendDiscardGLPreviewFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_discard_gl_preview_frame");
    gBackend.finishGlPreview = (PlutoBackendFinishGLPreviewFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_finish_gl_preview_frame");
    gBackend.releaseGlPreviewFenced = (PlutoBackendReleaseGLPreviewFencedFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_release_gl_preview_frame_fenced");
    gBackend.releaseGlPreview = (PlutoBackendReleaseGLPreviewFn)(void *)GetProcAddress(gBackend.module, "pluto_backend_release_gl_preview_frame");
    if (!gBackend.request || !gBackend.submit || !gBackend.poll || !gBackend.release || !gBackend.copyPreview) {
        FreeLibrary(gBackend.module);
        gBackend = (PlutoBackend){0};
        return false;
    }
    return true;
}

#ifdef _WIN32
/* The backend's release/finish/discard calls lock WGPU's GL context, and on the UI thread that
   can leave Raylib's own context not current. Raylib's next GL call then goes through a dead
   dispatch table (a jump to a garbage address, as seen in the crash log). So after every such
   call, make Raylib's context current again. */
static HGLRC gHostGlrc;
static HDC gHostGlDc;
static void PlutoRestoreHostGl(void) {
    if (gHostGlrc && gHostGlDc && wglGetCurrentContext() != gHostGlrc) wglMakeCurrent(gHostGlDc, gHostGlrc);
}
#else
static void PlutoRestoreHostGl(void) {}
#endif
static int32_t PlutoFinishGl(uint64_t t)  { int32_t r = gBackend.finishGlPreview(t);  PlutoRestoreHostGl(); return r; }
static int32_t PlutoReleaseGl(uint64_t t) { int32_t r = gBackend.releaseGlPreview(t); PlutoRestoreHostGl(); return r; }
static int32_t PlutoReleaseGlFenced(uint64_t t, void *f) { int32_t r = gBackend.releaseGlPreviewFenced(t, f); PlutoRestoreHostGl(); return r; }
static int32_t PlutoDiscardGl(uint64_t t) { int32_t r = gBackend.discardGlPreview(t); PlutoRestoreHostGl(); return r; }

static void PlutoFreeWavePeaks(WavePeaks *w) {
    for (int i = 0; i < w->levels; i++) { free(w->level[i]); w->level[i] = NULL; w->count[i] = 0; }
    w->levels = 0; w->perSec = 0.f;
}

static bool PlutoLoadWavePeaks(WavePeaks *w, const char *path, float perSec) {
    PlutoFreeWavePeaks(w);
    int size = 0;
    unsigned char *data = LoadFileData(path, &size);
    if (!data || size <= 0 || perSec <= 0.f) { if (data) UnloadFileData(data); return false; }
    unsigned char *base = (unsigned char *)malloc((size_t)size);
    if (!base) { UnloadFileData(data); return false; }
    memcpy(base, data, (size_t)size);
    UnloadFileData(data);
    w->level[0] = base; w->count[0] = size; w->levels = 1; w->perSec = perSec;
    while (w->levels < WAVE_MAX_LEVELS && w->count[w->levels - 1] > 1) {
        int prev = w->levels - 1, n = (w->count[prev] + 1) / 2;
        unsigned char *next = (unsigned char *)malloc((size_t)n);
        if (!next) break;
        for (int i = 0; i < n; i++) {
            unsigned char a = w->level[prev][i * 2];
            unsigned char b = i * 2 + 1 < w->count[prev] ? w->level[prev][i * 2 + 1] : 0;
            next[i] = a > b ? a : b;
        }
        w->level[w->levels] = next; w->count[w->levels] = n; w->levels++;
    }
    return true;
}

static bool PlutoBackendShareHostGLContext(void) {
#ifdef _WIN32
    if (!gBackend.setGlShareContext) {
        OutputDebugStringA("Stella WGL startup: backend DLL does not export pluto_backend_set_gl_share_context.\n");
        return false;
    }
    HGLRC context = wglGetCurrentContext();
    HDC deviceContext = wglGetCurrentDC();
    if (!context || !deviceContext) {
        OutputDebugStringA("Stella WGL startup: Raylib has no current HGLRC/HDC after InitWindow.\n");
        return false;
    }
    gHostGlrc = context; gHostGlDc = deviceContext;
    if (gBackend.setGlShareContext((void *)context, (void *)deviceContext) != 1) {
        OutputDebugStringA("Stella WGL startup: backend rejected Raylib's host GL context (renderer may already be initialized).\n");
        return false;
    }
    OutputDebugStringA("Stella WGL startup: Raylib host GL context registered with backend.\n");
    if (!gBackend.takeGlPreview || !gBackend.finishGlPreview || !gBackend.releaseGlPreviewFenced) {
        OutputDebugStringA("Stella WGL startup: one or more shared-preview frame ABI exports are missing.\n");
    }
    return true;
#else
    return false;
#endif
}

static bool PlutoJsonString(const char *json, const char *key, char *out, size_t cap) {
    char needle[96];
    if (snprintf(needle, sizeof(needle), "\"%s\":\"", key) <= 0) return false;
    const char *p = strstr(json, needle);
    if (!p) return false;
    p += strlen(needle);
    size_t n = 0;
    while (*p && *p != '"') {
        unsigned char c = (unsigned char)*p++;
        if (c == '\\') {
            c = (unsigned char)*p++;
            if (!c) return false;
            if (c == 'n') c = '\n'; else if (c == 'r') c = '\r'; else if (c == 't') c = '\t';
            else if (c == 'u') { if (!*p) return false; p += 4; c = '?'; }
        }
        if (n + 1 < cap) out[n++] = (char)c;
    }
    if (*p != '"' || cap == 0) return false;
    out[n] = 0;
    return true;
}

static bool PlutoJsonNumber(const char *json, const char *key, double *out) {
    char needle[96];
    if (snprintf(needle, sizeof(needle), "\"%s\":", key) <= 0) return false;
    const char *p = strstr(json, needle);
    if (!p) return false;
    p += strlen(needle);
    while (*p == ' ' || *p == '\t') p++;
    char *end = NULL;
    double value = strtod(p, &end);
    if (end == p) return false;
    *out = value;
    return true;
}

static int PlutoFindPreviewRequest(uint64_t requestId) {
    for (int i = 0; i < STELLA_PREVIEW_REQUESTS; i++)
        if (gPreviewRequests[i].id == requestId && requestId) return i;
    return -1;
}

static bool PlutoPreviewPathInFlight(const char *path) {
    if (!path || !*path) return false;
    for (int i = 0; i < STELLA_PREVIEW_REQUESTS; i++)
        if (gPreviewRequests[i].id && gPreviewRequests[i].textPath[0] &&
            strcmp(gPreviewRequests[i].textPath, path) == 0) return true;
    return false;
}

static void PlutoRefreshPreviewRequestMirrors(void) {
    gPreviewTaskId = 0;
    gPreviewTextPathInFlight[0] = 0;
    for (int i = 0; i < STELLA_PREVIEW_REQUESTS; i++) {
        StellaPreviewRequest *request = &gPreviewRequests[i];
        if (!request->id) continue;
        if (request->id > gPreviewTaskId) gPreviewTaskId = request->id;
        if (!gPreviewTextPathInFlight[0] && request->textPath[0])
            snprintf(gPreviewTextPathInFlight, sizeof(gPreviewTextPathInFlight), "%s", request->textPath);
    }
}

static bool PlutoCompletePreviewRequest(uint64_t requestId, StellaPreviewRequest *completed) {
    int slot = PlutoFindPreviewRequest(requestId);
    if (slot < 0) return false;
    if (completed) *completed = gPreviewRequests[slot];
    memset(&gPreviewRequests[slot], 0, sizeof(gPreviewRequests[slot]));
    if (gPreviewInFlightCount > 0) gPreviewInFlightCount--;
    PlutoRefreshPreviewRequestMirrors();
    return true;
}


/* CPU-readback fallback: upload pixels through a small PBO ring so the driver
   can transfer bytes asynchronously instead of forcing UpdateTexture to wait
   on the UI thread. The preferred WGL shared-texture path bypasses this block. */
#if defined(_WIN32)
typedef unsigned int StellaGLenum;
typedef unsigned int StellaGLuint;
typedef int StellaGLint;
typedef int StellaGLsizei;
typedef unsigned int StellaGLbitfield;
typedef ptrdiff_t StellaGLsizeiptr;
typedef void *StellaGLsync;
typedef void (APIENTRY *StellaPFNGLGENBUFFERSPROC)(StellaGLsizei, StellaGLuint *);
typedef void (APIENTRY *StellaPFNGLDELETEBUFFERSPROC)(StellaGLsizei, const StellaGLuint *);
typedef void (APIENTRY *StellaPFNGLBINDBUFFERPROC)(StellaGLenum, StellaGLuint);
typedef void (APIENTRY *StellaPFNGLBUFFERDATAPROC)(StellaGLenum, StellaGLsizeiptr, const void *, StellaGLenum);
typedef StellaGLsync (APIENTRY *StellaPFNGLFENCESYNCPROC)(StellaGLenum, StellaGLbitfield);
typedef StellaGLenum (APIENTRY *StellaPFNGLCLIENTWAITSYNCPROC)(StellaGLsync, StellaGLbitfield, uint64_t);
typedef void (APIENTRY *StellaPFNGLDELETESYNCPROC)(StellaGLsync);
typedef void (APIENTRY *StellaPFNGLGETINTEGERVPROC)(StellaGLenum, StellaGLint *);
typedef void (APIENTRY *StellaPFNGLBINDTEXTUREPROC)(StellaGLenum, StellaGLuint);
typedef void (APIENTRY *StellaPFNGLTEXSUBIMAGE2DPROC)(StellaGLenum, StellaGLint, StellaGLint, StellaGLint,
                                                       StellaGLsizei, StellaGLsizei, StellaGLenum, StellaGLenum, const void *);
typedef void (APIENTRY *StellaPFNGLACTIVETEXTUREPROC)(StellaGLenum);
typedef void (APIENTRY *StellaPFNGLPIXELSTOREIPROC)(StellaGLenum, StellaGLint);

enum {
    STELLA_GL_PIXEL_UNPACK_BUFFER = 0x88EC,
    STELLA_GL_PIXEL_UNPACK_BUFFER_BINDING = 0x88EF,
    STELLA_GL_STREAM_DRAW = 0x88E0,
    STELLA_GL_SYNC_GPU_COMMANDS_COMPLETE = 0x9117,
    STELLA_GL_ALREADY_SIGNALED = 0x911A,
    STELLA_GL_CONDITION_SATISFIED = 0x911C,
    STELLA_GL_TIMEOUT_EXPIRED = 0x911B,
    STELLA_GL_WAIT_FAILED = 0x911D,
    STELLA_GL_TEXTURE0 = 0x84C0,
    STELLA_GL_ACTIVE_TEXTURE = 0x84E0,
    STELLA_GL_TEXTURE_BINDING_2D = 0x8069,
    STELLA_GL_TEXTURE_2D = 0x0DE1,
    STELLA_GL_RGBA = 0x1908,
    STELLA_GL_UNSIGNED_BYTE = 0x1401,
    STELLA_GL_UNPACK_ALIGNMENT = 0x0CF5
};

typedef struct {
    StellaGLuint buffer;
    StellaGLsync fence;
    size_t capacity;
    bool poisoned;
} StellaPreviewPboSlot;

static StellaPreviewPboSlot gPreviewPboSlots[3];
static unsigned gPreviewPboNext;
static bool gPreviewPboFunctionsLoaded;
static bool gPreviewPboFunctionsAvailable;
static StellaPFNGLGENBUFFERSPROC stella_glGenBuffers;
static StellaPFNGLDELETEBUFFERSPROC stella_glDeleteBuffers;
static StellaPFNGLBINDBUFFERPROC stella_glBindBuffer;
static StellaPFNGLBUFFERDATAPROC stella_glBufferData;
static StellaPFNGLFENCESYNCPROC stella_glFenceSync;
static StellaPFNGLCLIENTWAITSYNCPROC stella_glClientWaitSync;
static StellaPFNGLDELETESYNCPROC stella_glDeleteSync;
static StellaPFNGLGETINTEGERVPROC stella_glGetIntegerv;
static StellaPFNGLBINDTEXTUREPROC stella_glBindTexture;
static StellaPFNGLTEXSUBIMAGE2DPROC stella_glTexSubImage2D;
static StellaPFNGLACTIVETEXTUREPROC stella_glActiveTexture;
static StellaPFNGLPIXELSTOREIPROC stella_glPixelStorei;
typedef void (APIENTRY *StellaPFNGLWAITSYNCPROC)(StellaGLsync, StellaGLbitfield, uint64_t);
typedef unsigned char (APIENTRY *StellaPFNGLISSYNCPROC)(StellaGLsync);
typedef unsigned char (APIENTRY *StellaPFNGLISTEXTUREPROC)(StellaGLuint);
typedef void (APIENTRY *StellaPFNGLFLUSHPROC)(void);
typedef void (APIENTRY *StellaPFNGLFINISHPROC)(void);
static StellaPFNGLWAITSYNCPROC stella_glWaitSync;
static StellaPFNGLISSYNCPROC stella_glIsSync;
static StellaPFNGLISTEXTUREPROC stella_glIsTexture;
typedef const unsigned char *(APIENTRY *StellaPFNGLGETSTRINGPROC)(unsigned int);
static StellaPFNGLGETSTRINGPROC stella_glGetString;
static StellaPFNGLFLUSHPROC stella_glFlush;
static StellaPFNGLFINISHPROC stella_glFinish;
static uint64_t gPreviewFrameGlSlot;
/* AMD's WGL driver is known to hang or crash with GLsync objects handed between
   shared contexts on different threads. On AMD/ATI, never use fences across the
   WGPU/Raylib boundary: WGPU glFinish()es its own context and the host glFinish()es
   before release. STELLA_GL_SYNC=1 forces fences on, =0 forces them off. */
static bool gStellaAvoidGlSync;
static uint64_t gPreviewPendingGlReleaseSlots[3];
static int gPreviewPendingGlReleaseCount;

static PROC PlutoGetGlProc(const char *name) {
    PROC proc = wglGetProcAddress(name);
    if (!proc || proc == (PROC)1 || proc == (PROC)2 || proc == (PROC)3 || proc == (PROC)-1) {
        HMODULE gl = GetModuleHandleA("opengl32.dll");
        proc = gl ? GetProcAddress(gl, name) : NULL;
    }
    return proc;
}

static void PlutoLoadPreviewPboFunctions(void) {
    if (gPreviewPboFunctionsLoaded) return;
    gPreviewPboFunctionsLoaded = true;
#define STELLA_GL_LOAD(dst, type, name) dst = (type)(void *)PlutoGetGlProc(name)
    STELLA_GL_LOAD(stella_glGenBuffers, StellaPFNGLGENBUFFERSPROC, "glGenBuffers");
    STELLA_GL_LOAD(stella_glDeleteBuffers, StellaPFNGLDELETEBUFFERSPROC, "glDeleteBuffers");
    STELLA_GL_LOAD(stella_glBindBuffer, StellaPFNGLBINDBUFFERPROC, "glBindBuffer");
    STELLA_GL_LOAD(stella_glBufferData, StellaPFNGLBUFFERDATAPROC, "glBufferData");
    STELLA_GL_LOAD(stella_glFenceSync, StellaPFNGLFENCESYNCPROC, "glFenceSync");
    STELLA_GL_LOAD(stella_glWaitSync, StellaPFNGLWAITSYNCPROC, "glWaitSync");
    STELLA_GL_LOAD(stella_glIsSync, StellaPFNGLISSYNCPROC, "glIsSync");
    STELLA_GL_LOAD(stella_glIsTexture, StellaPFNGLISTEXTUREPROC, "glIsTexture");
    STELLA_GL_LOAD(stella_glFlush, StellaPFNGLFLUSHPROC, "glFlush");
    STELLA_GL_LOAD(stella_glFinish, StellaPFNGLFINISHPROC, "glFinish");
    STELLA_GL_LOAD(stella_glClientWaitSync, StellaPFNGLCLIENTWAITSYNCPROC, "glClientWaitSync");
    STELLA_GL_LOAD(stella_glDeleteSync, StellaPFNGLDELETESYNCPROC, "glDeleteSync");
    STELLA_GL_LOAD(stella_glGetIntegerv, StellaPFNGLGETINTEGERVPROC, "glGetIntegerv");
    STELLA_GL_LOAD(stella_glBindTexture, StellaPFNGLBINDTEXTUREPROC, "glBindTexture");
    STELLA_GL_LOAD(stella_glTexSubImage2D, StellaPFNGLTEXSUBIMAGE2DPROC, "glTexSubImage2D");
    STELLA_GL_LOAD(stella_glActiveTexture, StellaPFNGLACTIVETEXTUREPROC, "glActiveTexture");
    STELLA_GL_LOAD(stella_glPixelStorei, StellaPFNGLPIXELSTOREIPROC, "glPixelStorei");
    STELLA_GL_LOAD(stella_glGetString, StellaPFNGLGETSTRINGPROC, "glGetString");
#undef STELLA_GL_LOAD
    {
        const char *env = getenv("STELLA_GL_SYNC");
        if (env && env[0] == '1') gStellaAvoidGlSync = false;
        else if (env && env[0] == '0') gStellaAvoidGlSync = true;
        else if (stella_glGetString) {
            const char *vendor = (const char *)stella_glGetString(0x1F00 /* GL_VENDOR */);
            const char *renderer = (const char *)stella_glGetString(0x1F01 /* GL_RENDERER */);
            gStellaAvoidGlSync = (vendor && (strstr(vendor, "AMD") || strstr(vendor, "ATI"))) ||
                                 (renderer && (strstr(renderer, "Radeon") || strstr(renderer, "AMD")));
        }
        if (gStellaAvoidGlSync)
            OutputDebugStringA("Stella: AMD GL driver detected; using glFinish instead of GLsync for WGPU/OpenGL sharing\n");
    }
    gPreviewPboFunctionsAvailable = stella_glGenBuffers && stella_glDeleteBuffers && stella_glBindBuffer &&
        stella_glBufferData && stella_glFenceSync && stella_glClientWaitSync && stella_glDeleteSync &&
        stella_glGetIntegerv && stella_glBindTexture && stella_glTexSubImage2D && stella_glActiveTexture;
}

static bool PlutoUploadPreviewTexturePbo(Texture2D texture, const uint8_t *pixels, size_t byteCount) {
    PlutoLoadPreviewPboFunctions();
    if (!gPreviewPboFunctionsAvailable || !texture.id || !pixels || byteCount == 0) return false;

    /* Poll fences without waiting. A busy ring falls back to Raylib's upload
       rather than stalling the UI thread. */
    StellaPreviewPboSlot *slot = NULL;
    for (unsigned offset = 0; offset < 3; offset++) {
        unsigned index = (gPreviewPboNext + offset) % 3;
        StellaPreviewPboSlot *candidate = &gPreviewPboSlots[index];
        if (candidate->poisoned) continue;
        if (candidate->fence) {
            StellaGLenum wait = stella_glClientWaitSync(candidate->fence, 0, 0);
            if (wait == STELLA_GL_ALREADY_SIGNALED || wait == STELLA_GL_CONDITION_SATISFIED) {
                stella_glDeleteSync(candidate->fence);
                candidate->fence = NULL;
            } else {
                continue;
            }
        }
        slot = candidate;
        gPreviewPboNext = (index + 1) % 3;
        break;
    }
    if (!slot) return false;

    if (!slot->buffer) stella_glGenBuffers(1, &slot->buffer);
    if (!slot->buffer) return false;

    StellaGLint previousActive = STELLA_GL_TEXTURE0;
    StellaGLint previousTexture = 0;
    StellaGLint previousPbo = 0;
    StellaGLint previousUnpackAlignment = 4;
    stella_glGetIntegerv(STELLA_GL_ACTIVE_TEXTURE, &previousActive);
    stella_glActiveTexture(STELLA_GL_TEXTURE0);
    stella_glGetIntegerv(STELLA_GL_TEXTURE_BINDING_2D, &previousTexture);
    stella_glGetIntegerv(STELLA_GL_PIXEL_UNPACK_BUFFER_BINDING, &previousPbo);
    stella_glGetIntegerv(STELLA_GL_UNPACK_ALIGNMENT, &previousUnpackAlignment);

    stella_glBindTexture(STELLA_GL_TEXTURE_2D, texture.id);
    stella_glBindBuffer(STELLA_GL_PIXEL_UNPACK_BUFFER, slot->buffer);
    /* Orphaning gives the driver fresh storage if an older transfer is still
       consuming the previous allocation associated with this PBO name. */
    stella_glBufferData(STELLA_GL_PIXEL_UNPACK_BUFFER, (StellaGLsizeiptr)byteCount, pixels, STELLA_GL_STREAM_DRAW);
    slot->capacity = byteCount;
    if (stella_glPixelStorei) stella_glPixelStorei(STELLA_GL_UNPACK_ALIGNMENT, 1);
    stella_glTexSubImage2D(STELLA_GL_TEXTURE_2D, 0, 0, 0, texture.width, texture.height,
                           STELLA_GL_RGBA, STELLA_GL_UNSIGNED_BYTE, NULL);
    slot->fence = stella_glFenceSync(STELLA_GL_SYNC_GPU_COMMANDS_COMPLETE, 0);

    if (stella_glPixelStorei) stella_glPixelStorei(STELLA_GL_UNPACK_ALIGNMENT, previousUnpackAlignment);
    stella_glBindBuffer(STELLA_GL_PIXEL_UNPACK_BUFFER, (StellaGLuint)previousPbo);
    stella_glBindTexture(STELLA_GL_TEXTURE_2D, (StellaGLuint)previousTexture);
    stella_glActiveTexture((StellaGLenum)previousActive);
    if (!slot->fence) {
        /* Without a completion fence we cannot safely recycle this storage.
           Quarantine the slot and let the caller use the synchronous fallback. */
        slot->poisoned = true;
        return false;
    }
    return true;
}

static void PlutoReleasePreviewPbos(void) {
    if (!gPreviewPboFunctionsAvailable) return;
    for (int i = 0; i < 3; i++) {
        if (gPreviewPboSlots[i].fence) stella_glDeleteSync(gPreviewPboSlots[i].fence);
        if (gPreviewPboSlots[i].buffer) stella_glDeleteBuffers(1, &gPreviewPboSlots[i].buffer);
        memset(&gPreviewPboSlots[i], 0, sizeof(gPreviewPboSlots[i]));
    }
}
#else
static bool PlutoUploadPreviewTexturePbo(Texture2D texture, const uint8_t *pixels, size_t byteCount) {
    (void)texture; (void)pixels; (void)byteCount; return false;
}
static void PlutoReleasePreviewPbos(void) { }
#endif

#ifdef _WIN32
static void PlutoQueueSharedPreviewRelease(uint64_t slotToken) {
    if (!slotToken || !gBackend.releaseGlPreview) return;
    if (gPreviewPendingGlReleaseCount < 3) {
        gPreviewPendingGlReleaseSlots[gPreviewPendingGlReleaseCount++] = slotToken;
        return;
    }
    /* Never recycle a shared texture unless its draw completion can be
       acknowledged. With a three-slot renderer this indicates an ownership
       invariant failure; retain the slot rather than risk a write/read race. */
    OutputDebugStringA("Stella: shared preview release queue is full; retaining texture slot\n");
}

static void PlutoAfterDraw(void) {
    if (gPreviewPendingGlReleaseCount <= 0 || !gBackend.releaseGlPreview) return;
    PlutoLoadPreviewPboFunctions();
    int remaining = 0;
    for (int i = 0; i < gPreviewPendingGlReleaseCount; i++) {
        uint64_t token = gPreviewPendingGlReleaseSlots[i];
        bool released = false;
        if (!gStellaAvoidGlSync && stella_glFenceSync && stella_glFlush && gBackend.releaseGlPreviewFenced) {
            StellaGLsync fence = stella_glFenceSync(STELLA_GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
            if (fence) {
                stella_glFlush();
                released = PlutoReleaseGlFenced(token, fence) == 1;
                if (!released && stella_glDeleteSync) stella_glDeleteSync(fence);
            }
        }
        if (!released) {
            /* Some WGL implementations share textures but not GLsync names.
               Complete the host's sampling commands before releasing the slot. */
            if (!stella_glFinish) {
                gPreviewPendingGlReleaseSlots[remaining++] = token;
                continue;
            }
            stella_glFinish();
            released = PlutoReleaseGl(token) == 1;
        }
        if (!released) gPreviewPendingGlReleaseSlots[remaining++] = token;
    }
    for (int i = remaining; i < 3; i++) gPreviewPendingGlReleaseSlots[i] = 0;
    gPreviewPendingGlReleaseCount = remaining;
}

static void PlutoRetireCurrentPreviewTexture(void) {
    if (gPreviewFrameGlSlot) {
        PlutoQueueSharedPreviewRelease(gPreviewFrameGlSlot);
        gPreviewFrameGlSlot = 0;
    } else if (gPreviewFrame.id) {
        UnloadTexture(gPreviewFrame);
    }
    gPreviewFrame = (Texture2D){0};
}
#else
static void PlutoQueueSharedPreviewRelease(uint64_t slotToken) { (void)slotToken; }
static void PlutoAfterDraw(void) { }
static void PlutoRetireCurrentPreviewTexture(void) {
    if (gPreviewFrame.id) UnloadTexture(gPreviewFrame);
    gPreviewFrame = (Texture2D){0};
}
#endif

static bool PlutoUploadPreviewTexture(Texture2D texture, const uint8_t *pixels, size_t byteCount) {
    if (PlutoUploadPreviewTexturePbo(texture, pixels, byteCount)) return true;
    UpdateTexture(texture, pixels);
    return true;
}

static bool PlutoUploadPreviewFrame(uint64_t requestId, double *displayedAt) {
    if (!requestId) return false;
#ifdef _WIN32
    /* Preferred path: the backend returns a native GL texture name. No CPU
       pixels cross the ABI. Wait on WGPU's producer fence only if glIsSync
       confirms it is visible in this context; otherwise finish on WGPU's side. */
    if (gBackend.takeGlPreview) {
        PlutoLoadPreviewPboFunctions();
        uint32_t glTexture = 0, glWidth = 0, glHeight = 0;
        uint64_t slotToken = 0;
        double glAt = 0.0;
        void *readyFence = NULL;
        int32_t takenGl = gBackend.takeGlPreview(requestId, &glTexture, &glWidth, &glHeight,
                                                 &glAt, &slotToken, &readyFence);
        if (takenGl == 1) {
            if (!glTexture || !glWidth || !glHeight || !slotToken || !readyFence) {
                /* A malformed shared-frame descriptor must not release a texture
                   until the producer context confirms its writes have completed. */
                if (gBackend.finishGlPreview && slotToken && PlutoFinishGl(slotToken) == 1 &&
                    gBackend.releaseGlPreview) {
                    PlutoReleaseGl(slotToken);
                }
                return false;
            }
            /* Verify the native name exists in Raylib's context before using it.
               A WGL context creation/share failure must degrade to readback,
               never sample an unrelated object with a colliding GLuint. */
            if (!stella_glIsTexture || !stella_glIsTexture(glTexture)) {
                bool producerFinished = gBackend.finishGlPreview &&
                    PlutoFinishGl(slotToken) == 1;
                if (producerFinished && gBackend.releaseGlPreview)
                    PlutoReleaseGl(slotToken);
                if (gBackend.disableGlShare) gBackend.disableGlShare();
                OutputDebugStringA("Stella: WGPU texture is not visible in Raylib's GL namespace; disabling shared preview and using readback\n");
                return false;
            }
            PlutoLoadPreviewPboFunctions();
            bool syncVisible = !gStellaAvoidGlSync && stella_glIsSync && stella_glWaitSync &&
                stella_glIsSync((StellaGLsync)readyFence) != 0;
            if (syncVisible) {
                stella_glWaitSync((StellaGLsync)readyFence, 0, UINT64_MAX);
            } else if (!gBackend.finishGlPreview || PlutoFinishGl(slotToken) != 1) {
                /* If synchronization cannot be established, intentionally retain
                   the slot. Releasing it early could race an unfinished GPU write. */
                return false;
            }
            PlutoRetireCurrentPreviewTexture();
            gPreviewFrame.id = glTexture;
            gPreviewFrame.width = (int)glWidth;
            gPreviewFrame.height = (int)glHeight;
            gPreviewFrame.mipmaps = 1;
            gPreviewFrame.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
            gPreviewFrameGlSlot = slotToken;
            SetTextureFilter(gPreviewFrame, TEXTURE_FILTER_BILINEAR);
            if (displayedAt) *displayedAt = glAt;
            return true;
        }
    }
#endif
    uint32_t width = 0, height = 0;
    size_t required = 0;
    double at = 0.0;

    /* Fast path: transfer the backend-owned frame allocation directly to the
       synchronous Raylib upload. This avoids copying 3.7-8 MB into a second C
       buffer before UpdateTexture/LoadTextureFromImage. */
    if (gBackend.takePreview && gBackend.releasePreviewPixels) {
        const uint8_t *pixels = NULL;
        void *owner = NULL;
        int32_t taken = gBackend.takePreview(requestId, &pixels, &required,
                                             &width, &height, &at, &owner);
        if (taken != 1 || !pixels || !owner || !width || !height ||
            required != (size_t)width * height * 4u) {
            if (owner) gBackend.releasePreviewPixels(owner);
            return false;
        }
        bool uploaded = true;
        if (gPreviewFrame.id && !gPreviewFrameGlSlot && gPreviewFrame.width == (int)width && gPreviewFrame.height == (int)height) {
            PlutoUploadPreviewTexture(gPreviewFrame, pixels, required);
        } else {
            Image image = {(void *)pixels, (int)width, (int)height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
            Texture2D next = LoadTextureFromImage(image);
            if (!next.id) uploaded = false;
            else {
                PlutoRetireCurrentPreviewTexture();
                gPreviewFrame = next;
                SetTextureFilter(gPreviewFrame, TEXTURE_FILTER_BILINEAR);
            }
        }
        gBackend.releasePreviewPixels(owner);
        if (!uploaded) return false;
        if (displayedAt) *displayedAt = at;
        return true;
    }

    /* Compatibility fallback for older backend DLLs that only expose copy. */
    if (!gBackend.copyPreview) return false;
    int32_t copied = gBackend.copyPreview(requestId, gPreviewPixels, gPreviewPixelCapacity,
                                          &width, &height, &required, &at);
    if (copied == -1 && required > 0) {
        uint8_t *next = (uint8_t *)realloc(gPreviewPixels, required);
        if (!next) return false;
        gPreviewPixels = next;
        gPreviewPixelCapacity = required;
        copied = gBackend.copyPreview(requestId, gPreviewPixels, gPreviewPixelCapacity,
                                      &width, &height, &required, &at);
    }
    if (copied != 1 || !width || !height || required != (size_t)width * height * 4u) return false;
    if (gPreviewFrame.id && !gPreviewFrameGlSlot && gPreviewFrame.width == (int)width && gPreviewFrame.height == (int)height) {
        PlutoUploadPreviewTexture(gPreviewFrame, gPreviewPixels, required);
    } else {
        Image image = {gPreviewPixels, (int)width, (int)height, 1, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8};
        Texture2D next = LoadTextureFromImage(image);
        if (!next.id) return false;
        PlutoRetireCurrentPreviewTexture();
        gPreviewFrame = next;
        SetTextureFilter(gPreviewFrame, TEXTURE_FILTER_BILINEAR);
    }
    if (displayedAt) *displayedAt = at;
    return true;
}

/* Find `"key":` and return a pointer just past the colon.
   The backend (serde_json, sorted keys) emits nested objects BEFORE later top-level keys, e.g.
   text.layout.position.x comes before text.x. A plain strstr() therefore returned the nested
   pixel value for "x"/"y", which the UI clamped to 3% / 4%. So pick the SHALLOWEST match
   (earliest wins on ties) instead of the first textual one. */
static const char *PlutoJsonField(const char *begin, const char *end, const char *key) {
    if (!begin || !end || begin >= end || !key || !*key) return NULL;
    const size_t keyLen = strlen(key);
    const char *best = NULL;
    int bestDepth = 0, depth = 0;
    for (const char *p = begin; p < end && *p; ) {
        char c = *p;
        if (c == '{' || c == '[') { depth++; p++; continue; }
        if (c == '}' || c == ']') { depth--; p++; continue; }
        if (c != '"') { p++; continue; }
        const char *start = ++p;
        while (p < end && *p && *p != '"') { if (*p == '\\' && p + 1 < end) p++; p++; }
        if (p >= end || *p != '"') break;
        const char *close = p++;
        const char *q = p;
        while (q < end && (*q == ' ' || *q == '\t')) q++;
        if (q < end && *q == ':' && (size_t)(close - start) == keyLen && memcmp(start, key, keyLen) == 0) {
            if (!best || depth < bestDepth) { best = q + 1; bestDepth = depth; }
        }
    }
    return best;
}

/* Append one JSON \uXXXX escape (with surrogate pairs) as UTF-8 instead of the old lossy '?'. */
static bool PlutoJsonAppendUnicodeEscape(const char **pp, const char *end, char *out, size_t cap, size_t *n) {
    const char *p = *pp;
    if (end - p < 4) return false;
    unsigned cp = 0;
    for (int i = 0; i < 4; i++) {
        char h = p[i]; cp <<= 4;
        if (h >= '0' && h <= '9') cp |= (unsigned)(h - '0');
        else if (h >= 'a' && h <= 'f') cp |= (unsigned)(h - 'a' + 10);
        else if (h >= 'A' && h <= 'F') cp |= (unsigned)(h - 'A' + 10);
        else return false;
    }
    p += 4;
    if (cp >= 0xD800 && cp <= 0xDBFF && end - p >= 6 && p[0] == '\\' && p[1] == 'u') {
        unsigned lo = 0; bool ok = true;
        for (int i = 0; i < 4; i++) {
            char h = p[2 + i]; lo <<= 4;
            if (h >= '0' && h <= '9') lo |= (unsigned)(h - '0');
            else if (h >= 'a' && h <= 'f') lo |= (unsigned)(h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') lo |= (unsigned)(h - 'A' + 10);
            else ok = false;
        }
        if (ok && lo >= 0xDC00 && lo <= 0xDFFF) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); p += 6; }
    }
    unsigned char buf[4]; int len;
    if (cp < 0x80) { buf[0] = (unsigned char)cp; len = 1; }
    else if (cp < 0x800) { buf[0] = (unsigned char)(0xC0 | (cp >> 6)); buf[1] = (unsigned char)(0x80 | (cp & 0x3F)); len = 2; }
    else if (cp < 0x10000) { buf[0] = (unsigned char)(0xE0 | (cp >> 12)); buf[1] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F)); buf[2] = (unsigned char)(0x80 | (cp & 0x3F)); len = 3; }
    else { buf[0] = (unsigned char)(0xF0 | (cp >> 18)); buf[1] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F)); buf[2] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F)); buf[3] = (unsigned char)(0x80 | (cp & 0x3F)); len = 4; }
    if (*n + (size_t)len < cap) { for (int i = 0; i < len; i++) out[(*n)++] = (char)buf[i]; }
    *pp = p;
    return true;
}

static bool PlutoJsonStringRange(const char *begin, const char *end, const char *key, char *out, size_t cap) {
    const char *p = PlutoJsonField(begin, end, key);
    if (!p || p >= end || *p != '"' || cap == 0) return false;
    p++;
    size_t n = 0;
    while (p < end && *p && *p != '"') {
        unsigned char c = (unsigned char)*p++;
        if (c == '\\') {
            if (p >= end) return false;
            c = (unsigned char)*p++;
            if (c == 'n') c = '\n'; else if (c == 'r') c = '\r'; else if (c == 't') c = '\t';
            else if (c == 'u') { if (!PlutoJsonAppendUnicodeEscape(&p, end, out, cap, &n)) return false; continue; }
        }
        if (n + 1 < cap) out[n++] = (char)c;
    }
    if (p >= end || *p != '"') return false;
    out[n] = 0;
    return true;
}

static bool PlutoJsonNumberRange(const char *begin, const char *end, const char *key, double *out) {
    const char *p = PlutoJsonField(begin, end, key);
    if (!p || p >= end) return false;
    while (p < end && (*p == ' ' || *p == '\t')) p++;
    char *tail = NULL;
    double value = strtod(p, &tail);
    if (tail == p || tail > end) return false;
    *out = value;
    return true;
}

static bool PlutoJsonMemberRange(const char *begin, const char *end, const char *key,
                                 const char **valueBegin, const char **valueEnd) {
    const char *p = PlutoJsonField(begin, end, key);
    if (!p || p >= end) return false;
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
    if (p >= end) return false;
    const char *q = p;
    if (*p == '"') {
        q = p + 1;
        bool escaped = false;
        while (q < end) {
            if (escaped) escaped = false;
            else if (*q == '\\') escaped = true;
            else if (*q == '"') { q++; break; }
            q++;
        }
        if (q > end || q[-1] != '"') return false;
    } else if (*p == '{' || *p == '[') {
        int braces = 0, brackets = 0;
        bool inString = false, escaped = false;
        for (; q < end; q++) {
            char c = *q;
            if (inString) {
                if (escaped) escaped = false;
                else if (c == '\\') escaped = true;
                else if (c == '"') inString = false;
                continue;
            }
            if (c == '"') inString = true;
            else if (c == '{') braces++;
            else if (c == '}') { if (--braces < 0) return false; }
            else if (c == '[') brackets++;
            else if (c == ']') { if (--brackets < 0) return false; }
            if (braces == 0 && brackets == 0) { q++; break; }
        }
        if (braces != 0 || brackets != 0) return false;
    } else {
        while (q < end && *q != ',' && *q != '}' && *q != ']' && *q != ' ' && *q != '\t' && *q != '\r' && *q != '\n') q++;
    }
    *valueBegin = p;
    *valueEnd = q;
    return q > p;
}

static bool PlutoJsonPathRange(const char *begin, const char *end, const char *path,
                               const char **valueBegin, const char **valueEnd) {
    const char *objectBegin = begin, *objectEnd = end, *part = path;
    while (*part) {
        const char *dot = strchr(part, '.');
        size_t length = dot ? (size_t)(dot - part) : strlen(part);
        char key[96];
        if (!length || length >= sizeof(key)) return false;
        memcpy(key, part, length); key[length] = 0;
        const char *vb = NULL, *ve = NULL;
        if (!PlutoJsonMemberRange(objectBegin, objectEnd, key, &vb, &ve)) return false;
        if (!dot) { *valueBegin = vb; *valueEnd = ve; return true; }
        if (*vb != '{' || ve <= vb + 1) return false;
        objectBegin = vb + 1; objectEnd = ve - 1; part = dot + 1;
    }
    return false;
}

static bool PlutoJsonNumberPath(const char *begin, const char *end, const char *path, double *out) {
    const char *vb = NULL, *ve = NULL;
    if (!PlutoJsonPathRange(begin, end, path, &vb, &ve) || vb >= ve) return false;
    char *tail = NULL;
    double value = strtod(vb, &tail);
    if (tail == vb || tail > ve) return false;
    *out = value;
    return true;
}

static bool PlutoJsonBoolPath(const char *begin, const char *end, const char *path, bool *out) {
    const char *vb = NULL, *ve = NULL;
    if (!PlutoJsonPathRange(begin, end, path, &vb, &ve)) return false;
    if (ve - vb == 4 && memcmp(vb, "true", 4) == 0) { *out = true; return true; }
    if (ve - vb == 5 && memcmp(vb, "false", 5) == 0) { *out = false; return true; }
    return false;
}

static bool PlutoJsonStringPath(const char *begin, const char *end, const char *path, char *out, size_t cap) {
    const char *vb = NULL, *ve = NULL;
    if (!PlutoJsonPathRange(begin, end, path, &vb, &ve) || vb >= ve || *vb != '"' || cap == 0) return false;
    const char *p = vb + 1; size_t n = 0;
    while (p < ve && *p != '"') {
        unsigned char c = (unsigned char)*p++;
        if (c == '\\') {
            if (p >= ve) return false;
            c = (unsigned char)*p++;
            if (c == 'n') c = '\n'; else if (c == 'r') c = '\r'; else if (c == 't') c = '\t';
            else if (c == 'u') { if (!PlutoJsonAppendUnicodeEscape(&p, ve, out, cap, &n)) return false; continue; }
        }
        if (n + 1 < cap) out[n++] = (char)c;
    }
    if (p >= ve || *p != '"') return false;
    out[n] = 0;
    return true;
}

static float PlutoReadNumber(const char *begin, const char *end, const char *path, float fallback) {
    double value;
    return PlutoJsonNumberPath(begin, end, path, &value) && isfinite(value) ? (float)value : fallback;
}

static int PlutoTrackIndex(const char *name) {
    static const char *names[] = {"v1", "v2", "v3", "v4", "v5", "v6", "a1", "a2", "a3", "a4", "a5", "a6"};
    for (int i = 0; i < TIMELINE_MAX_VIDEO_TRACKS + TIMELINE_MAX_AUDIO_TRACKS; i++)
        if (strcmp(name, names[i]) == 0) return i;
    return 0;
}

static const char *PlutoTrackName(int track) {
    static const char *names[] = {"v1", "v2", "v3", "v4", "v5", "v6", "a1", "a2", "a3", "a4", "a5", "a6"};
    if (track < 0) track = 0;
    if (track >= TIMELINE_MAX_VIDEO_TRACKS + TIMELINE_MAX_AUDIO_TRACKS) track = TIMELINE_MAX_VIDEO_TRACKS + TIMELINE_MAX_AUDIO_TRACKS - 1;
    return names[track];
}

static bool PlutoSyncTimeline(const char *json) {
    const char *array = strstr(json, "\"clips\":[");
    if (!array) return false;
    array += strlen("\"clips\":[");
    char selectedId[64] = {0};
    if (gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount)
        strncpy(selectedId, gTimelineClips[gTimelineSelected].id, sizeof(selectedId) - 1);
    int count = 0;
    const char *selectedBegin = NULL, *selectedEnd = NULL;
    const char *p = array;
    while (*p && *p != ']' && count < MAX_TIMELINE_CLIPS) {
        if (*p == ',' || *p == ' ' || *p == '\r' || *p == '\n' || *p == '\t') { p++; continue; }
        if (*p != '{') break;
        const char *begin = p, *end = NULL;
        int depth = 0; bool inString = false, escaped = false;
        for (; *p; p++) {
            char c = *p;
            if (inString) {
                if (escaped) escaped = false;
                else if (c == '\\') escaped = true;
                else if (c == '"') inString = false;
                continue;
            }
            if (c == '"') inString = true;
            else if (c == '{') depth++;
            else if (c == '}' && --depth == 0) { end = p + 1; p++; break; }
        }
        if (!end) break;
        TimelineClipUi *clip = &gTimelineClips[count];
        TimelineKeyframeUi *keptKeyframes = clip->keyframes; int keptKeyframeCap = clip->keyframeCap;
        memset(clip, 0, sizeof(*clip));
        clip->keyframes = keptKeyframes; clip->keyframeCap = keptKeyframeCap;
        clip->mediaIndex = -1;
        double start = 0.0, duration = 0.0;
        char track[16] = {0};
        if (PlutoJsonStringRange(begin, end, "id", clip->id, sizeof(clip->id)) &&
            PlutoJsonStringRange(begin, end, "label", clip->label, sizeof(clip->label))) {
            PlutoJsonStringRange(begin, end, "path", clip->path, sizeof(clip->path));
            PlutoJsonStringRange(begin, end, "track", track, sizeof(track));
            PlutoJsonStringRange(begin, end, "groupId", clip->groupId, sizeof(clip->groupId));
            PlutoJsonStringRange(begin, end, "linkedAudioId", clip->linkedId, sizeof(clip->linkedId));
            PlutoJsonStringRange(begin, end, "detachedFromVideoId", clip->detachedFromVideoId, sizeof(clip->detachedFromVideoId));
            PlutoJsonStringRange(begin, end, "unlinkedFromClipId", clip->unlinkedFromClipId, sizeof(clip->unlinkedFromClipId));
            PlutoJsonStringRange(begin, end, "kind", clip->kind, sizeof(clip->kind));
            PlutoJsonStringPath(begin, end, "props.transitionOut.type", clip->transitionType, sizeof(clip->transitionType));
            if (!PlutoJsonStringPath(begin, end, "props.blendMode", clip->blendMode, sizeof(clip->blendMode)))
                snprintf(clip->blendMode, sizeof(clip->blendMode), "Normal");
            PlutoJsonNumberRange(begin, end, "start", &start);
            PlutoJsonNumberRange(begin, end, "dur", &duration);
            clip->sourceOffset = PlutoReadNumber(begin, end, "sourceOffset", 0.f);
            clip->sourceDuration = PlutoReadNumber(begin, end, "sourceDuration", 0.f);
            {
                const char *rampKey = strstr(begin, "\"speedRamp\":[");
                if (rampKey && rampKey < end) {
                    const char *rp = rampKey + strlen("\"speedRamp\":[");
                    while (rp < end && *rp != ']' && clip->speedRampCount < 32) {
                        const char *ob = strchr(rp, '{');
                        const char *oe = ob ? strchr(ob, '}') : NULL;
                        if (!ob || !oe || oe >= end) break;
                        double rt = 0.0, rs = 1.0;
                        if (PlutoJsonNumberRange(ob, oe + 1, "t", &rt) && PlutoJsonNumberRange(ob, oe + 1, "s", &rs) &&
                            isfinite(rt) && isfinite(rs)) {
                            clip->speedRamp[clip->speedRampCount][0] = (float)rt;
                            clip->speedRamp[clip->speedRampCount][1] = (float)rs;
                            clip->speedRampCount++;
                        }
                        rp = oe + 1;
                        while (rp < end && (*rp == ',' || *rp == ' ')) rp++;
                    }
                }
            }
            clip->baseTransform[0] = PlutoReadNumber(begin, end, "props.transform.position.x", 0.f);
            clip->baseTransform[1] = PlutoReadNumber(begin, end, "props.transform.position.y", 0.f);
            clip->baseTransform[2] = PlutoReadNumber(begin, end, "props.transform.scale.w", 100.f);
            clip->baseTransform[3] = PlutoReadNumber(begin, end, "props.transform.scale.h", 100.f);
            clip->baseTransform[4] = PlutoReadNumber(begin, end, "props.transform.rotation", 0.f);
            clip->baseTransform[5] = PlutoReadNumber(begin, end, "props.transform.opacity", 100.f);
            if (clip->baseTransform[5] > 0.f && clip->baseTransform[5] <= 1.f) clip->baseTransform[5] *= 100.f;
            double clipSpeed = 1.0;
            PlutoJsonNumberPath(begin, end, "props.transform.speed", &clipSpeed);
            clip->speed = (clipSpeed > 0.0 && isfinite(clipSpeed)) ? (float)clipSpeed : 1.f;
            clip->transitionDuration = PlutoReadNumber(begin, end, "props.transitionOut.duration", 1.f);
            clip->audioVolume = PlutoReadNumber(begin, end, "props.audio.volume", 100.f);
            clip->audioPan = PlutoReadNumber(begin, end, "props.audio.pan", 0.f);
            clip->audioFadeInDuration = PlutoReadNumber(begin, end, "props.audio.fadeInDuration", 1.f);
            clip->audioFadeOutDuration = PlutoReadNumber(begin, end, "props.audio.fadeOutDuration", 1.f);
            PlutoJsonBoolPath(begin, end, "props.audio.fadeIn", &clip->audioFadeIn);
            PlutoJsonBoolPath(begin, end, "props.audio.fadeOut", &clip->audioFadeOut);
            clip->track = PlutoTrackIndex(track);
            PlutoJsonBoolPath(begin, end, "props.text.isSubtitle", &clip->isSubtitle);
            PlutoJsonBoolPath(begin, end, "props.text.isTitle", &clip->isTitle);
            PlutoJsonBoolPath(begin, end, "props.adjustmentLayer.enabled", &clip->isAdjustment);
            PlutoJsonBoolPath(begin, end, "props.mask.enabled", &clip->hasMask);
            PlutoJsonStringPath(begin, end, "props.text.sourceClipId", clip->subtitleSourceId, sizeof(clip->subtitleSourceId));
            if (clip->isSubtitle)
                PlutoJsonStringPath(begin, end, "props.text.content", clip->subtitleText, sizeof(clip->subtitleText));
            const char *hasAudio = strstr(begin, "\"hasAudio\":true");
            clip->hasAudio = hasAudio && hasAudio < end;
            for (int media = 0; media < gImportedCount; media++)
                if (clip->path[0] && strcmp(clip->path, gImported[media].path) == 0) {
                    clip->mediaIndex = media;
                    strncpy(clip->audioPath, gImported[media].audioPath, sizeof(clip->audioPath) - 1);
                    break;
                }
            clip->start = (float)start;
            clip->duration = (float)duration;
            const char *ka = strstr(begin, "\"keyframes\":[");
            if (ka && ka < end) {
                const char *kp = ka + strlen("\"keyframes\":[");
                while (kp < end && *kp != ']') {
                    if (*kp == ',' || *kp == ' ' || *kp == '\r' || *kp == '\n' || *kp == '\t') { kp++; continue; }
                    if (*kp != '{') break;
                    const char *kb = kp, *ke = NULL;
                    int kd = 0; bool ks = false, kesc = false;
                    for (; kp < end; kp++) {
                        char c = *kp;
                        if (ks) { if (kesc) kesc = false; else if (c == '\\') kesc = true; else if (c == '"') ks = false; continue; }
                        if (c == '"') ks = true;
                        else if (c == '{') kd++;
                        else if (c == '}' && --kd == 0) { ke = kp + 1; kp++; break; }
                    }
                    if (!ke) break;
                    double kt = 0.0;
                    if (PlutoJsonNumberRange(kb, ke, "time", &kt)) {
                        if (clip->keyframeCount >= clip->keyframeCap) {
                            int newCap = clip->keyframeCap ? clip->keyframeCap * 2 : 16;
                            TimelineKeyframeUi *grown = (TimelineKeyframeUi *)realloc(clip->keyframes, sizeof(TimelineKeyframeUi) * (size_t)newCap);
                            if (!grown) break;
                            clip->keyframes = grown; clip->keyframeCap = newCap;
                        }
                        TimelineKeyframeUi *keyframe = &clip->keyframes[clip->keyframeCount++];
                        memset(keyframe, 0, sizeof(*keyframe));
                        keyframe->time = (float)kt;
                        keyframe->curve[0] = .3333f; keyframe->curve[1] = .3333f;
                        keyframe->curve[2] = .6667f; keyframe->curve[3] = .6667f;
                        const char *curve = strstr(kb, "\"curve\":[");
                        if (curve && curve < ke) {
                            const char *cp = strchr(curve, '[');
                            if (cp) {
                                cp++;
                                for (int ci = 0; ci < 4; ci++) {
                                    char *next = NULL;
                                    double cv = strtod(cp, &next);
                                    if (next == cp || !isfinite(cv)) break;
                                    keyframe->curve[ci] = (float)cv;
                                    cp = next;
                                    while (*cp == ' ' || *cp == ',') cp++;
                                }
                            }
                        }
                        static const char *valuePaths[6] = {
                            "values.x", "values.y", "values.scaleW", "values.scaleH", "values.rotation", "values.opacity"
                        };
                        for (int field = 0; field < 6; field++) {
                            double value = 0.0;
                            if (PlutoJsonNumberPath(kb, ke, valuePaths[field], &value) && isfinite(value)) {
                                if (field == 5 && value > 0.0 && value <= 1.0) value *= 100.0;
                                keyframe->value[field] = (float)value;
                                keyframe->valueMask |= 1u << field;
                            }
                        }
                        const char *propertiesBegin = NULL, *propertiesEnd = NULL;
                        if (PlutoJsonMemberRange(kb, ke, "properties", &propertiesBegin, &propertiesEnd) &&
                            propertiesBegin < propertiesEnd && *propertiesBegin == '[') {
                            const char *pp = propertiesBegin + 1;
                            while (pp < propertiesEnd - 1 && keyframe->propertyCount < TIMELINE_MAX_KEYFRAME_PROPERTIES) {
                                if (*pp == ',' || *pp == ' ' || *pp == '\r' || *pp == '\n' || *pp == '\t') { pp++; continue; }
                                if (*pp != '{') break;
                                const char *pb = pp, *pe = NULL;
                                int pd = 0; bool ps = false, pesc = false;
                                for (; pp < propertiesEnd; pp++) {
                                    char c = *pp;
                                    if (ps) { if (pesc) pesc = false; else if (c == '\\') pesc = true; else if (c == '"') ps = false; continue; }
                                    if (c == '"') ps = true;
                                    else if (c == '{') pd++;
                                    else if (c == '}' && --pd == 0) { pe = pp + 1; pp++; break; }
                                }
                                if (!pe) break;
                                TimelineKeyframePropertyUi property = {0};
                                double value = 0.0;
                                if (PlutoJsonStringRange(pb, pe, "path", property.path, sizeof(property.path)) &&
                                    PlutoJsonNumberRange(pb, pe, "value", &value) && isfinite(value)) {
                                    const char *relative = strncmp(property.path, "props.", 6) == 0 ? property.path + 6 : property.path;
                                    if (relative != property.path) memmove(property.path, relative, strlen(relative) + 1);
                                    property.value = (float)value;
                                    keyframe->properties[keyframe->propertyCount++] = property;
                                }
                            }
                        }
                    }
                }
            }
            if (selectedId[0] && strcmp(selectedId, clip->id) == 0) { selectedBegin = begin; selectedEnd = end; }
            count++;
        }
    }
    gTimelineClipCount = count;
    gTimelineSelected = -1;
    for (int i = 0; i < count; i++) if (selectedId[0] && strcmp(selectedId, gTimelineClips[i].id) == 0) gTimelineSelected = i;
    if (gTimelineSelected >= 0 && selectedBegin && selectedEnd) PlutoHydrateInspector(selectedBegin, selectedEnd);
    else gTextTitleSelected = false;
    if (strstr(json, "\"snapping\":false")) gTimelineSnap = false;
    else if (strstr(json, "\"snapping\":true")) gTimelineSnap = true;
    return true;
}

static bool PlutoTimelineCall(const char *request) {
    if (!gBackend.request) { strcpy(gBackendMessage, "Rust backend DLL is unavailable"); return false; }
    char *response = gBackend.request(request);
    bool okay = response && strstr(response, "\"ok\":true") != NULL;
    if (okay) {
        PlutoSyncTimeline(response);
        gBackendMessage[0] = 0;
    } else if (response) {
        PlutoJsonString(response, "error", gBackendMessage, sizeof(gBackendMessage));
    }
    if (response) gBackend.release(response);
    return okay;
}

/* Live drag updates intentionally skip full timeline JSON serialization/parsing.
   The authoritative state changes synchronously in Rust; one full sync occurs on release. */
static bool PlutoTimelineCallFast(const char *request) {
    if (!gBackend.request) { strcpy(gBackendMessage, "Rust backend DLL is unavailable"); return false; }
    char *response = gBackend.request(request);
    bool okay = response && strstr(response, "\"ok\":true") != NULL;
    if (okay) gBackendMessage[0] = 0;
    else if (response) PlutoJsonString(response, "error", gBackendMessage, sizeof(gBackendMessage));
    if (response) gBackend.release(response);
    return okay;
}

static void PlutoTimelineSelect(int index) {
    if (index >= 0 && index < gTimelineClipCount) gMediaSelected = -1;
    if (index < 0 || index >= gTimelineClipCount || index == gTimelineSelected) return;
    /* Flush and close a text edit before inspector hydration replaces its global state. */
    PlutoTextAutoUpdateFlush();
    PlutoTimelineEndPropertyEdit();
    gTimelineSelected = index;
    gSelectedKeyframeClip = -1;
    gSelectedKeyframeTime = -1.f;
    if (PlutoTimelineCall("{\"command\":\"timeline_get\"}"))
        PlutoTimelineHydrateInspectorAt(gPlayhead);
    gPreviewDirty = true;
}

static void PlutoJsonEscape(const char *src, char *dst, size_t cap) {
    size_t n = 0;
    if (!cap) return;
    while (*src && n + 7 < cap) {
        unsigned char c = (unsigned char)*src++;
        if (c == '"' || c == '\\') { dst[n++] = '\\'; dst[n++] = (char)c; }
        else if (c == '\n') { dst[n++] = '\\'; dst[n++] = 'n'; }
        else if (c == '\r') { dst[n++] = '\\'; dst[n++] = 'r'; }
        else if (c == '\t') { dst[n++] = '\\'; dst[n++] = 't'; }
        else if (c < 0x20) { n += (size_t)snprintf(dst + n, cap - n, "\\u%04x", c); }
        else dst[n++] = (char)c;
    }
    dst[n] = 0;
}

static int PlutoRecoveryMediaFolderForPath(const char *path) {
    /* -2 means this was not a path from the recovery snapshot; -1 is a valid
       assignment to the root library (All Media). Keep matching after the
       initial import queue so a missing file can be reimported later. */
    if (!path || !path[0]) return -2;
    for (int i = 0; i < gRecoveryMediaCount; i++) {
        if (!gRecoveryMediaConsumed[i] && strcmp(path, gRecoveryMediaPaths[i]) == 0) {
            gRecoveryMediaConsumed[i] = true;
            return gRecoveryMediaFolders[i];
        }
    }
    return -2;
}

static bool PlutoTimelineAddMedia(int mediaIndex, float start, int track) {
    if (mediaIndex < 0 || mediaIndex >= gImportedCount || gTimelineClipCount >= MAX_TIMELINE_CLIPS) return false;
    ImportedMedia *media = &gImported[mediaIndex];
    char path[2048], label[520], id[64], request[4096];
    PlutoJsonEscape(media->path, path, sizeof(path));
    PlutoJsonEscape(media->name, label, sizeof(label));
    snprintf(id, sizeof(id), "clip-%llu", (unsigned long long)gClipSerial++);
    if ((strcmp(media->kind, "audio") == 0) != (track >= TIMELINE_MAX_VIDEO_TRACKS)) track = strcmp(media->kind, "audio") == 0 ? TIMELINE_MAX_VIDEO_TRACKS : 0;
    const char *extraProps = media->isAdjustment ? "\"adjustmentLayer\":{\"enabled\":true}" : "";
    snprintf(request, sizeof(request),
             "{\"command\":\"timeline_add_clip\",\"clip\":{\"id\":\"%s\",\"track\":\"%s\",\"start\":%.4f,\"dur\":%.4f,\"label\":\"%s\",\"path\":\"%s\",\"kind\":\"%s\",\"hasAudio\":%s,\"sourceOffset\":0,\"sourceDuration\":%.4f,\"props\":{%s}}}",
             id, PlutoTrackName(track), fmaxf(0.f, start), fmaxf(.05f, media->duration), label, path,
             media->kind, media->hasAudio ? "true" : "false", media->duration, extraProps);
    if (!PlutoTimelineCall(request)) return false;
    for (int i = 0; i < gTimelineClipCount; i++) if (strcmp(gTimelineClips[i].id, id) == 0) { PlutoTimelineSelect(i); break; }
    gPreviewDirty = true;
    return true;
}

static void PlutoResolveTextPlacement(float requestedStart, float duration, bool isSubtitle,
                                      int *outTrack, float *outStart) {
    int chosenTrack = TIMELINE_MAX_VIDEO_TRACKS - 1; /* V6 is the topmost video lane. */
    float chosenStart = fmaxf(0.f, requestedStart);
    if (isSubtitle) {
        if (outTrack) *outTrack = chosenTrack;
        if (outStart) *outStart = chosenStart;
        return;
    }

    const float safeDuration = fmaxf(.05f, duration);
    for (int track = TIMELINE_MAX_VIDEO_TRACKS - 1; track >= 0; track--) {
        bool occupied = false;
        for (int i = 0; i < gTimelineClipCount; i++) {
            const TimelineClipUi *other = &gTimelineClips[i];
            if (other->isSubtitle || other->track != track) continue;
            float otherEnd = other->start + other->duration;
            if (chosenStart < otherEnd - .001f && chosenStart + safeDuration > other->start + .001f) {
                occupied = true;
                break;
            }
        }
        if (!occupied) {
            chosenTrack = track;
            if (outTrack) *outTrack = chosenTrack;
            if (outStart) *outStart = chosenStart;
            return;
        }
    }

    /* All six layers are busy for the requested interval. Append the text
       after the last video clip rather than covering unrelated media. */
    float videoEnd = 0.f;
    for (int i = 0; i < gTimelineClipCount; i++) {
        const TimelineClipUi *other = &gTimelineClips[i];
        if (!other->isSubtitle && other->track >= 0 && other->track < TIMELINE_MAX_VIDEO_TRACKS)
            videoEnd = fmaxf(videoEnd, other->start + other->duration);
    }
    if (outTrack) *outTrack = TIMELINE_MAX_VIDEO_TRACKS - 1;
    if (outStart) *outStart = fmaxf(chosenStart, videoEnd);
}

static bool PlutoTimelineAddTitleClip(const char *path, const char *textJson, float start, float duration) {
    if (!path || !*path || !textJson || gTimelineClipCount >= MAX_TIMELINE_CLIPS) return false;
    char escapedPath[2048], id[64], request[8192];
    PlutoJsonEscape(path, escapedPath, sizeof(escapedPath));
    bool isSubtitle = strstr(textJson, "\"isSubtitle\":true") != NULL;
    bool idInUse;
    do {
        snprintf(id, sizeof(id), isSubtitle ? "subtitle-%llu" : "title-%llu", (unsigned long long)gClipSerial++);
        idInUse = false;
        for (int i = 0; i < gTimelineClipCount; i++) {
            if (strcmp(gTimelineClips[i].id, id) == 0) { idInUse = true; break; }
        }
    } while (idInUse);
    int destinationTrack = TIMELINE_MAX_VIDEO_TRACKS - 1;
    float destinationStart = fmaxf(0.f, start);
    PlutoResolveTextPlacement(destinationStart, duration, isSubtitle, &destinationTrack, &destinationStart);
    int n = snprintf(request, sizeof(request),
        "{\"command\":\"timeline_add_clip\",\"clip\":{\"id\":\"%s\",\"track\":\"%s\",\"start\":%.4f,\"dur\":%.4f,\"label\":\"%s\",\"path\":\"%s\",\"kind\":\"image\",\"hasAudio\":false,\"sourceOffset\":0,\"sourceDuration\":%.4f,\"props\":{\"text\":%s}}}",
        id, PlutoTrackName(destinationTrack), destinationStart, fmaxf(.05f, duration),
        isSubtitle ? "Subtitle" : "Title", escapedPath, fmaxf(.05f, duration), textJson);
    if (n <= 0 || (size_t)n >= sizeof(request) || !PlutoTimelineCall(request)) return false;
    int createdIndex = -1;
    for (int i = 0; i < gTimelineClipCount; i++) {
        if (strcmp(gTimelineClips[i].id, id) == 0) { createdIndex = i; break; }
    }
    /* A successful backend response should include the new text clip. Refresh
       once if the frontend snapshot lagged, rather than silently leaving it
       present in Rust but not visible/selectable. */
    if (createdIndex < 0 && PlutoTimelineCall("{\"command\":\"timeline_get\"}")) {
        for (int i = 0; i < gTimelineClipCount; i++) {
            if (strcmp(gTimelineClips[i].id, id) == 0) { createdIndex = i; break; }
        }
    }
    if (createdIndex < 0) {
        if (!gBackendMessage[0]) strcpy(gBackendMessage, "The title was not returned by the timeline backend");
        return false;
    }
    PlutoTimelineSelect(createdIndex);
    gTimelinePendingVideoTrack = isSubtitle ? -1 : destinationTrack;
    gRightTab = 3;
    gTextTitleSelected = true;
    gPreviewDirty = true;
    return true;
}

static bool PlutoTimelineUpdateTitleClip(const char *clipId, const char *path, const char *textJson, bool live) {
    if (!clipId || !*clipId || !path || !*path || !textJson) return false;
    char escapedId[160], escapedPath[2048], request[8192];
    PlutoJsonEscape(clipId, escapedId, sizeof(escapedId));
    PlutoJsonEscape(path, escapedPath, sizeof(escapedPath));
    int n = snprintf(request, sizeof(request),
        "{\"command\":\"timeline_update_title_clip\",\"id\":\"%s\",\"path\":\"%s\",\"text\":%s,\"at\":%.6f,\"live\":%s}",
        escapedId, escapedPath, textJson, gPlayhead, live ? "true" : "false");
    if (n <= 0 || (size_t)n >= sizeof(request)) return false;
    bool okay;
    if (live) {
        gTimelinePropertyEditOpen = true;
        okay = PlutoTimelineCallFast(request);
    } else okay = PlutoTimelineCall(request);
    if (okay) {
        gTextTitleSelected = true;
        gRightTab = 3;
        gPreviewDirty = true;
        gPreviewDebounce = 0.f;
    }
    return okay;
}

static bool PlutoTimelineMove(int index, float start, int track) {
    if (index < 0 || index >= gTimelineClipCount) return false;
    char id[128], request[512]; PlutoJsonEscape(gTimelineClips[index].id, id, sizeof(id));
    float snapThreshold = fmaxf(.18f, fminf(.75f, 13.f / fmaxf(1.f, 21.5f * gTimelineZoom)));
    if (gTimelineClips[index].isSubtitle) track = gTimelineClips[index].track;
    snprintf(request, sizeof(request), "{\"command\":\"timeline_move_clip\",\"id\":\"%s\",\"start\":%.4f,\"track\":\"%s\",\"playhead\":%.4f,\"snapThreshold\":%.4f}",
             id, fmaxf(0.f, start), PlutoTrackName(track), gPlayhead, snapThreshold);
    bool okay = PlutoTimelineCall(request);
    if (okay) gPreviewDirty = true;
    return okay;
}

static bool PlutoTimelineTrim(int index, float start, float end) {
    if (index < 0 || index >= gTimelineClipCount) return false;
    char id[128], request[512]; PlutoJsonEscape(gTimelineClips[index].id, id, sizeof(id));
    snprintf(request, sizeof(request),
             "{\"command\":\"timeline_trim_clip\",\"id\":\"%s\",\"start\":%.6f,\"end\":%.6f,\"sourceDuration\":%.6f}",
             id, fmaxf(0.f, start), end, gTimelineClips[index].sourceDuration);
    bool okay = PlutoTimelineCall(request);
    if (okay) gPreviewDirty = true;
    return okay;
}

static bool PlutoTimelineDelete(int index) {
    if (index < 0 || index >= gTimelineClipCount) return false;
    char id[128], request[256]; PlutoJsonEscape(gTimelineClips[index].id, id, sizeof(id));
    snprintf(request, sizeof(request), "{\"command\":\"timeline_delete_clip\",\"id\":\"%s\"}", id);
    bool okay = PlutoTimelineCall(request);
    if (okay) {
        gPreviewDirty = true;
        gSelectedKeyframeClip = -1;
        gSelectedKeyframeTime = -1.f;
    }
    return okay;
}

static bool PlutoTimelineGroupSelected(void) {
    char request[8192];
    int used = snprintf(request, sizeof(request), "{\"command\":\"timeline_group_clips\",\"groupId\":\"group-%llu\",\"ids\":[",
                        (unsigned long long)gClipSerial++);
    int selected = 0;
    for (int i = 0; i < gTimelineClipCount; i++) {
        if (!gTimelineMultiSelect[i]) continue;
        char escaped[160]; PlutoJsonEscape(gTimelineClips[i].id, escaped, sizeof(escaped));
        int n = snprintf(request + used, sizeof(request) - (size_t)used, "%s\"%s\"", selected ? "," : "", escaped);
        if (n < 0 || (size_t)n >= sizeof(request) - (size_t)used) return false;
        used += n; selected++;
    }
    if (selected < 2 || (size_t)used + 3 >= sizeof(request)) return false;
    strcpy(request + used, "]}");
    return PlutoTimelineCall(request);
}

static bool PlutoTimelineUngroup(int index) {
    if (index < 0 || index >= gTimelineClipCount) return false;
    char id[160], request[256]; PlutoJsonEscape(gTimelineClips[index].id, id, sizeof(id));
    snprintf(request, sizeof(request), "{\"command\":\"timeline_ungroup_clip\",\"id\":\"%s\"}", id);
    return PlutoTimelineCall(request);
}

static bool PlutoTimelineSeparateAudio(int index) {
    if (index < 0 || index >= gTimelineClipCount) return false;
    char id[160], request[512], audioId[64];
    PlutoJsonEscape(gTimelineClips[index].id, id, sizeof(id));
    snprintf(audioId, sizeof(audioId), "audio-%llu", (unsigned long long)gClipSerial++);
    snprintf(request, sizeof(request), "{\"command\":\"timeline_separate_audio\",\"id\":\"%s\",\"audioId\":\"%s\"}", id, audioId);
    bool okay = PlutoTimelineCall(request);
    if (okay) gPreviewDirty = true;
    return okay;
}

static bool PlutoTimelineLinkAudio(int videoIndex, int audioIndex) {
    if (videoIndex < 0 || videoIndex >= gTimelineClipCount || audioIndex < 0 || audioIndex >= gTimelineClipCount) return false;
    char videoId[160], audioId[160], request[512];
    PlutoJsonEscape(gTimelineClips[videoIndex].id, videoId, sizeof(videoId));
    PlutoJsonEscape(gTimelineClips[audioIndex].id, audioId, sizeof(audioId));
    snprintf(request, sizeof(request), "{\"command\":\"timeline_link_clips\",\"videoId\":\"%s\",\"audioId\":\"%s\"}", videoId, audioId);
    bool okay = PlutoTimelineCall(request);
    if (okay) gPreviewDirty = true;
    return okay;
}

static bool PlutoTimelineRelinkClip(int clipIndex, int mediaIndex) {
    if (clipIndex < 0 || clipIndex >= gTimelineClipCount || mediaIndex < 0 || mediaIndex >= gImportedCount) return false;
    ImportedMedia *media = &gImported[mediaIndex];
    char id[160], path[6144], label[160], request[7000];
    PlutoJsonEscape(gTimelineClips[clipIndex].id, id, sizeof(id));
    PlutoJsonEscape(media->path, path, sizeof(path));
    PlutoJsonEscape(media->name, label, sizeof(label));
    char kind[64]; PlutoJsonEscape(media->kind, kind, sizeof(kind));
    snprintf(request, sizeof(request), "{\"command\":\"timeline_relink_clip\",\"id\":\"%s\",\"path\":\"%s\",\"label\":\"%s\",\"kind\":\"%s\",\"hasAudio\":%s,\"sourceDuration\":%.6f}",
             id, path, label, kind, media->hasAudio ? "true" : "false", fmaxf(.05f, media->duration));
    bool okay = PlutoTimelineCall(request);
    if (okay) { gPreviewDirty = true; gPreviewDebounce = 0.f; }
    return okay;
}

static bool PlutoTimelineReattachAudio(int videoIndex, int audioIndex) {
    if (videoIndex < 0 || videoIndex >= gTimelineClipCount || audioIndex < 0 || audioIndex >= gTimelineClipCount) return false;
    char videoId[160], audioId[160], request[512];
    PlutoJsonEscape(gTimelineClips[videoIndex].id, videoId, sizeof(videoId));
    PlutoJsonEscape(gTimelineClips[audioIndex].id, audioId, sizeof(audioId));
    snprintf(request, sizeof(request), "{\"command\":\"timeline_reattach_audio\",\"videoId\":\"%s\",\"audioId\":\"%s\"}", videoId, audioId);
    bool okay = PlutoTimelineCall(request);
    if (okay) { gPreviewDirty = true; gPreviewDebounce = 0.f; }
    return okay;
}

static bool PlutoTimelineUnlink(int index) {
    if (index < 0 || index >= gTimelineClipCount) return false;
    char id[160], request[256]; PlutoJsonEscape(gTimelineClips[index].id, id, sizeof(id));
    snprintf(request, sizeof(request), "{\"command\":\"timeline_unlink_clip\",\"id\":\"%s\"}", id);
    return PlutoTimelineCall(request);
}

static bool PlutoTimelineSplit(int index, float at) {
    if (index < 0 || index >= gTimelineClipCount) return false;
    char id[128], rightId[64], request[384];
    PlutoJsonEscape(gTimelineClips[index].id, id, sizeof(id));
    snprintf(rightId, sizeof(rightId), "clip-%llu", (unsigned long long)gClipSerial++);
    snprintf(request, sizeof(request), "{\"command\":\"timeline_split_clip\",\"id\":\"%s\",\"at\":%.4f,\"rightId\":\"%s\"}", id, at, rightId);
    if (!PlutoTimelineCall(request)) return false;
    for (int i = 0; i < gTimelineClipCount; i++) if (strcmp(gTimelineClips[i].id, rightId) == 0) { gTimelineSelected = i; break; }
    gPreviewDirty = true;
    return true;
}

static bool PlutoTimelineSnap(bool enabled) {
    bool okay = PlutoTimelineCall(enabled ? "{\"command\":\"timeline_set_snapping\",\"enabled\":true}" : "{\"command\":\"timeline_set_snapping\",\"enabled\":false}");
    if (okay) gTimelineSnap = enabled;
    return okay;
}

static bool PlutoTimelineAddKeyframe(float at) {
    if (gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return false;
    char id[128], request[768]; PlutoJsonEscape(gTimelineClips[gTimelineSelected].id, id, sizeof(id));
    snprintf(request, sizeof(request), "{\"command\":\"timeline_add_keyframe\",\"id\":\"%s\",\"tab\":\"%s\",\"at\":%.4f,\"values\":{\"x\":%.4f,\"y\":%.4f,\"scaleW\":%.4f,\"scaleH\":%.4f,\"rotation\":%.4f,\"opacity\":%.4f}}",
             id, kKeyframeTabNames[gRightTab >= 0 && gRightTab < KF_TAB_COUNT ? gRightTab : 0], at, gNum[0], gNum[1], gNum[2], gNum[3], gRotT, gSlT[0] * 100.f);
    bool okay = PlutoTimelineCall(request);
    if (okay) {
        gPreviewDirty = true;
        TimelineCurveGraphRangeInvalidate();
        PlutoTimelineHydrateInspectorAt(gPlayhead);
    }
    return okay;
}

/* tab < 0 removes the whole keyframe; otherwise only that inspector tab's values. */
static bool PlutoTimelineDeleteKeyframeTab(int index, float at, int tab) {
    if (index < 0 || index >= gTimelineClipCount) return false;
    char id[128], request[512];
    PlutoJsonEscape(gTimelineClips[index].id, id, sizeof(id));
    if (tab >= 0 && tab < KF_TAB_COUNT)
        snprintf(request, sizeof(request),
            "{\"command\":\"timeline_delete_keyframe\",\"id\":\"%s\",\"tab\":\"%s\",\"at\":%.6f}", id, kKeyframeTabNames[tab], at);
    else
        snprintf(request, sizeof(request),
            "{\"command\":\"timeline_delete_keyframe\",\"id\":\"%s\",\"at\":%.6f}", id, at);
    PlutoTimelineEndPropertyEdit();
    bool okay = PlutoTimelineCall(request);
    if (okay) {
        gSelectedKeyframeClip = -1;
        gSelectedKeyframeTime = -1.f;
        gPreviewDirty = true;
        gPreviewDebounce = 0.f;
        TimelineCurveGraphRangeInvalidate();
        PlutoTimelineHydrateInspectorAt(gPlayhead);
    }
    return okay;
}

static bool PlutoTimelineDeleteKeyframe(int index, float at) { return PlutoTimelineDeleteKeyframeTab(index, at, -1); }

static bool PlutoTimelineHistory(bool redo) {
    bool okay = PlutoTimelineCall(redo ? "{\"command\":\"timeline_redo\"}" : "{\"command\":\"timeline_undo\"}");
    if (okay) {
        gSelectedKeyframeClip = -1;
        gSelectedKeyframeTime = -1.f;
        /* Undo/redo returns the authoritative timeline; refresh the preview immediately. */
        gPreviewDirty = true;
        gPreviewDebounce = 0.f;
    }
    return okay;
}

static const char *PlutoWhisperTierName(int index) {
    static const char *tiers[3] = {"performance", "balanced", "quality"};
    return index >= 0 && index < 3 ? tiers[index] : "performance";
}

static void PlutoWhisperModelsRefresh(void) {
    if (!gBackend.request || !gBackend.release) return;
    char *response = gBackend.request("{\"command\":\"models_status\"}");
    if (!response) return;
    if (strstr(response, "\"ok\":true")) {
        static const char *keys[3] = {"performanceInstalled", "balancedInstalled", "qualityInstalled"};
        for (int i = 0; i < 3; i++) {
            char token[64];
            snprintf(token, sizeof(token), "\"%s\":true", keys[i]);
            gWhisperModels[i].installed = strstr(response, token) != NULL;
        }
    } else {
        PlutoJsonString(response, "error", gBackendMessage, sizeof(gBackendMessage));
    }
    gBackend.release(response);
}

static void PlutoWhisperModelStart(int index) {
    if (index < 0 || index >= 3 || !gBackend.submit) return;
    char request[128];
    snprintf(request, sizeof(request), "{\"command\":\"download_model\",\"tier\":\"%s\"}", PlutoWhisperTierName(index));
    uint64_t id = gBackend.submit(request);
    if (!id) {
        strcpy(gBackendMessage, "Could not queue model download");
        return;
    }
    gWhisperModels[index].downloading = true;
    gWhisperModels[index].progress = 0.f;
    gWhisperModels[index].requestId = id;
    gWhisperModels[index].state = 1;
    snprintf(gWhisperModels[index].detail, sizeof(gWhisperModels[index].detail), "Queued");
    gBackendMessage[0] = 0;
}

static void PlutoWhisperModelCancel(int index) {
    if (index < 0 || index >= 3 || !gBackend.submit || !gWhisperModels[index].requestId) return;
    char request[128];
    snprintf(request, sizeof(request), "{\"command\":\"cancel_model_download\",\"downloadId\":%llu}",
             (unsigned long long)gWhisperModels[index].requestId);
    (void)gBackend.submit(request);
    snprintf(gWhisperModels[index].detail, sizeof(gWhisperModels[index].detail), "Cancelling…");
}

static bool PlutoWhisperCaptureSelectedSource(void) {
    gSubtitleSourceValid = false;
    gSubtitleSourceClipId[0] = gSubtitleSourcePath[0] = gSubtitleSourceLabel[0] = 0;
    gSubtitleSourceStart = gSubtitleSourceDuration = gSubtitleSourceOffset = 0.f;
    gSubtitleSourceSpeed = 1.f;
    if (gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) {
        snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail), "Select an audio or video clip on the timeline first.");
        return false;
    }
    const TimelineClipUi *clip = &gTimelineClips[gTimelineSelected];
    const bool audioTrack = clip->track >= TIMELINE_MAX_VIDEO_TRACKS || strcmp(clip->kind, "audio") == 0;
    if (clip->isSubtitle || clip->isTitle || (!audioTrack && !clip->hasAudio)) {
        snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail), "Select an audio clip or a video clip that contains audio.");
        return false;
    }
    if (!clip->path[0] || !FileExists(clip->path)) {
        snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail), "The selected clip's source media is unavailable.");
        return false;
    }
    if (!(clip->duration > 0.f) || !isfinite(clip->duration)) {
        snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail), "The selected clip has no valid audio duration.");
        return false;
    }
    snprintf(gSubtitleSourceClipId, sizeof(gSubtitleSourceClipId), "%s", clip->id);
    snprintf(gSubtitleSourcePath, sizeof(gSubtitleSourcePath), "%s", clip->path);
    snprintf(gSubtitleSourceLabel, sizeof(gSubtitleSourceLabel), "%s", clip->label);
    gSubtitleSourceStart = clip->start;
    gSubtitleSourceDuration = clip->duration;
    gSubtitleSourceOffset = fmaxf(0.f, clip->sourceOffset);
    gSubtitleSourceSpeed = clip->speed > 0.f && isfinite(clip->speed) ? clip->speed : 1.f;
    gSubtitleSourceValid = true;
    gSubtitleTranscriptionDetail[0] = 0;
    return true;
}

static uint64_t PlutoWhisperTranscribeStart(int index) {
    if (index < 0 || index >= 3) {
        snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail), "Choose a transcription quality first.");
        return 0;
    }
    if (!gBackend.submit) {
        snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail), "The transcription backend is unavailable. Restart Stella and try again.");
        return 0;
    }
    if (!gSubtitleSourceValid) {
        snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail), "Select an audio clip or a video clip containing audio.");
        return 0;
    }
    if (!gWhisperModels[index].installed) {
        snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail), "Download the selected model before transcribing.");
        return 0;
    }
    char escapedId[512], escapedPath[6144], request[8192];
    PlutoJsonEscape(gSubtitleSourceClipId, escapedId, sizeof(escapedId));
    PlutoJsonEscape(gSubtitleSourcePath, escapedPath, sizeof(escapedPath));
    int n = snprintf(request, sizeof(request),
        "{\"command\":\"transcribe_clip\",\"tier\":\"%s\",\"sourceClipId\":\"%s\",\"sourcePath\":\"%s\",\"clipStart\":%.6f,\"clipDuration\":%.6f,\"sourceOffset\":%.6f,\"speed\":%.6f}",
        PlutoWhisperTierName(index), escapedId, escapedPath,
        (double)gSubtitleSourceStart, (double)gSubtitleSourceDuration,
        (double)gSubtitleSourceOffset, (double)gSubtitleSourceSpeed);
    if (n <= 0 || (size_t)n >= sizeof(request)) {
        snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail), "The transcription request is too large.");
        return 0;
    }
    uint64_t id = gBackend.submit(request);
    if (id) {
        gSubtitleTranscriptionRequestId = id;
        gSubtitleTranscriptionState = 1;
        gSubtitleTranscriptionProgress = 0.f;
        gSubtitleTranscriptionJson[0] = 0;
        snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail), "Preparing audio…");
    } else {
        snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail),
                 "The transcription worker could not accept the job. Restart Stella and try again.");
    }
    return id;
}

static void PlutoWhisperTranscribeCancel(void) {
    if (!gBackend.submit || !gSubtitleTranscriptionRequestId) return;
    char request[160];
    snprintf(request, sizeof(request), "{\"command\":\"cancel_transcription\",\"transcriptionId\":%llu}",
             (unsigned long long)gSubtitleTranscriptionRequestId);
    (void)gBackend.submit(request);
    snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail), "Cancelling transcription…");
}

static void PlutoCancelExport(void) {
    if (!gBackend.submit) return;
    (void)gBackend.submit("{\"command\":\"cancel_export\"}");
}

static void PlutoPollBackend(void) {
    if (!gBackend.poll) return;
    for (int i = 0; i < 16; i++) {
        char *event = gBackend.poll();
        if (!event) break;
        if (strstr(event, "\"command\":\"model_download\"")) {
            char tier[32] = {0}, state[32] = {0}, detail[128] = {0};
            double requestId = 0.0, percent = 0.0;
            PlutoJsonString(event, "tier", tier, sizeof(tier));
            PlutoJsonString(event, "state", state, sizeof(state));
            PlutoJsonString(event, "detail", detail, sizeof(detail));
            PlutoJsonNumber(event, "requestId", &requestId);
            bool hasPercent = PlutoJsonNumber(event, "percent", &percent);
            int index = strcmp(tier, "performance") == 0 ? 0 :
                        strcmp(tier, "balanced") == 0 ? 1 :
                        strcmp(tier, "quality") == 0 ? 2 : -1;
            if (index >= 0 && (uint64_t)requestId == gWhisperModels[index].requestId) {
                StellaWhisperModelUi *model = &gWhisperModels[index];
                if (state[0]) {
                    if (strcmp(state, "downloading") == 0 || strcmp(state, "starting") == 0) {
                        model->state = 1; model->downloading = true;
                    } else if (strcmp(state, "verifying") == 0) {
                        model->state = 2; model->downloading = true;
                    } else if (strcmp(state, "complete") == 0) {
                        model->state = 3; model->installed = true; model->downloading = false;
                        model->progress = 1.f; model->requestId = 0;
                    } else if (strcmp(state, "cancelled") == 0) {
                        model->state = 4; model->downloading = false; model->requestId = 0;
                    } else if (strcmp(state, "error") == 0) {
                        model->state = 5; model->downloading = false; model->requestId = 0;
                    }
                }
                if (hasPercent && percent >= 0.0 && percent <= 100.0) model->progress = (float)(percent / 100.0);
                if (detail[0]) snprintf(model->detail, sizeof(model->detail), "%.127s", detail);
                if (strcmp(state, "error") == 0 && detail[0]) snprintf(gBackendMessage, sizeof(gBackendMessage), "%.255s", detail);
                else if (strcmp(state, "complete") == 0) snprintf(gBackendMessage, sizeof(gBackendMessage), "%s model ready", index == 0 ? "Performance" : index == 1 ? "Balanced" : "Quality");
                else if (strcmp(state, "cancelled") == 0) snprintf(gBackendMessage, sizeof(gBackendMessage), "Model download cancelled");
            }
        } else if (strstr(event, "\"command\":\"import_progress\"")) {
            double requestId = 0.0, progress = 0.0, duration = 0.0;
            if (PlutoJsonNumber(event, "requestId", &requestId)) {
                int j = PlutoImportJobFind((uint64_t)requestId);
                if (j >= 0) {
                    ImportJob *job = &gImportJobs[j];
                    if (PlutoJsonNumber(event, "progress", &progress) && (float)progress > job->progress)
                        job->progress = fminf(1.f, (float)progress);
                    PlutoJsonString(event, "stage", job->stage, sizeof(job->stage));
                    if (PlutoJsonNumber(event, "duration", &duration) && duration > 0.0) {
                        job->duration = (float)duration; job->hasDuration = true;
                    }
                    char thumbPath[1024];
                    if (!job->thumbnail.id && PlutoJsonString(event, "thumbnailPath", thumbPath, sizeof(thumbPath))) {
                        job->thumbnail = LoadTexture(thumbPath);
                        if (job->thumbnail.id) SetTextureFilter(job->thumbnail, TEXTURE_FILTER_BILINEAR);
                    }
                }
            }
        } else if (strstr(event, "\"command\":\"transcription\"")) {
            char state[32] = {0}, detail[256] = {0}, sourceId[64] = {0};
            double requestId = 0.0, progress = 0.0;
            PlutoJsonString(event, "state", state, sizeof(state));
            PlutoJsonString(event, "detail", detail, sizeof(detail));
            PlutoJsonString(event, "sourceClipId", sourceId, sizeof(sourceId));
            PlutoJsonNumber(event, "requestId", &requestId);
            PlutoJsonNumber(event, "progress", &progress);
            if (gSubtitleTranscriptionRequestId && (uint64_t)requestId == gSubtitleTranscriptionRequestId &&
                strcmp(sourceId, gSubtitleSourceClipId) == 0) {
                gSubtitleTranscriptionProgress = (float)fmin(1.0, fmax(0.0, progress / 100.0));
                if (detail[0]) snprintf(gSubtitleTranscriptionDetail, sizeof(gSubtitleTranscriptionDetail), "%.255s", detail);
                if (strcmp(state, "complete") == 0) {
                    snprintf(gSubtitleTranscriptionJson, sizeof(gSubtitleTranscriptionJson), "%.2097151s", event);
                    gSubtitleTranscriptionState = 2;
                    gSubtitleTranscriptionProgress = 1.f;
                    gSubtitleTranscriptionRequestId = 0;
                } else if (strcmp(state, "cancelled") == 0) {
                    gSubtitleTranscriptionState = 3;
                    gSubtitleTranscriptionRequestId = 0;
                } else if (strcmp(state, "error") == 0) {
                    gSubtitleTranscriptionState = 4;
                    gSubtitleTranscriptionRequestId = 0;
                } else {
                    gSubtitleTranscriptionState = 1;
                }
            }
        } else if (strstr(event, "\"command\":\"preview_frame\"")) {
            double requestId = 0.0;
            StellaPreviewRequest completedRequest = {0};
            bool matchingRequest = PlutoJsonNumber(event, "requestId", &requestId) &&
                                   PlutoCompletePreviewRequest((uint64_t)requestId, &completedRequest);
            if (!matchingRequest && strstr(event, "\"sharedGl\":true") && gBackend.discardGlPreview && requestId > 0.0)
                PlutoDiscardGl((uint64_t)requestId);
            if (matchingRequest) {
                const float requestAt = completedRequest.at;
                const int requestRes = completedRequest.resolution;
                const int requestFps = completedRequest.fps > 0 ? completedRequest.fps : gPreviewFps;
                const double requestStartedAt = completedRequest.startedAt;
                bool previewMoving = gTimelinePlaying || gTimelineScrubbing || gPreviewNavigating;
                const int freshnessFps = (int)fmaxf(1.f, (float)requestFps);
                bool forward = gPreviewDisplayedAt < 0.f || gPlayhead >= gPreviewDisplayedAt;
                bool newerInDirection = gPreviewDisplayedAt < 0.f ||
                    (forward ? requestAt >= gPreviewDisplayedAt - .5f / freshnessFps
                             : requestAt <= gPreviewDisplayedAt + .5f / freshnessFps);
                bool movingFrameFresh = false;
                if (gTimelinePlaying) {
                    const int64_t wantedFrame = (int64_t)floor((double)gPlayhead * freshnessFps + 1e-4);
                    const int64_t completedFrame = (int64_t)llround((double)requestAt * freshnessFps);
                    const int64_t frameLag = wantedFrame - completedFrame;
                    /* Permit at most one frame of decode latency. The old 200ms
                       minimum let 5-6 stale frames replace the live preview at
                       24/30 fps, which looked like uneven frame holds. */
                    movingFrameFresh = frameLag >= 0 && frameLag <= 1 && newerInDirection;
                } else {
                    const float previewLag = 2.f / (float)freshnessFps;
                    movingFrameFresh = fabsf(requestAt - gPlayhead) <= previewLag && newerInDirection;
                }
                /* A completed frame must still belong to the current playback
                   cadence and direction before it is allowed onto the screen. */
                bool currentRequest = requestRes == gPreviewRes && requestFps == gPreviewFps &&
                    (previewMoving ? movingFrameFresh : (!gPreviewDirty &&
                     fabsf(requestAt - gPlayhead) <= (0.5f / (float)fmaxf(1, requestFps))));
                if (strstr(event, "\"ok\":true")) {
                    double renderedAt = -1.0, renderedHeight = 0.0, frameIdNumber = 0.0;
                    bool frameMatchesRequest =
                        PlutoJsonNumber(event, "at", &renderedAt) &&
                        PlutoJsonNumber(event, "height", &renderedHeight) &&
                        PlutoJsonNumber(event, "frameId", &frameIdNumber) &&
                        fabs(renderedAt - requestAt) <= (0.5 / (double)fmaxf(1, requestFps)) &&
                        (int)renderedHeight == requestRes;
                    if (currentRequest && frameMatchesRequest) {
                        double uploadedAt = renderedAt;
                        double uploadStartedAt = GetTime();
                        bool upload = PlutoUploadPreviewFrame((uint64_t)frameIdNumber, &uploadedAt);
                        if (!upload) {
                            snprintf(gBackendMessage, sizeof(gBackendMessage), "Could not upload preview frame");
                            /* A failed shared-texture handoff may have disabled WGL
                               interop. Request another frame so the backend can use
                               its asynchronous CPU-readback compatibility path. */
                            gPreviewDirty = true;
                        } else {
                            gPreviewDisplayedAt = (float)uploadedAt;
                            /* Clear a stale preview failure once the WGPU readback
                               path has recovered and a frame is visibly published. */
                            if (strncmp(gBackendMessage, "WGPU preview failed", 19) == 0 ||
                                strncmp(gBackendMessage, "Preview worker recovered from an internal panic", 47) == 0)
                                gBackendMessage[0] = 0;
                            gPerfSharedGl = strstr(event, "\"sharedGl\":true") != NULL;
                            /* F3 end-to-end latency must follow the frame actually
                               displayed, not whichever worker happened to finish last. */
                            gPreviewRequestAt = requestAt;
                            gPreviewRequestRes = requestRes;
                            gPreviewRequestStartedAt = requestStartedAt;
                            double now = GetTime();
                            {   /* Phase 1 stats: feed the F3 overlay on every displayed frame. */
                                double q = 0.0, su = 0.0, dc = 0.0, bk = 0.0;
                                PlutoJsonNumber(event, "queueMs", &q);
                                PlutoJsonNumber(event, "streamSetupMs", &su);
                                PlutoJsonNumber(event, "decodeWaitMs", &dc);
                                double rd = 0.0;
                                PlutoJsonNumber(event, "totalMs", &bk);
                                PlutoJsonNumber(event, "ringDepth", &rd);
                                PlutoJsonNumber(event, "hwDecode", &gPerfHwDecode);
                                PlutoJsonNumber(event, "path", &gPerfPath);
                                PlutoJsonNumber(event, "fallbackReason", &gPerfFallbackReason);
                                double xf = 0.0, cv = 0.0, cp = 0.0, rb = 0.0, pb = 0.0;
                                PlutoJsonNumber(event, "transferMs", &xf);
                                PlutoJsonNumber(event, "convertMs", &cv);
                                PlutoJsonNumber(event, "compositeMs", &cp);
                                PlutoJsonNumber(event, "readbackMs", &rb);
                                PlutoJsonNumber(event, "publishMs", &pb);
                                const double a = gPerfShownFrames ? 0.1 : 1.0;
                                gPerfTransferMs += (xf - gPerfTransferMs) * a;
                                gPerfConvertMs += (cv - gPerfConvertMs) * a;
                                gPerfCompositeMs += (cp - gPerfCompositeMs) * a;
                                gPerfReadbackMs += (rb - gPerfReadbackMs) * a;
                                gPerfPublishMs += (pb - gPerfPublishMs) * a;
                                gPerfQueueMs += (q - gPerfQueueMs) * a;
                                gPerfSetupMs += (su - gPerfSetupMs) * a;
                                gPerfDecodeMs += (dc - gPerfDecodeMs) * a;
                                gPerfBackendMs += (bk - gPerfBackendMs) * a;
                                gPerfRingDepth += (rd - gPerfRingDepth) * a;
                                gPerfUploadMs += ((now - uploadStartedAt) * 1000.0 - gPerfUploadMs) * a;
                                gPerfEndToEndMs += ((now - requestStartedAt) * 1000.0 - gPerfEndToEndMs) * a;
                                PerfNoteInterval(now);
                                gPerfLastShownAt = now;
                                gPerfShownFrames++; gPerfShownInWindow++;
                                if (now - gPerfFpsWindowAt >= 1.0) {
                                    gPerfDisplayFps = gPerfShownInWindow / (now - gPerfFpsWindowAt);
                                    gPerfShownInWindow = 0; gPerfFpsWindowAt = now;
                                }
                            }
                            if (previewMoving && now - gPreviewTelemetryAt >= 1.0) {
                                double queueMs = 0.0, setupMs = 0.0, decodeMs = 0.0, renderMs = 0.0;
                                PlutoJsonNumber(event, "queueMs", &queueMs);
                                PlutoJsonNumber(event, "streamSetupMs", &setupMs);
                                PlutoJsonNumber(event, "decodeWaitMs", &decodeMs);
                                PlutoJsonNumber(event, "totalMs", &renderMs);
                                char timing[384];
                                snprintf(timing, sizeof(timing),
                                    "[Stella preview] end-to-end=%.1fms queue=%.1fms setup=%.1fms decode=%.1fms (xfer=%.1f convert=%.1f) composite=%.1fms publish=%.1fms upload=%.1fms backend=%.1fms path=%s\n",
                                    (now - requestStartedAt) * 1000.0, queueMs, setupMs, decodeMs,
                                    gPerfTransferMs, gPerfConvertMs, gPerfCompositeMs, gPerfPublishMs,
                                    (now - uploadStartedAt) * 1000.0, renderMs,
                                    strstr(event, "\"sharedGl\":true") ? "WGPU-GL-ZERO-COPY" :
                                    (gPerfPath >= 1.5 ? "FFMPEG-FALLBACK" : "WGPU-readback"));
                                OutputDebugStringA(timing);
                                gPreviewTelemetryAt = now;
                            }
                        }
                        if (upload) {
                            /* Keep showing completed frames during playback/scrubbing even if
                               the playhead advanced slightly while FFmpeg rendered this one.
                               Reject older frames so the picture cannot visibly run backward. */
                            gPreviewDirty = previewMoving &&
                                fabsf(requestAt - gPlayhead) > (0.5f / (float)fmaxf(1, gPreviewFps));
                        }
                    } else {
                        if (strstr(event, "\"sharedGl\":true") && gBackend.discardGlPreview && frameIdNumber > 0.0)
                            PlutoDiscardGl((uint64_t)frameIdNumber);
                        gPerfDiscardedFrames++;
                        gPreviewDirty = true;
                    }
                } else if (strstr(event, "\"ok\":false")) {
                    if (currentRequest) {
                        PlutoJsonString(event, "error", gBackendMessage, sizeof(gBackendMessage));
                        gTimelinePlaying = false;
                        gPreviewDirty = false;
                    } else {
                        gPreviewDirty = true;
                    }
                }
            }
        } else if (strstr(event, "\"command\":\"export_progress\"")) {
            double requestId = 0.0, progress = 0.0;
            if (PlutoJsonNumber(event, "requestId", &requestId) &&
                PlutoJsonNumber(event, "progress", &progress) &&
                gExportRequestId && (uint64_t)requestId == gExportRequestId) {
                ExportProgressReport((float)progress);
                snprintf(gBackendMessage, sizeof(gBackendMessage), "Exporting %d%%",
                         (int)(gExportProgress * 100.f));
            }
        } else if (strstr(event, "\"command\":\"export_project\"")) {
            double requestId = 0.0;
            const bool current = PlutoJsonNumber(event, "requestId", &requestId) &&
                                 gExportRequestId && (uint64_t)requestId == gExportRequestId;
            const bool ok = strstr(event, "\"ok\":true") != NULL;
            if (ok) {
                char path[1024] = {0};
                if (PlutoJsonString(event, "outputPath", path, sizeof(path))) snprintf(gBackendMessage, sizeof(gBackendMessage), "Export complete: %.180s", path);
            } else PlutoJsonString(event, "error", gBackendMessage, sizeof(gBackendMessage));
            if (current && !ok && strstr(gBackendMessage, "cancelled")) {
                ExportSetState(EXPORT_IDLE);
                gExportError[0] = 0; gExportProgress = 0.f; gExportRing = 0.f;
                gBackendMessage[0] = 0;
                gExportRequestId = 0;
            } else if (current) {
                ExportProgressFinish(ok, gBackendMessage);
                gExportRequestId = 0;
            }
        } else if (strstr(event, "\"ok\":true")) {
            char path[1024], name[260], kind[16]; double duration = 0.0;
            if (strstr(event, "\"command\":\"inspect_media\"")) {
                double doneId = 0.0;     /* the real asset replaces its ghost tile this same frame */
                if (PlutoJsonNumber(event, "requestId", &doneId)) PlutoImportJobRemoveAt(PlutoImportJobFind((uint64_t)doneId));
            }
            if (PlutoJsonString(event, "path", path, sizeof(path)) &&
                PlutoJsonString(event, "name", name, sizeof(name)) &&
                PlutoJsonString(event, "kind", kind, sizeof(kind)) &&
                PlutoJsonNumber(event, "duration", &duration) && gImportedCount < MAX_IMPORTED_MEDIA) {
                int importedIndex = gImportedCount++;
                ImportedMedia *asset = &gImported[importedIndex];
                /* Restored media returns to its saved folder; ordinary imports
                   still land in the folder currently open in the Library. */
                int recoveredFolder = PlutoRecoveryMediaFolderForPath(path);
                gMediaBinAssignment[importedIndex] = recoveredFolder != -2 ? recoveredFolder : gMediaActiveBin;
                strncpy(asset->path, path, sizeof(asset->path) - 1);
                strncpy(asset->name, name, sizeof(asset->name) - 1);
                strncpy(asset->kind, kind, sizeof(asset->kind) - 1);
                asset->duration = (float)duration;
                asset->hasAudio = strstr(event, "\"hasAudio\":true") != NULL;
                PlutoJsonString(event, "audioPlaybackPath", asset->audioPath, sizeof(asset->audioPath));
                {
                    char peaksPath[1024]; double peaksPerSec = 100.0;
                    PlutoFreeWavePeaks(&asset->peaks);
                    PlutoJsonNumber(event, "peaksPerSec", &peaksPerSec);
                    if (PlutoJsonString(event, "peaksPath", peaksPath, sizeof(peaksPath)))
                        PlutoLoadWavePeaks(&asset->peaks, peaksPath, (float)peaksPerSec);
                }
                if (PlutoJsonString(event, "waveformPath", asset->waveformPath, sizeof(asset->waveformPath))) {
                    asset->waveform = LoadTexture(asset->waveformPath);
                    if (asset->waveform.id) SetTextureFilter(asset->waveform, TEXTURE_FILTER_BILINEAR);
                }
                if (PlutoJsonString(event, "thumbnailPath", asset->thumbnailPath, sizeof(asset->thumbnailPath))) {
                    asset->thumbnail = LoadTexture(asset->thumbnailPath);
                    if (asset->thumbnail.id) SetTextureFilter(asset->thumbnail, TEXTURE_FILTER_BILINEAR);
                }
#ifdef _WIN32
                bool relinkAttempted = gPendingRelinkClipId[0] != 0;
                if (relinkAttempted) {
                    int clipIndex = -1;
                    for (int c = 0; c < gTimelineClipCount; c++)
                        if (strcmp(gTimelineClips[c].id, gPendingRelinkClipId) == 0) { clipIndex = c; break; }
                    bool audioCompatible = clipIndex >= 0 && gTimelineClips[clipIndex].track >= TIMELINE_MAX_VIDEO_TRACKS
                        ? strcmp(asset->kind, "audio") == 0
                        : clipIndex >= 0 && strcmp(asset->kind, "audio") != 0;
                    if (!audioCompatible) {
                        strcpy(gBackendMessage, clipIndex < 0 ? "The timeline clip no longer exists" :
                               "Selected file type does not match this timeline clip");
                    } else if (PlutoTimelineRelinkClip(clipIndex, gImportedCount - 1)) {
                        snprintf(gBackendMessage, sizeof(gBackendMessage), "Relinked media: %.180s", asset->name);
                    } else if (!gBackendMessage[0]) {
                        strcpy(gBackendMessage, "Could not relink the selected media");
                    }
                    gPendingRelinkClipId[0] = 0;
                }
                if (!relinkAttempted) gBackendMessage[0] = 0;
#else
                gBackendMessage[0] = 0;
#endif
                if (gRecoveryImportsActive) PlutoTimelineCall("{\"command\":\"timeline_get\"}");
            }
        } else {
            PlutoJsonString(event, "error", gBackendMessage, sizeof(gBackendMessage));
            if (strstr(event, "\"command\":\"inspect_media\"")) {
                double failedId = 0.0;
                int j = PlutoJsonNumber(event, "requestId", &failedId) ? PlutoImportJobFind((uint64_t)failedId) : -1;
                if (j >= 0) {
                    gImportJobs[j].failed = true; gImportJobs[j].failedAt = GetTime();
                    snprintf(gImportJobs[j].stage, sizeof(gImportJobs[j].stage), "Failed");
                }
            }
#ifdef _WIN32
            if (strstr(event, "\"command\":\"inspect_media\"")) gPendingRelinkClipId[0] = 0;
#endif
        }
        gBackend.release(event);
    }
}

static void PlutoUnloadMedia(void) {
    for (int i = 0; i < gImportedCount; i++)
    {
        PlutoFreeWavePeaks(&gImported[i].peaks);
        if (gImported[i].waveform.id) UnloadTexture(gImported[i].waveform);
        if (gImported[i].thumbnail.id) UnloadTexture(gImported[i].thumbnail);
    }
#ifdef _WIN32
    if (gPreviewFrameGlSlot) {
        PlutoQueueSharedPreviewRelease(gPreviewFrameGlSlot);
        gPreviewFrameGlSlot = 0;
        PlutoAfterDraw();
        gPreviewFrame = (Texture2D){0};
    } else if (gPreviewFrame.id) UnloadTexture(gPreviewFrame);
#else
    if (gPreviewFrame.id) UnloadTexture(gPreviewFrame);
#endif
    free(gPreviewPixels);
    gPreviewPixels = NULL;
    gPreviewPixelCapacity = 0;
    memset(gPreviewRequests, 0, sizeof(gPreviewRequests));
    gPreviewInFlightCount = 0;
    PlutoRefreshPreviewRequestMirrors();
}

static uint64_t PlutoRequestPreview(void) {
    if (!gBackend.submit || gPreviewInFlightCount >= STELLA_PREVIEW_REQUESTS) return 0;
    int requestSlot = -1;
    for (int i = 0; i < STELLA_PREVIEW_REQUESTS; i++)
        if (!gPreviewRequests[i].id) { requestSlot = i; break; }
    if (requestSlot < 0) return 0;
    char request[192];
    const int requestFps = (int)fmaxf(1.f, (float)gPreviewFps);
    float requestAt = gPlayhead;
    int64_t requestFrame = -1;
    if (gTimelinePlaying) {
        /* The backend quantizes by the selected preview rate too. Send the
           exact frame boundary so 24/30 fps cadence cannot wobble with UI dt. */
        requestFrame = (int64_t)floor((double)gPlayhead * requestFps + 1e-4);
        requestAt = (float)((double)requestFrame / (double)requestFps);
    }
    /* "playing" enables decode-ahead; "stepping" (arrow keys) makes the backend cache the
       frames before a seek target so repeated reverse steps do not each re-seek (Yoru). */
    snprintf(request, sizeof(request),
             "{\"command\":\"preview_frame\",\"at\":%.6f,\"height\":%d,\"fps\":%d,\"playing\":%s,\"stepping\":%s}",
             requestAt, gPreviewRes, requestFps,
             gTimelinePlaying ? "true" : "false", gPreviewNavigating ? "true" : "false");
    uint64_t taskId = gBackend.submit(request);
    if (taskId) {
        StellaPreviewRequest *slot = &gPreviewRequests[requestSlot];
        memset(slot, 0, sizeof(*slot));
        slot->id = taskId;
        slot->at = requestAt;
        slot->resolution = gPreviewRes;
        slot->fps = requestFps;
        slot->startedAt = GetTime();
        snprintf(slot->textPath, sizeof(slot->textPath), "%s", gTextOutputPath);
        gPreviewInFlightCount++;
        if (requestFrame >= 0) gPreviewLastSubmittedFrame = requestFrame;
        gPreviewRequestAt = requestAt;
        gPreviewRequestRes = gPreviewRes;
        gPreviewRequestStartedAt = slot->startedAt;
        PlutoRefreshPreviewRequestMirrors();
    }
    return taskId;
}

static void PlutoRequestExport(void) {
    if (!gBackend.submit) { strcpy(gBackendMessage, "Rust backend DLL is unavailable"); return; }
    gSubtitleTranscribePopupOpen = false;
    gExportPanelOpen = true;
    gMouseBlocked = true;   /* the opening click must not also hit whatever is drawn later this frame */
    gExportPanelOpenedAt = GetTime();
}

static bool PlutoSubmitExport(int width, int height, int fps, int quality, bool includeAudio,
                              const char *folder, const char *baseName,
                              const char *format, double atSeconds, bool transparent, bool keepMetadata) {
    if (!gBackend.submit) {
        strcpy(gBackendMessage, "Rust backend DLL is unavailable");
        return false;
    }
    gBackendMessage[0] = 0;

    wchar_t folderWide[2048] = {0};
    wchar_t nameWide[256] = L"Untitled Project";
    wchar_t path[32768] = {0};
    wchar_t extWide[16] = L"mp4";
    char formatSafe[16] = "mp4";
    if (format && format[0]) {
        size_t n = 0;
        for (; format[n] && n < sizeof(formatSafe) - 1; ++n) {
            char c = format[n];
            formatSafe[n] = (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
            if (!((formatSafe[n] >= 'a' && formatSafe[n] <= 'z') || (formatSafe[n] >= '0' && formatSafe[n] <= '9')))
                formatSafe[n] = 'x';
            extWide[n] = (wchar_t)formatSafe[n];
        }
        formatSafe[n] = 0; extWide[n] = 0;
    }

    if (folder && folder[0]) {
        int converted = MultiByteToWideChar(CP_UTF8, 0, folder, -1,
                                             folderWide, (int)(sizeof(folderWide) / sizeof(folderWide[0])));
        if (converted <= 0) {
            strcpy(gBackendMessage, "Export folder path is invalid or too long");
            return false;
        }
    } else {
        wchar_t profile[2048] = {0};
        DWORD count = GetEnvironmentVariableW(L"USERPROFILE", profile,
                                               (DWORD)(sizeof(profile) / sizeof(profile[0])));
        if (count == 0 || count >= sizeof(profile) / sizeof(profile[0])) {
            strcpy(gBackendMessage, "Could not locate the default Stella export folder");
            return false;
        }
        wchar_t videosWide[2048] = {0};
        swprintf(videosWide, sizeof(videosWide) / sizeof(videosWide[0]),
                 L"%ls\\Videos", profile);
        if (!CreateDirectoryW(videosWide, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
            strcpy(gBackendMessage, "Could not create the default Videos folder");
            return false;
        }
        swprintf(folderWide, sizeof(folderWide) / sizeof(folderWide[0]),
                 L"%ls\\Videos\\Stella Exports", profile);
    }

    if (baseName && baseName[0]) {
        int converted = MultiByteToWideChar(CP_UTF8, 0, baseName, -1,
                                             nameWide, (int)(sizeof(nameWide) / sizeof(nameWide[0])));
        if (converted <= 0) {
            strcpy(gBackendMessage, "Export filename is invalid or too long");
            return false;
        }
    }

    /* Keep the filename inside the chosen folder and avoid Windows-invalid names. */
    for (wchar_t *ch = nameWide; *ch; ++ch) {
        if (wcschr(L"\\/:*?\"<>|", *ch) || *ch < 32) *ch = L'_';
    }
    size_t nameLength = wcslen(nameWide);
    while (nameLength > 0 && (nameWide[nameLength - 1] == L'.' || nameWide[nameLength - 1] == L' '))
        nameWide[--nameLength] = 0;
    if (!nameWide[0]) wcscpy(nameWide, L"Untitled Project");

    if (!CreateDirectoryW(folderWide, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
        snprintf(gBackendMessage, sizeof(gBackendMessage), "Could not create export folder");
        return false;
    }
    DWORD folderAttributes = GetFileAttributesW(folderWide);
    if (folderAttributes == INVALID_FILE_ATTRIBUTES || !(folderAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
        strcpy(gBackendMessage, "Export destination is not a folder");
        return false;
    }

    /* Never pop a Save dialog. Automatically choose the first unused filename
       so a new export cannot silently overwrite an earlier render. */
    bool pathReady = false;
    for (unsigned int suffix = 1; suffix < 10000; ++suffix) {
        int written = suffix == 1
            ? swprintf(path, sizeof(path) / sizeof(path[0]), L"%ls\\%ls.%ls", folderWide, nameWide, extWide)
            : swprintf(path, sizeof(path) / sizeof(path[0]), L"%ls\\%ls (%u).%ls", folderWide, nameWide, suffix, extWide);
        if (written < 0 || (size_t)written >= sizeof(path) / sizeof(path[0])) {
            strcpy(gBackendMessage, "Export path is too long");
            return false;
        }
        if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES) {
            pathReady = true;
            break;
        }
    }
    if (!pathReady) {
        strcpy(gBackendMessage, "Could not find an unused export filename");
        return false;
    }

    int bytes = WideCharToMultiByte(CP_UTF8, 0, path, -1, NULL, 0, NULL, NULL);
    if (bytes <= 1) {
        strcpy(gBackendMessage, "Could not encode the export path");
        return false;
    }
    char *utf8 = (char *)malloc((size_t)bytes);
    size_t escapedCapacity = (size_t)bytes * 6u + 1u;
    char *escaped = (char *)malloc(escapedCapacity);
    size_t requestCapacity = escapedCapacity + 512u;
    char *request = (char *)malloc(requestCapacity);
    if (!utf8 || !escaped || !request) {
        free(utf8);
        free(escaped);
        free(request);
        strcpy(gBackendMessage, "Not enough memory to prepare the export request");
        return false;
    }
    if (!WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8, bytes, NULL, NULL)) {
        free(utf8);
        free(escaped);
        free(request);
        strcpy(gBackendMessage, "Could not encode the export path");
        return false;
    }
    PlutoJsonEscape(utf8, escaped, escapedCapacity);
    int written = snprintf(request, requestCapacity,
        "{\"command\":\"export_project\",\"path\":\"%s\",\"width\":%d,\"height\":%d,\"fps\":%d,\"quality\":%d,\"includeAudio\":%s,\"format\":\"%s\",\"at\":%.6f,\"transparent\":%s,\"metadata\":%s}",
        escaped, width, height, fps, quality, includeAudio ? "true" : "false",
        formatSafe, atSeconds, transparent ? "true" : "false", keepMetadata ? "true" : "false");
    uint64_t task = written > 0 && (size_t)written < requestCapacity ? gBackend.submit(request) : 0;
    gExportRequestId = task;
    if (task) snprintf(gBackendMessage, sizeof(gBackendMessage), "Export queued: %.180s", utf8);
    else strcpy(gBackendMessage, "Could not queue export");
    free(utf8);
    free(escaped);
    free(request);
    return task != 0;
}

static bool PlutoTimelineSetPropertyJsonMode(const char *path, const char *valueJson, bool live) {
    if (gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return false;
    /* Text fields send the current value for each typed character. Keep those
       writes on the live path so full timeline hydration waits until commit. */
    live = live || gTimelinePropertyEditOpen || gEditValueId != 0;
    if (live) gTimelinePropertyEditOpen = true;
    char id[128], escapedPath[128], request[896];
    PlutoJsonEscape(gTimelineClips[gTimelineSelected].id, id, sizeof(id));
    PlutoJsonEscape(path, escapedPath, sizeof(escapedPath));
    snprintf(request, sizeof(request),
        "{\"command\":\"timeline_set_clip_property\",\"id\":\"%s\",\"path\":\"%s\",\"value\":%s,\"at\":%.6f,\"live\":%s}",
        id, escapedPath, valueJson, gPlayhead, live ? "true" : "false");
    /* Speed changes clip length, so the full timeline must resync even while dragging. */
    bool speedEdit = strcmp(path, "props.transform.speed") == 0;
    bool ok = (live && !speedEdit) ? PlutoTimelineCallFast(request) : PlutoTimelineCall(request);
    if (ok) { gPreviewDirty = true; TimelineCurveGraphRangeInvalidate(); }
    return ok;
}

static bool PlutoTimelineSetPropertyJson(const char *path, const char *valueJson) {
    return PlutoTimelineSetPropertyJsonMode(path, valueJson, false);
}

static bool PlutoTimelineSetPropertyLive(const char *path, double value) {
    char number[48]; snprintf(number, sizeof(number), "%.6f", value);
    return PlutoTimelineSetPropertyJsonMode(path, number, true);
}

static bool PlutoTimelineSetPropertiesAtJsonMode(const char *propertiesJson, double at, bool live) {
    if (!propertiesJson || propertiesJson[0] != '[' || gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return false;
    live = live || gTimelinePropertyEditOpen || gEditValueId != 0;
    if (live) gTimelinePropertyEditOpen = true;
    char id[128], request[8448];
    PlutoJsonEscape(gTimelineClips[gTimelineSelected].id, id, sizeof(id));
    int n = snprintf(request, sizeof(request),
        "{\"command\":\"timeline_set_clip_properties\",\"id\":\"%s\",\"properties\":%s,\"at\":%.6f,\"live\":%s}",
        id, propertiesJson, at, live ? "true" : "false");
    if (n <= 0 || (size_t)n >= sizeof(request)) return false;
    bool ok = live ? PlutoTimelineCallFast(request) : PlutoTimelineCall(request);
    if (ok) {
        gPreviewDirty = true;
        if (gCurveDragValueField < 0) TimelineCurveGraphRangeInvalidate();
    }
    return ok;
}

static bool PlutoTimelineSetPropertiesJsonMode(const char *propertiesJson, bool live) {
    return PlutoTimelineSetPropertiesAtJsonMode(propertiesJson, gPlayhead, live);
}

static bool PlutoTimelineSetPropertiesJson(const char *propertiesJson) {
    return PlutoTimelineSetPropertiesJsonMode(propertiesJson, false);
}

static bool PlutoTimelineSetPropertiesLiveJson(const char *propertiesJson) {
    return PlutoTimelineSetPropertiesJsonMode(propertiesJson, true);
}

static void PlutoTimelineEndPropertyEdit(void) {
    if (!gTimelinePropertyEditOpen) return;
    /* A live title update has already requested the latest WGPU frame. Do not
       add the generic one-second settle delay when its undo group is committed. */
    const bool finishingTextEdit = gTextAutoUpdateCommitAt > 0.0;
    gTimelinePropertyEditOpen = false;
    gTextAutoUpdateCommitAt = 0.0;
    /* Commit one undo snapshot and refresh the local keyframe/inspector cache once. */
    gPreviewDirty = true;
    gPreviewDebounce = finishingTextEdit ? 0.f : 1.f;
    PlutoTimelineCall("{\"command\":\"timeline_end_property_edit\"}");
}

static bool PlutoTimelineMoveKeyframe(int index, float from, float to, bool live) {
    if (index < 0 || index >= gTimelineClipCount) return false;
    if (live) gTimelinePropertyEditOpen = true;
    char id[128], request[512];
    PlutoJsonEscape(gTimelineClips[index].id, id, sizeof(id));
    snprintf(request, sizeof(request),
        "{\"command\":\"timeline_move_keyframe\",\"id\":\"%s\",\"from\":%.6f,\"to\":%.6f,\"live\":%s}",
        id, from, to, live ? "true" : "false");
    bool okay = live ? PlutoTimelineCallFast(request) : PlutoTimelineCall(request);
    if (okay) {
        /* Keep the local timeline diamonds in sync without reparsing the full timeline. */
        if (live && fabsf(to - from) > 0.0005f) {
            TimelineClipUi *clip = &gTimelineClips[index];
            for (int k = 0; k < clip->keyframeCount; k++) {
                if (fabsf(clip->keyframes[k].time - from) <= 0.00005f) {
                    clip->keyframes[k].time = to;
                    break;
                }
            }
            for (int a = 1; a < clip->keyframeCount; a++) {
                TimelineKeyframeUi value = clip->keyframes[a]; int b = a;
                while (b > 0 && clip->keyframes[b - 1].time > value.time) {
                    clip->keyframes[b] = clip->keyframes[b - 1]; b--;
                }
                clip->keyframes[b] = value;
            }
        }
        gPreviewDirty = true;
    }
    return okay;
}

static bool PlutoTimelineSetKeyframeCurve(float at, const float curve[4], bool live) {
    if (!curve || gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return false;
    char id[128], request[512];
    PlutoJsonEscape(gTimelineClips[gTimelineSelected].id, id, sizeof(id));
    snprintf(request, sizeof(request),
        "{\"command\":\"timeline_set_keyframe_curve\",\"id\":\"%s\",\"at\":%.6f,\"curve\":[%.5f,%.5f,%.5f,%.5f],\"live\":%s}",
        id, at, curve[0], curve[1], curve[2], curve[3], live ? "true" : "false");
    if (live) gTimelinePropertyEditOpen = true;
    bool okay = live ? PlutoTimelineCallFast(request) : PlutoTimelineCall(request);
    if (okay) gPreviewDirty = true;
    return okay;
}

static bool PlutoTimelineSetProperty(const char *path, double value) {
    char number[48]; snprintf(number, sizeof(number), "%.6f", value);
    return PlutoTimelineSetPropertyJson(path, number);
}

static bool PlutoTimelineSetBoolProperty(const char *path, bool value) {
    return PlutoTimelineSetPropertyJson(path, value ? "true" : "false");
}

static bool PlutoTimelineSetStringProperty(const char *path, const char *value) {
    char escaped[384], jsonValue[400];
    PlutoJsonEscape(value, escaped, sizeof(escaped));
    snprintf(jsonValue, sizeof(jsonValue), "\"%s\"", escaped);
    return PlutoTimelineSetPropertyJson(path, jsonValue);
}

static void PlutoRequestMediaImport(void) {
    if (!gBackend.submit) { strcpy(gBackendMessage, "Rust backend DLL is unavailable"); return; }
    OPENFILENAMEW dialog = {0};
    wchar_t path[32768] = {0};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = GetWindowHandle();
    dialog.lpstrFile = path;
    dialog.nMaxFile = (DWORD)(sizeof(path) / sizeof(path[0]));
    dialog.lpstrFilter = L"Media files\0*.mp4;*.mov;*.mkv;*.avi;*.webm;*.m4v;*.mp3;*.wav;*.m4a;*.aac;*.flac;*.ogg;*.png;*.jpg;*.jpeg;*.webp;*.gif\0All files\0*.*\0\0";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) return;
    int bytes = WideCharToMultiByte(CP_UTF8, 0, path, -1, NULL, 0, NULL, NULL);
    if (bytes <= 1) return;
    char *utf8 = (char *)malloc((size_t)bytes);
    if (!utf8) return;
    WideCharToMultiByte(CP_UTF8, 0, path, -1, utf8, bytes, NULL, NULL);
    size_t cap = (size_t)bytes * 6 + 64;
    char *request = (char *)malloc(cap);
    if (request) {
        size_t n = (size_t)snprintf(request, cap, "{\"command\":\"inspect_media\",\"path\":\"");
        for (const unsigned char *p = (const unsigned char *)utf8; *p && n + 8 < cap; p++) {
            if (*p == '\\' || *p == '"') request[n++] = '\\';
            request[n++] = (char)*p;
        }
        n += (size_t)snprintf(request + n, cap - n, "\"}");
        if (PlutoImportJobBusyWithPath(utf8)) {
            strcpy(gBackendMessage, "That file is already importing");
        } else {
            uint64_t jobId = gBackend.submit(request);
            if (!jobId) strcpy(gBackendMessage, "Could not queue media inspection");
            else PlutoImportJobAdd(jobId, utf8);   /* ghost tile appears instantly */
        }
        free(request);
    }
    free(utf8);
}

static bool PlutoWidePathToUtf8(const wchar_t *widePath, char *out, size_t capacity) {
    if (!widePath || !*widePath || !out || capacity == 0) return false;
    int bytes = WideCharToMultiByte(CP_UTF8, 0, widePath, -1, NULL, 0, NULL, NULL);
    if (bytes <= 1 || (size_t)bytes > capacity) return false;
    return WideCharToMultiByte(CP_UTF8, 0, widePath, -1, out, bytes, NULL, NULL) > 0;
}

static bool PlutoPickPath(const wchar_t *filter, wchar_t *path, DWORD pathChars, const wchar_t *title) {
    OPENFILENAMEW dialog = {0};
    path[0] = 0;
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = GetWindowHandle();
    dialog.lpstrTitle = title;
    dialog.lpstrFile = path;
    dialog.nMaxFile = pathChars;
    dialog.lpstrFilter = filter;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER;
    return GetOpenFileNameW(&dialog) != 0;
}

static bool PlutoRequestRelinkClipFile(int clipIndex) {
    if (!gBackend.submit || clipIndex < 0 || clipIndex >= gTimelineClipCount || gTimelineClips[clipIndex].isSubtitle) return false;
    wchar_t selected[32768] = {0};
    if (!PlutoPickPath(L"Media files\0*.mp4;*.mov;*.mkv;*.avi;*.webm;*.m4v;*.mp3;*.wav;*.m4a;*.aac;*.flac;*.ogg;*.png;*.jpg;*.jpeg;*.webp;*.gif\0All files\0*.*\0\0",
                       selected, (DWORD)(sizeof(selected) / sizeof(selected[0])), L"Relink timeline media")) return false;
    char path[1024], escaped[6144];
    if (!PlutoWidePathToUtf8(selected, path, sizeof(path))) return false;
    PlutoJsonEscape(path, escaped, sizeof(escaped));
    char request[8192];
    snprintf(request, sizeof(request), "{\"command\":\"inspect_media\",\"path\":\"%s\"}", escaped);
    snprintf(gPendingRelinkClipId, sizeof(gPendingRelinkClipId), "%s", gTimelineClips[clipIndex].id);
    if (!gBackend.submit(request)) {
        gPendingRelinkClipId[0] = 0;
        strcpy(gBackendMessage, "Could not queue media inspection");
        return false;
    }
    strcpy(gBackendMessage, "Checking replacement media…");
    return true;
}

/* ------------------------------------------------------------------------- */
/* Crash-safe project autosave and recovery                                  */
/* ------------------------------------------------------------------------- */
/* The inspector's effect-slider state is declared later in right_panel.h.
   Keep autosave independent of those declarations while preserving the
   rule that a live effect drag must not be interrupted by an autosave. */
static bool PlutoRightPanelEffectsDragging(void);

#define STELLA_AUTOSAVE_INTERVAL_SECONDS 15.0
#define STELLA_RECOVERY_MAX_BYTES (128u * 1024u * 1024u)
static wchar_t gStellaAutosavePath[32768];
static wchar_t gStellaAutosaveTempPath[32768];
static bool gStellaAutosavePathsReady;
static uint64_t gStellaAutosaveLastHash;
static double gStellaAutosaveLastAttempt;

static uint64_t PlutoAutosaveHash(const char *data, size_t length) {
    uint64_t hash = 14695981039346656037ull;
    /* Ignore the informational timestamp: identical project state should not
       trigger another full disk write just because 15 seconds elapsed. */
    size_t skipBegin = length, skipEnd = length;
    const char *stamp = strstr(data, "\"savedAt\":\"");
    if (stamp && stamp < data + length) {
        const char *value = stamp + strlen("\"savedAt\":\"");
        const char *closing = (const char *)memchr(value, '"', (size_t)((data + length) - value));
        if (closing) { skipBegin = (size_t)(stamp - data); skipEnd = (size_t)(closing - data) + 1u; }
    }
    for (size_t i = 0; i < length; i++) {
        if (i >= skipBegin && i < skipEnd) continue;
        hash ^= (unsigned char)data[i]; hash *= 1099511628211ull;
    }
    return hash;
}

static bool PlutoAutosaveResolvePaths(void) {
    if (gStellaAutosavePathsReady) return true;
    wchar_t localAppData[32768] = {0};
    DWORD chars = GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData,
                                           (DWORD)(sizeof(localAppData) / sizeof(localAppData[0])));
    if (!chars || chars >= sizeof(localAppData) / sizeof(localAppData[0])) return false;
    wchar_t stellaDir[32768] = {0}, recoveryDir[32768] = {0};
    if (swprintf(stellaDir, sizeof(stellaDir) / sizeof(stellaDir[0]), L"%ls\\Stella", localAppData) < 0 ||
        swprintf(recoveryDir, sizeof(recoveryDir) / sizeof(recoveryDir[0]), L"%ls\\Recovery", stellaDir) < 0 ||
        swprintf(gStellaAutosavePath, sizeof(gStellaAutosavePath) / sizeof(gStellaAutosavePath[0]),
                 L"%ls\\autosave.json", recoveryDir) < 0 ||
        swprintf(gStellaAutosaveTempPath, sizeof(gStellaAutosaveTempPath) / sizeof(gStellaAutosaveTempPath[0]),
                 L"%ls\\autosave.json.tmp", recoveryDir) < 0) return false;
    if (!CreateDirectoryW(stellaDir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    if (!CreateDirectoryW(recoveryDir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
    gStellaAutosavePathsReady = true;
    return true;
}

static bool PlutoAutosaveWriteAtomic(const char *data, size_t length) {
    if (!PlutoAutosaveResolvePaths()) return false;
    HANDLE file = CreateFileW(gStellaAutosaveTempPath, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return false;
    size_t offset = 0;
    bool okay = true;
    while (offset < length) {
        DWORD chunk = (DWORD)((length - offset) > 0x7ffff000u ? 0x7ffff000u : (length - offset));
        DWORD written = 0;
        if (!WriteFile(file, data + offset, chunk, &written, NULL) || written != chunk) { okay = false; break; }
        offset += written;
    }
    if (okay && !FlushFileBuffers(file)) okay = false;
    CloseHandle(file);
    if (!okay) { DeleteFileW(gStellaAutosaveTempPath); return false; }
    if (!MoveFileExW(gStellaAutosaveTempPath, gStellaAutosavePath,
                     MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(gStellaAutosaveTempPath);
        return false;
    }
    return true;
}

static bool PlutoAutosaveRead(char **outData, size_t *outLength) {
    *outData = NULL; *outLength = 0;
    if (!PlutoAutosaveResolvePaths()) return false;
    HANDLE file = CreateFileW(gStellaAutosavePath, GENERIC_READ, FILE_SHARE_READ, NULL,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 ||
        (unsigned long long)size.QuadPart > STELLA_RECOVERY_MAX_BYTES) {
        CloseHandle(file); return false;
    }
    size_t length = (size_t)size.QuadPart;
    char *data = (char *)malloc(length + 1);
    if (!data) { CloseHandle(file); return false; }
    size_t offset = 0; bool okay = true;
    while (offset < length) {
        DWORD chunk = (DWORD)((length - offset) > 0x7ffff000u ? 0x7ffff000u : (length - offset));
        DWORD readBytes = 0;
        if (!ReadFile(file, data + offset, chunk, &readBytes, NULL) || readBytes == 0) { okay = false; break; }
        offset += readBytes;
    }
    CloseHandle(file);
    if (!okay) { free(data); return false; }
    data[length] = 0;
    *outData = data; *outLength = length;
    return true;
}

static bool PlutoAutosaveAppend(char *buffer, size_t capacity, size_t *used, const char *format, ...) {
    if (*used >= capacity) return false;
    va_list args; va_start(args, format);
    int count = vsnprintf(buffer + *used, capacity - *used, format, args);
    va_end(args);
    if (count < 0 || (size_t)count >= capacity - *used) return false;
    *used += (size_t)count;
    return true;
}

static bool PlutoAutosaveBuild(char **outData, size_t *outLength) {
    *outData = NULL; *outLength = 0;
    if (!gBackend.request || !gBackend.release) return false;
    char *response = gBackend.request("{\"command\":\"timeline_get\"}");
    if (!response) return false;
    const char *responseEnd = response + strlen(response);
    const char *timelineBegin = NULL, *timelineEnd = NULL;
    bool gotTimeline = strstr(response, "\"ok\":true") &&
        PlutoJsonMemberRange(response, responseEnd, "result", &timelineBegin, &timelineEnd);
    if (!gotTimeline) { gBackend.release(response); return false; }

    const size_t mediaCapacity = (size_t)MAX_IMPORTED_MEDIA * 2u * (sizeof(gImported[0].path) * 6u + 160u) + 8u;
    const size_t folderCapacity = (size_t)MAX_MEDIA_BINS * 512u + 8u;
    char *mediaJson = (char *)calloc(1, mediaCapacity);
    char *folderJson = (char *)calloc(1, folderCapacity);
    if (!mediaJson || !folderJson) { free(mediaJson); free(folderJson); gBackend.release(response); return false; }
    size_t mediaUsed = 0, folderUsed = 0;
    bool okay = PlutoAutosaveAppend(mediaJson, mediaCapacity, &mediaUsed, "[");
    int writtenMedia = 0;
    for (int i = 0; okay && i < gImportedCount; i++) {
        char escaped[sizeof(gImported[i].path) * 6u + 1u];
        PlutoJsonEscape(gImported[i].path, escaped, sizeof(escaped));
        okay = PlutoAutosaveAppend(mediaJson, mediaCapacity, &mediaUsed,
            "%s{\"path\":\"%s\",\"folder\":%d}", writtenMedia ? "," : "", escaped, gMediaBinAssignment[i]);
        writtenMedia++;
    }
    /* Keep temporarily unavailable or failed-to-import paths in recovery data.
       A user can reconnect the drive and reimport them after the session opens. */
    for (int i = 0; okay && i < gRecoveryMediaCount; i++) {
        if (gRecoveryMediaConsumed[i]) continue;
        bool alreadyImported = false;
        for (int j = 0; j < gImportedCount; j++)
            if (strcmp(gImported[j].path, gRecoveryMediaPaths[i]) == 0) { alreadyImported = true; break; }
        if (alreadyImported || !gRecoveryMediaPaths[i][0]) continue;
        char escaped[sizeof(gRecoveryMediaPaths[i]) * 6u + 1u];
        PlutoJsonEscape(gRecoveryMediaPaths[i], escaped, sizeof(escaped));
        okay = PlutoAutosaveAppend(mediaJson, mediaCapacity, &mediaUsed,
            "%s{\"path\":\"%s\",\"folder\":%d}", writtenMedia ? "," : "", escaped, gRecoveryMediaFolders[i]);
        writtenMedia++;
    }
    if (okay) okay = PlutoAutosaveAppend(mediaJson, mediaCapacity, &mediaUsed, "]");
    if (okay) okay = PlutoAutosaveAppend(folderJson, folderCapacity, &folderUsed, "[");
    for (int i = 0; okay && i < gMediaBinCount; i++) {
        char escaped[sizeof(gMediaBins[i].name) * 6u + 1u];
        PlutoJsonEscape(gMediaBins[i].name, escaped, sizeof(escaped));
        Color accent = gMediaBins[i].accent;
        okay = PlutoAutosaveAppend(folderJson, folderCapacity, &folderUsed,
            "%s{\"name\":\"%s\",\"parent\":%d,\"accent\":[%u,%u,%u,%u]}",
            i ? "," : "", escaped, gMediaBins[i].parent,
            (unsigned)accent.r, (unsigned)accent.g, (unsigned)accent.b, (unsigned)accent.a);
    }
    if (okay) okay = PlutoAutosaveAppend(folderJson, folderCapacity, &folderUsed, "]");

    size_t timelineLength = (size_t)(timelineEnd - timelineBegin);
    size_t capacity = timelineLength + mediaUsed + folderUsed + 4096u;
    char *json = okay ? (char *)calloc(1, capacity) : NULL;
    if (!json) okay = false;
    size_t used = 0;
    SYSTEMTIME now; GetLocalTime(&now);
    if (okay) okay = PlutoAutosaveAppend(json, capacity, &used,
        "{\"format\":\"StellaRecovery\",\"version\":1,\"savedAt\":\"%04u-%02u-%02uT%02u:%02u:%02u\","
        "\"playhead\":%.6f,\"previewResolution\":%d,\"previewFps\":%d,\"activeFolder\":%d,"
        "\"timeline\":%.*s,\"folders\":%s,\"media\":%s}",
        now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute, now.wSecond,
        (double)gPlayhead, gPreviewRes, gPreviewFps, gMediaActiveBin,
        (int)timelineLength, timelineBegin, folderJson, mediaJson);
    free(mediaJson); free(folderJson); gBackend.release(response);
    if (!okay) { free(json); return false; }
    *outData = json; *outLength = used;
    return true;
}

static bool PlutoAutosaveBusy(void) {
    bool sliderDragging = false, wheelDragging = false, effectDragging = false;
    for (int i = 0; i < NSL; i++) sliderDragging = sliderDragging || gSlDrag[i];
    for (int i = 0; i < 3; i++) wheelDragging = wheelDragging || gWhDrag[i];
    effectDragging = PlutoRightPanelEffectsDragging();
    for (int i = 0; i < 4; i++) wheelDragging = wheelDragging || gTextWheelDrag[i];
    return gTimelinePropertyEditOpen || gValueDragging || gRotDrag || sliderDragging ||
        wheelDragging || effectDragging || gFilterIntensityDrag || gDragTextWheel >= 0 ||
        gTextBoxDragging || gKeyframeDragClip >= 0 || gClipDragIndex >= 0 || gClipTrimIndex >= 0 ||
        gTimelinePanning || gTimelineScrubbing || gPenMaskDragWhole || gPenNodeDragActive ||
        gMediaDragIndex >= 0 || gImportJobCount > 0 || gTextAutoUpdatePending;
}

static bool PlutoAutosaveSave(bool force) {
    if (PlutoAutosaveBusy() && !force) return false;
    char *json = NULL; size_t length = 0;
    if (!PlutoAutosaveBuild(&json, &length)) return false;
    uint64_t hash = PlutoAutosaveHash(json, length);
    if (!force && hash == gStellaAutosaveLastHash) {
        free(json); gStellaAutosaveLastAttempt = GetTime(); return true;
    }
    bool okay = true;
    if (gTimelineClipCount == 0 && gImportedCount == 0 && gMediaBinCount == 0) {
        if (PlutoAutosaveResolvePaths()) DeleteFileW(gStellaAutosavePath);
        gStellaAutosaveLastHash = hash;
    } else if (PlutoAutosaveWriteAtomic(json, length)) {
        gStellaAutosaveLastHash = hash;
    } else okay = false;
    free(json);
    gStellaAutosaveLastAttempt = GetTime();
    return okay;
}

static void PlutoAutosaveTick(void) {
    double now = GetTime();
    if (now - gStellaAutosaveLastAttempt < STELLA_AUTOSAVE_INTERVAL_SECONDS) return;
    if (!PlutoAutosaveBusy()) {
        gStellaAutosaveLastAttempt = now;
        (void)PlutoAutosaveSave(false);
    }
}

static bool PlutoAutosaveNextObject(const char **cursor, const char *end,
                                    const char **objectBegin, const char **objectEnd) {
    const char *p = *cursor;
    while (p < end && (*p == ',' || *p == ' ' || *p == '\r' || *p == '\n' || *p == '\t')) p++;
    if (p >= end || *p == ']') { *cursor = p < end ? p + 1 : end; return false; }
    if (*p != '{') return false;
    const char *begin = p; int depth = 0; bool inString = false, escaped = false;
    for (; p < end; p++) {
        char c = *p;
        if (inString) {
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') inString = false;
            continue;
        }
        if (c == '"') inString = true;
        else if (c == '{') depth++;
        else if (c == '}' && --depth == 0) { p++; *objectBegin = begin; *objectEnd = p; *cursor = p; return true; }
    }
    return false;
}

static void PlutoAutosaveRestoreFolders(const char *data, const char *end) {
    gMediaBinCount = 0;
    for (int i = 0; i < MAX_MEDIA_BINS; i++) gMediaBins[i] = (MediaBin){0};
    const char *arrayBegin = NULL, *arrayEnd = NULL;
    if (PlutoJsonMemberRange(data, end, "folders", &arrayBegin, &arrayEnd) && *arrayBegin == '[') {
        const char *cursor = arrayBegin + 1;
        while (gMediaBinCount < MAX_MEDIA_BINS) {
            const char *begin = NULL, *finish = NULL;
            if (!PlutoAutosaveNextObject(&cursor, arrayEnd - 1, &begin, &finish)) break;
            int index = gMediaBinCount++;
            MediaBin *folder = &gMediaBins[index];
            PlutoJsonStringRange(begin, finish, "name", folder->name, sizeof(folder->name));
            double value = -1.0;
            if (PlutoJsonNumberRange(begin, finish, "parent", &value) && isfinite(value) &&
                value >= -1.0 && value <= (double)index)
                folder->parent = (int)value;
            /* Ignore invalid/self/forward parent references from a damaged or
               hand-edited snapshot instead of creating an un-browsable folder. */
            if (folder->parent < -1 || folder->parent >= index) folder->parent = -1;
            const char *accent = NULL, *accentEnd = NULL;
            if (PlutoJsonMemberRange(begin, finish, "accent", &accent, &accentEnd) && *accent == '[') {
                unsigned char channels[4] = {220, 112, 166, 255};
                const char *p = accent + 1;
                for (int c = 0; c < 4 && p < accentEnd; c++) {
                    char *tail = NULL; long n = strtol(p, &tail, 10);
                    if (tail == p) break;
                    if (n < 0) n = 0;
                    if (n > 255) n = 255;
                    channels[c] = (unsigned char)n; p = tail;
                    while (p < accentEnd && (*p == ',' || *p == ' ')) p++;
                }
                folder->accent = (Color){channels[0], channels[1], channels[2], channels[3]};
            } else folder->accent = (Color){220, 112, 166, 255};
        }
    }
    gMediaBinsInitialized = true;
    gMediaActiveBin = -1;
    double active = -1.0;
    if (PlutoJsonNumberRange(data, end, "activeFolder", &active) && active >= 0.0 && active < gMediaBinCount)
        gMediaActiveBin = (int)active;
}

static void PlutoAutosaveRestoreMediaList(const char *data, const char *end) {
    gRecoveryMediaCount = gRecoveryMediaNext = 0;
    gRecoveryImportsActive = false;
    memset(gRecoveryMediaConsumed, 0, sizeof(gRecoveryMediaConsumed));
    for (int i = 0; i < MAX_IMPORTED_MEDIA; i++) {
        gRecoveryMediaPaths[i][0] = 0; gRecoveryMediaFolders[i] = -1; gMediaBinAssignment[i] = -1;
    }
    const char *arrayBegin = NULL, *arrayEnd = NULL;
    if (!PlutoJsonMemberRange(data, end, "media", &arrayBegin, &arrayEnd) || *arrayBegin != '[') return;
    const char *cursor = arrayBegin + 1;
    while (gRecoveryMediaCount < MAX_IMPORTED_MEDIA) {
        const char *begin = NULL, *finish = NULL;
        if (!PlutoAutosaveNextObject(&cursor, arrayEnd - 1, &begin, &finish)) break;
        int index = gRecoveryMediaCount;
        if (!PlutoJsonStringRange(begin, finish, "path", gRecoveryMediaPaths[index], sizeof(gRecoveryMediaPaths[index]))) continue;
        double folder = -1.0;
        PlutoJsonNumberRange(begin, finish, "folder", &folder);
        int folderIndex = -1;
        if (isfinite(folder) && folder >= 0.0 && folder < (double)gMediaBinCount)
            folderIndex = (int)folder;
        gRecoveryMediaFolders[index] = folderIndex;
        gRecoveryMediaCount++;
    }
    gRecoveryImportsActive = gRecoveryMediaCount > 0;
}

static bool PlutoAutosaveRestoreFile(void) {
    char *data = NULL; size_t length = 0;
    if (!PlutoAutosaveRead(&data, &length)) return false;
    const char *end = data + length;
    double version = 0.0;
    char format[64] = {0};
    const char *timelineBegin = NULL, *timelineEnd = NULL;
    bool valid = PlutoJsonStringRange(data, end, "format", format, sizeof(format)) &&
        strcmp(format, "StellaRecovery") == 0 &&
        PlutoJsonNumberRange(data, end, "version", &version) && version == 1.0 &&
        PlutoJsonMemberRange(data, end, "timeline", &timelineBegin, &timelineEnd) && *timelineBegin == '{';
    if (!valid) { free(data); return false; }
    size_t requestCapacity = (size_t)(timelineEnd - timelineBegin) + 96u;
    char *request = (char *)malloc(requestCapacity);
    if (!request) { free(data); return false; }
    int written = snprintf(request, requestCapacity, "{\"command\":\"timeline_restore\",\"timeline\":%.*s}",
                           (int)(timelineEnd - timelineBegin), timelineBegin);
    char *response = written > 0 && (size_t)written < requestCapacity && gBackend.request
        ? gBackend.request(request) : NULL;
    free(request);
    bool okay = response && strstr(response, "\"ok\":true") != NULL;
    if (okay) {
        PlutoSyncTimeline(response);
        double value = 0.0;
        if (PlutoJsonNumberRange(data, end, "playhead", &value) && isfinite(value))
            gPlayhead = fmaxf(0.f, fminf((float)TimelineDuration(), (float)value));
        if (PlutoJsonNumberRange(data, end, "previewResolution", &value) && value >= 240 && value <= 1080) gPreviewRes = (int)value;
        if (PlutoJsonNumberRange(data, end, "previewFps", &value) && value >= 12 && value <= 120) gPreviewFps = (int)value;
        PlutoAutosaveRestoreFolders(data, end);
        PlutoAutosaveRestoreMediaList(data, end);
        gMediaSelected = -1;
        gPreviewDirty = true;
        gPreviewDebounce = 1.f;
    } else if (response) {
        PlutoJsonString(response, "error", gBackendMessage, sizeof(gBackendMessage));
    }
    if (response) gBackend.release(response);
    free(data);
    return okay;
}

static void PlutoAutosaveQueueRecoveryImports(void) {
    if (!gRecoveryImportsActive || !gBackend.submit) return;
    while (gRecoveryMediaNext < gRecoveryMediaCount && gImportJobCount < MAX_IMPORT_JOBS) {
        int index = gRecoveryMediaNext;
        const char *path = gRecoveryMediaPaths[index];
        if (!path[0] || !FileExists(path)) {
            gRecoveryMediaNext++;
            continue;
        }
        char escaped[sizeof(gRecoveryMediaPaths[index]) * 6u + 1u];
        PlutoJsonEscape(path, escaped, sizeof(escaped));
        size_t cap = strlen(escaped) + 80u;
        char *request = (char *)malloc(cap);
        if (!request) return;
        int length = snprintf(request, cap, "{\"command\":\"inspect_media\",\"path\":\"%s\"}", escaped);
        uint64_t id = length > 0 && (size_t)length < cap ? gBackend.submit(request) : 0;
        free(request);
        if (!id) return;
        if (!PlutoImportJobAdd(id, path)) return;
        gRecoveryMediaNext++;
    }
    if (gRecoveryMediaNext >= gRecoveryMediaCount && gImportJobCount == 0)
        gRecoveryImportsActive = false;
}

static void PlutoAutosaveOfferRecovery(void) {
    if (!PlutoAutosaveResolvePaths()) return;
    DWORD attributes = GetFileAttributesW(gStellaAutosavePath);
    if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) return;
    gStellaRecoveryPromptStatus[0] = 0;
    gStellaRecoveryPromptOpen = true;
}

static bool PlutoAutosaveResolveRecovery(bool restore) {
    if (!PlutoAutosaveResolvePaths()) {
        snprintf(gStellaRecoveryPromptStatus, sizeof(gStellaRecoveryPromptStatus),
                 "Stella could not access the recovery folder. Your recovery file was not changed.");
        return false;
    }
    if (restore) {
        if (!PlutoAutosaveRestoreFile()) {
            snprintf(gStellaRecoveryPromptStatus, sizeof(gStellaRecoveryPromptStatus),
                     "Recovery failed. The autosave has been kept so you can try again.");
            return false;
        }
        gStellaAutosaveLastHash = 0;
        gStellaAutosaveLastAttempt = GetTime();
        gStellaRecoveryPromptStatus[0] = 0;
        gStellaRecoveryPromptOpen = false;
        return true;
    }

    if (!DeleteFileW(gStellaAutosavePath) && GetLastError() != ERROR_FILE_NOT_FOUND) {
        snprintf(gStellaRecoveryPromptStatus, sizeof(gStellaRecoveryPromptStatus),
                 "Stella could not discard the recovery file. It has been left untouched.");
        return false;
    }
    gStellaAutosaveLastHash = 0;
    gStellaRecoveryPromptStatus[0] = 0;
    gStellaRecoveryPromptOpen = false;
    return true;
}

#else
/* The Windows build owns the recovery file. Keep the shared frontend entry
   points available on other platforms until their native storage backends
   are implemented, so the cross-platform UI still compiles cleanly. */
static void PlutoAutosaveOfferRecovery(void) {}
static bool PlutoAutosaveResolveRecovery(bool restore) { (void)restore; return false; }
static void PlutoAutosaveQueueRecoveryImports(void) {}
static void PlutoAutosaveTick(void) {}
static bool PlutoAutosaveSave(bool force) { (void)force; return false; }
typedef struct { int unavailable; } PlutoBackend;
static PlutoBackend gBackend;
static bool PlutoBackendLoad(void) { return false; }
static bool PlutoTimelineCall(const char *request) { (void)request; return false; }
static void PlutoTimelineSelect(int index) { (void)index; }
static bool PlutoTimelineAddMedia(int mediaIndex, float start, int track) { (void)mediaIndex; (void)start; (void)track; return false; }
static bool PlutoTimelineAddTitleClip(const char *path, const char *textJson, float start, float duration) { (void)path; (void)textJson; (void)start; (void)duration; return false; }
static bool PlutoTimelineUpdateTitleClip(const char *clipId, const char *path, const char *textJson, bool live) { (void)clipId; (void)path; (void)textJson; (void)live; return false; }
static bool PlutoTimelineMove(int index, float start, int track) { (void)index; (void)start; (void)track; return false; }
static bool PlutoTimelineDelete(int index) { (void)index; return false; }
static bool PlutoTimelineSplit(int index, float at) { (void)index; (void)at; return false; }
static bool PlutoTimelineSnap(bool enabled) { (void)enabled; return false; }
static bool PlutoTimelineHistory(bool redo) { (void)redo; return false; }
static bool PlutoTimelineSetProperty(const char *path, double value) { (void)path; (void)value; return false; }
static bool PlutoTimelineSetPropertyLive(const char *path, double value) { (void)path; (void)value; return false; }
static bool PlutoTimelineSetPropertiesJson(const char *propertiesJson) { (void)propertiesJson; return false; }
static bool PlutoTimelineSetPropertiesLiveJson(const char *propertiesJson) { (void)propertiesJson; return false; }
static void PlutoTimelineEndPropertyEdit(void) { gTimelinePropertyEditOpen = false; gTextAutoUpdateCommitAt = 0.0; }
static bool PlutoTimelineMoveKeyframe(int index, float from, float to, bool live) { (void)index; (void)from; (void)to; (void)live; return false; }
static bool PlutoTimelineAddKeyframe(float at) { (void)at; return false; }
static bool PlutoTimelineDeleteKeyframe(int index, float at) { (void)index; (void)at; return false; }
static bool PlutoTimelineDeleteKeyframeTab(int index, float at, int tab) { (void)index; (void)at; (void)tab; return false; }
static bool PlutoTimelineSetBoolProperty(const char *path, bool value) { (void)path; (void)value; return false; }
static bool PlutoTimelineSetStringProperty(const char *path, const char *value) { (void)path; (void)value; return false; }
static uint64_t PlutoRequestPreview(void) { return 0; }
static void PlutoRequestExport(void) { gExportPanelOpen = true; gMouseBlocked = true; gExportPanelOpenedAt = GetTime(); }
static bool PlutoSubmitExport(int width, int height, int fps, int quality, bool includeAudio,
                              const char *folder, const char *baseName,
                              const char *format, double atSeconds, bool transparent, bool keepMetadata) {
    (void)width; (void)height; (void)fps; (void)quality; (void)includeAudio;
    (void)folder; (void)baseName; (void)format; (void)atSeconds; (void)transparent; (void)keepMetadata;
    strcpy(gBackendMessage, "The export backend is unavailable on this platform");
    return false;
}
static void PlutoPollBackend(void) {}
static void PlutoCancelExport(void) {}
static void PlutoUnloadMedia(void) {}
static void PlutoRequestMediaImport(void) {}
static bool PlutoTimelineReattachAudio(int videoIndex, int audioIndex) { (void)videoIndex; (void)audioIndex; return false; }
static bool PlutoRequestRelinkClipFile(int clipIndex) { (void)clipIndex; return false; }
static void PlutoAutosaveOfferRecovery(void) {}
static void PlutoAutosaveQueueRecoveryImports(void) {}
static void PlutoAutosaveTick(void) {}
static bool PlutoAutosaveSave(bool force) { (void)force; return false; }
#endif

#endif
