/*
 * Pluto - native raylib editor UI backed by the Rust C ABI
 * Layout: Clay (https://github.com/nicbarker/clay, v0.14 API)
 * Renderer: raylib (custom renderer included below, no external clay renderer needed)
 *
 * Text rendering: every font size is rasterised at its exact pixel size (cached), so glyphs
 * are drawn 1:1 with no texture down-scaling -> crisp text.
 *
 * Optional Inter-Regular, Inter-Medium, and Inter-SemiBold files can live in resources/.
 * Raster size follows monitor DPI; logical layout sizes remain unchanged.
 */
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#define Rectangle    Win32Rectangle
#define CloseWindow  Win32CloseWindow
#define ShowCursor   Win32ShowCursor
#define Arc          Win32Arc
#define DrawText     Win32DrawText
#define DrawTextEx   Win32DrawTextEx
#define DrawIcon     Win32DrawIcon
#define LoadImage    Win32LoadImage
#define PlaySound    Win32PlaySound
#include <windows.h>
#ifndef COBJMACROS
#define COBJMACROS
#endif
#include <mmdeviceapi.h>
#include <windowsx.h>
#undef Rectangle
#undef CloseWindow
#undef ShowCursor
#undef Arc
#undef DrawText
#undef DrawTextEx
#undef DrawIcon
#undef LoadImage
#undef PlaySound
#undef RGB
#endif

/* The graph editor is retained for later repair; its graph/keyframe editing
   has been unreliable, so the UI entry points are currently disabled. */
#define STELLA_GRAPH_EDITOR_ENABLED 0

#define CLAY_IMPLEMENTATION
#include "clay.h"
#include "raylib.h"

/* Modal input shield. While a modal, menu, or export drawer is active, the UI behind it must see
   no pointer at all: no clicks, no drags, no wheel, no hover. These wrappers sit over raylib's mouse
   API for every file included below. The drawer itself calls the real functions by writing the name
   in parentheses, e.g. (GetMousePosition)(), which bypasses these function-like macros. */
static bool gMouseBlocked;
static bool gKeyboardBlocked;
static bool gCurveEditorOpen;
static Rectangle gCurvePopupRect;
static bool gKeyframeInterpolationMenuOpen;
static bool gKeyframeInterpolationMenuShieldFrame;
static char gKeyframeInterpolationClipId[64];
static float gKeyframeInterpolationTime = -1.f;
static Vector2 gKeyframeInterpolationMenuPos;
static Rectangle gKeyframeInterpolationMenuRect;
static Vector2 StellaInputMousePosition(void) {
    Vector2 position = (GetMousePosition)();
    if (gMouseBlocked ||
        (STELLA_GRAPH_EDITOR_ENABLED && gCurveEditorOpen && CheckCollisionPointRec(position,gCurvePopupRect)) ||
        ((gKeyframeInterpolationMenuOpen || gKeyframeInterpolationMenuShieldFrame) &&
         CheckCollisionPointRec(position,gKeyframeInterpolationMenuRect)))
        return (Vector2){-10000.f,-10000.f};
    return position;
}
#define IsMouseButtonPressed(button)  (gMouseBlocked ? false : (IsMouseButtonPressed)(button))
#define IsMouseButtonDown(button)     (gMouseBlocked ? false : (IsMouseButtonDown)(button))
#define IsMouseButtonReleased(button) (gMouseBlocked ? false : (IsMouseButtonReleased)(button))
#define GetMousePosition()            StellaInputMousePosition()
#define IsKeyPressed(key)             (gKeyboardBlocked ? false : (IsKeyPressed)(key))
#define IsKeyDown(key)                (gKeyboardBlocked ? false : (IsKeyDown)(key))

/* ------------------------------------------------------------------ */
/* Compatibility helpers: legacy CLAY(id, { config }) call style       */
/* ------------------------------------------------------------------ */
static uint32_t gClayAutoId = 0;

static Clay_ElementDeclaration ClayCompatDeclaration(
    Clay_ElementId id,
    Clay_ElementDeclaration declaration
) {
    declaration.id = id;
    return declaration;
}

#undef CLAY
#define CLAY(id, ...) \
    for ( \
        CLAY__ELEMENT_DEFINITION_LATCH = ( \
            Clay__OpenElement(), \
            Clay__ConfigureOpenElement( \
                ClayCompatDeclaration((id), (Clay_ElementDeclaration)__VA_ARGS__) \
            ), \
            0 \
        ); \
        CLAY__ELEMENT_DEFINITION_LATCH < 1; \
        CLAY__ELEMENT_DEFINITION_LATCH = 1, Clay__CloseElement() \
    )

#define CLAY_AUTO_ID(...) \
    CLAY(CLAY_IDI_LOCAL("PlutoAuto", gClayAutoId++), __VA_ARGS__)
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <float.h>
#include <wchar.h>

/* draw.h uses this helper; declare it before the implementation headers. */
static float Clampf(float v, float lo, float hi);

/*
 * Pluto frontend entry point.
 * This remains one translation unit intentionally: the headers contain
 * static implementation/state and are included exactly once in this order.
 */
#include "core.h"
#include "backend_bridge.h"
#include "draw.h"

/* Layout helpers and top bar are kept in the entry point. */
/* Shared panel layout, resizing and top-bar UI. */
/* ------------------------------------------------------------------ */
/* resizable panels                                                    */
/* ------------------------------------------------------------------ */
static const char *kSplitKey[3] = {"SplitL", "SplitR", "SplitB"};

static float Clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static void ClampPanels(void) {
    float W = (float)GetScreenWidth(), H = (float)GetScreenHeight();
    /* root padding 16 + two 10px splitters = 36 */
    gRightW = Clampf(gRightW, RIGHT_MIN, fmaxf(RIGHT_MIN, fminf(RIGHT_MAX, W - 36.f - LEFT_MIN - CENTER_MIN)));
    gLeftW  = Clampf(gLeftW,  LEFT_MIN,  fmaxf(LEFT_MIN,  fminf(LEFT_MAX,  W - 36.f - gRightW - CENTER_MIN)));
    /* Reserve room for the docked graph editor while keeping the preview row
       and timeline usable. The bottom splitter still controls timeline height. */
    float graphHeight = 0.f;
    if (STELLA_GRAPH_EDITOR_ENABLED && gCurveEditorOpen) {
        float maxGraphHeight = fmaxf(160.f, H - 82.f - MAIN_MIN - TL_MIN - 10.25f);
        gCurveDockHeight = Clampf(gCurveDockHeight, 160.f, fminf(420.f, maxGraphHeight));
        graphHeight = gCurveDockHeight + 10.25f;
    }
    gTimeH = Clampf(gTimeH, TL_MIN,
        fmaxf(TL_MIN, fminf(TL_MAX, H - 82.f - MAIN_MIN - graphHeight)));
}

/* runs before layout so the new size applies in the same frame */
static void UpdateSplits(void) {
    Vector2 m = GetMousePosition();
    if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) gSplit = 0;
    else if (gSplit == 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (STELLA_GRAPH_EDITOR_ENABLED && gCurveEditorOpen && Clay_PointerOver(CLAY_ID("CurveDockResize"))) {
            gSplit = 4;
            gSplitM = m.y;
            gSplitV = gCurveDockHeight;
        }
        if (gSplit == 0) {
            for (int i = 0; i < 3; i++) {
                if (Clay_PointerOver(CLAY_SIDI(S(kSplitKey[i]), 0))) {
                    gSplit = i + 1;
                    gSplitM = i == 2 ? m.y : m.x;
                    gSplitV = i == 0 ? gLeftW : i == 1 ? gRightW : gTimeH;
                }
            }
        }
    }
    if (gSplit == 1) gLeftW  = gSplitV + (m.x - gSplitM);
    if (gSplit == 2) gRightW = gSplitV - (m.x - gSplitM);
    if (gSplit == 3) gTimeH  = gSplitV - (m.y - gSplitM);
    if (gSplit == 4) gCurveDockHeight = gSplitV + (gSplitM - m.y);
    if ((STELLA_GRAPH_EDITOR_ENABLED && gSplit == 4) ||
        (STELLA_GRAPH_EDITOR_ENABLED && gCurveEditorOpen && Clay_PointerOver(CLAY_ID("CurveDockResize")))) gResize = 2;
    ClampPanels();
}

/* which: 0 left|center, 1 center|right, 2 main/timeline */
static void Splitter(int which) {
    Clay_ElementId id = CLAY_SIDI(S(kSplitKey[which]), 0);
    bool vert = which < 2;
    bool over = Clay_PointerOver(id);
    bool act  = gSplit == which + 1;
    if (act || (over && !gSplit)) gResize = vert ? 1 : 2;
    float v = Anim(id.id, act ? 1.f : (over && !gSplit) ? .55f : 0.f, 22.f);
    CLAY(id, {.layout = {.sizing = {vert ? CLAY_SIZING_FIXED(10) : GROW, vert ? GROW : CLAY_SIZING_FIXED(10)}},
              .custom = {.customData = NC(K_SPLIT, C_ACCENT, C_ACCENT, C_ACCENT, v, 0, vert)}}) {}
}

static void PlutoApplyKeyframeValues(void);

static void TimelineHistoryAction(bool redo) {
    PlutoTextAutoUpdateFlush();
    PlutoTimelineEndPropertyEdit();
    if (PlutoTimelineHistory(redo)) {
        if (!PlutoTimelineHydrateInspectorAt(gPlayhead)) PlutoApplyKeyframeValues();
        gPreviewDirty = true;
        gPreviewDebounce = 0.f;
    }
}

/* Native multi-clip audio playback. Media inspection creates one cached OGG
   playback proxy per source, so MP4/MOV and detached audio clips all use the
   same Raylib streaming path. Streams follow the single timeline clock and
   are reused across play/pause/scrub. */
#define STELLA_AUDIO_VOICES 32
#if defined(_WIN32)
#define STELLA_AUDIO_PATH_COPY(dst, src) strncpy((dst), (src), sizeof(dst) - 1)
#else
#define STELLA_AUDIO_PATH_COPY(dst, src) strncpy((dst), (src), sizeof(dst) - 1)
#endif
typedef struct {
    char clipId[64];
    char path[1024];
    uint64_t clipHash;
    uint64_t pathHash;
    Music music;
    bool loaded;
    bool loading;
    bool failed;
    bool wasActive;
    float lastRequestedSourceTime;
    bool hasRequestedSourceTime;
} StellaAudioVoice;
static StellaAudioVoice gAudioVoices[STELLA_AUDIO_VOICES];
static bool gAudioReady;
static float gAudioMixHeadroom = 1.f;
static bool gAudioDeviceTransition;
static bool gAudioRecoveryPending;
static unsigned gAudioRecoveryAttempts;
static double gAudioRecoveryNextAt;
static double gAudioEndpointPollAt;
static bool gAudioDeviceChangePending;
static bool gAudioEndpointKnown;
static wchar_t gAudioEndpointId[512];
static unsigned gAudioLoadFailureCount;
static double gAudioLoadFailureWindowAt;
static double gAudioLoadFailureCooldownUntil;
#if defined(_WIN32)
static bool gAudioComAvailable;
static bool gAudioComNeedsUninitialize;
/* Define these locally so the UCRT64 build does not need a separate UUID import library. */
static const CLSID STELLA_CLSID_MMDeviceEnumerator =
    {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
static const IID STELLA_IID_IMMDeviceEnumerator =
    {0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
#endif
/* Audio follows the single monotonic timeline transport clock. It never
   writes time back into gPlayhead, avoiding competing audio/video playheads. */

static uint64_t StellaAudioHash(const char *text) {
    uint64_t hash = UINT64_C(14695981039346656037);
    if (!text) return hash;
    while (*text) {
        hash ^= (uint8_t)*text++;
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

static void AudioRequestRecovery(const char *message) {
    const double now = GetTime();
    if (!gAudioRecoveryPending) {
        gAudioRecoveryPending = true;
        gAudioRecoveryAttempts = 0;
        gAudioRecoveryNextAt = now + .35;
    } else if (gAudioRecoveryNextAt > now + .35) {
        /* A newly detected endpoint arrival should shorten a long retry backoff. */
        gAudioRecoveryNextAt = now + .35;
    }
    if (message && message[0])
        snprintf(gBackendMessage, sizeof(gBackendMessage), "%s", message);
}

static void AudioNoteStreamLoadFailure(void) {
    const double now = GetTime();
    if (now >= gAudioLoadFailureCooldownUntil) {
        if (now - gAudioLoadFailureWindowAt > 8.0) gAudioLoadFailureCount = 0;
        if (gAudioLoadFailureCount == 0) gAudioLoadFailureWindowAt = now;
        gAudioLoadFailureCount++;
        if (gAudioLoadFailureCount >= 3) {
            gAudioLoadFailureCount = 0;
            gAudioLoadFailureCooldownUntil = now + 45.0;
            AudioRequestRecovery("Repeated audio stream failures detected; restarting the audio engine...");
        }
    }
}

#if defined(_WIN32)
static bool AudioGetDefaultRenderEndpointId(wchar_t *destination, size_t capacity) {
    if (!destination || capacity < 2 || !gAudioComAvailable) return false;
    destination[0] = L'\0';
    IMMDeviceEnumerator *enumerator = NULL;
    IMMDevice *device = NULL;
    LPWSTR endpointId = NULL;
    HRESULT result = CoCreateInstance(&STELLA_CLSID_MMDeviceEnumerator, NULL, CLSCTX_INPROC_SERVER,
                                      &STELLA_IID_IMMDeviceEnumerator, (void **)&enumerator);
    if (SUCCEEDED(result) && enumerator)
        result = IMMDeviceEnumerator_GetDefaultAudioEndpoint(enumerator, eRender, eConsole, &device);
    if (SUCCEEDED(result) && device) result = IMMDevice_GetId(device, &endpointId);
    bool okay = SUCCEEDED(result) && endpointId && endpointId[0];
    if (okay) {
        wcsncpy(destination, endpointId, capacity - 1);
        destination[capacity - 1] = L'\0';
    }
    if (endpointId) CoTaskMemFree(endpointId);
    if (device) IMMDevice_Release(device);
    if (enumerator) IMMDeviceEnumerator_Release(enumerator);
    return okay;
}

static void AudioCaptureInitialEndpoint(void) {
    if (!gAudioComAvailable) return;
    wchar_t endpoint[512] = {0};
    if (AudioGetDefaultRenderEndpointId(endpoint, sizeof(endpoint) / sizeof(endpoint[0]))) {
        wcsncpy(gAudioEndpointId, endpoint, (sizeof(gAudioEndpointId) / sizeof(gAudioEndpointId[0])) - 1);
        gAudioEndpointId[(sizeof(gAudioEndpointId) / sizeof(gAudioEndpointId[0])) - 1] = L'\0';
    } else gAudioEndpointId[0] = L'\0';
    gAudioEndpointKnown = true;
    gAudioEndpointPollAt = GetTime() + .8;
}

static void AudioPollDefaultEndpoint(void) {
    if (!gAudioComAvailable) {
        if (gAudioDeviceChangePending) {
            gAudioDeviceChangePending = false;
            AudioRequestRecovery("Windows audio devices changed; restarting the audio engine...");
        }
        return;
    }
    const double now = GetTime();
    if (!gAudioDeviceChangePending && now < gAudioEndpointPollAt) return;
    gAudioDeviceChangePending = false;
    gAudioEndpointPollAt = now + .8;

    wchar_t endpoint[512] = {0};
    bool found = AudioGetDefaultRenderEndpointId(endpoint, sizeof(endpoint) / sizeof(endpoint[0]));
    if (!gAudioEndpointKnown) {
        if (found) wcsncpy(gAudioEndpointId, endpoint, (sizeof(gAudioEndpointId) / sizeof(gAudioEndpointId[0])) - 1);
        else gAudioEndpointId[0] = L'\0';
        gAudioEndpointKnown = true;
        return;
    }

    if (found) {
        if (!gAudioEndpointId[0] || wcscmp(gAudioEndpointId, endpoint) != 0) {
            wcsncpy(gAudioEndpointId, endpoint, (sizeof(gAudioEndpointId) / sizeof(gAudioEndpointId[0])) - 1);
            gAudioEndpointId[(sizeof(gAudioEndpointId) / sizeof(gAudioEndpointId[0])) - 1] = L'\0';
            AudioRequestRecovery("Audio output changed or reconnected; restarting the audio engine...");
        }
    } else if (gAudioEndpointId[0]) {
        gAudioEndpointId[0] = L'\0';
        AudioRequestRecovery("Audio output disconnected; waiting for an output device...");
    }
}
#endif

#if defined(_WIN32)
#define STELLA_AUDIO_LOAD_QUEUE_CAPACITY 64
typedef struct {
    int slot;
    uint64_t clipHash;
    uint64_t pathHash;
    char path[1024];
    char fallbackPath[1024];
} StellaAudioLoadRequest;
typedef struct StellaAudioLoadResultNode {
    int slot;
    uint64_t clipHash;
    uint64_t pathHash;
    Music music;
    char resolvedPath[1024];
    bool success;
    struct StellaAudioLoadResultNode *next;
} StellaAudioLoadResultNode;
static CRITICAL_SECTION gAudioStateLock;
static CRITICAL_SECTION gAudioLoadLock;
static CONDITION_VARIABLE gAudioLoadCondition;
static bool gAudioWorkersReady;
static volatile LONG gAudioWorkersStop;
static HANDLE gAudioLoaderThread;
static HANDLE gAudioPumpThread;
static StellaAudioLoadRequest gAudioLoadQueue[STELLA_AUDIO_LOAD_QUEUE_CAPACITY];
static unsigned gAudioLoadRead;
static unsigned gAudioLoadCount;
static StellaAudioLoadResultNode *gAudioLoadResultsHead;
static StellaAudioLoadResultNode *gAudioLoadResultsTail;

static bool AudioQueueLoadRequest(const StellaAudioLoadRequest *request) {
    bool queued = false;
    EnterCriticalSection(&gAudioLoadLock);
    if (gAudioLoadCount < STELLA_AUDIO_LOAD_QUEUE_CAPACITY && !InterlockedCompareExchange(&gAudioWorkersStop, 0, 0)) {
        unsigned write = (gAudioLoadRead + gAudioLoadCount) % STELLA_AUDIO_LOAD_QUEUE_CAPACITY;
        gAudioLoadQueue[write] = *request;
        gAudioLoadCount++;
        queued = true;
        WakeConditionVariable(&gAudioLoadCondition);
    }
    LeaveCriticalSection(&gAudioLoadLock);
    return queued;
}

static DWORD WINAPI AudioLoaderThreadProc(LPVOID unused) {
    (void)unused;
    for (;;) {
        StellaAudioLoadRequest request;
        EnterCriticalSection(&gAudioLoadLock);
        while (gAudioLoadCount == 0 && !InterlockedCompareExchange(&gAudioWorkersStop, 0, 0))
            SleepConditionVariableCS(&gAudioLoadCondition, &gAudioLoadLock, INFINITE);
        if (InterlockedCompareExchange(&gAudioWorkersStop, 0, 0)) {
            LeaveCriticalSection(&gAudioLoadLock);
            break;
        }
        request = gAudioLoadQueue[gAudioLoadRead];
        gAudioLoadRead = (gAudioLoadRead + 1) % STELLA_AUDIO_LOAD_QUEUE_CAPACITY;
        gAudioLoadCount--;
        LeaveCriticalSection(&gAudioLoadLock);

        /* File opening and decoder setup happen on this worker, not in the
           render/UI loop. The fallback path is attempted by the same worker. */
        Music music = LoadMusicStream(request.path);
        char resolved[1024] = {0};
        snprintf(resolved, sizeof(resolved), "%s", request.path);
        if (!music.stream.buffer && request.fallbackPath[0]) {
            music = LoadMusicStream(request.fallbackPath);
            if (music.stream.buffer) snprintf(resolved, sizeof(resolved), "%s", request.fallbackPath);
        }

        StellaAudioLoadResultNode *result = (StellaAudioLoadResultNode *)calloc(1, sizeof(*result));
        if (!result) {
            if (music.stream.buffer) UnloadMusicStream(music);
            continue;
        }
        result->slot = request.slot;
        result->clipHash = request.clipHash;
        result->pathHash = request.pathHash;
        result->music = music;
        result->success = music.stream.buffer != NULL;
        snprintf(result->resolvedPath, sizeof(result->resolvedPath), "%s", resolved);

        EnterCriticalSection(&gAudioLoadLock);
        if (gAudioLoadResultsTail) gAudioLoadResultsTail->next = result;
        else gAudioLoadResultsHead = result;
        gAudioLoadResultsTail = result;
        LeaveCriticalSection(&gAudioLoadLock);
    }
    return 0;
}

static DWORD WINAPI AudioPumpThreadProc(LPVOID unused) {
    (void)unused;
    while (!InterlockedCompareExchange(&gAudioWorkersStop, 0, 0)) {
        if (TryEnterCriticalSection(&gAudioStateLock)) {
            if (gAudioReady && IsAudioDeviceReady()) {
                for (int i = 0; i < STELLA_AUDIO_VOICES; i++) {
                    StellaAudioVoice *voice = &gAudioVoices[i];
                    if (voice->loaded && IsMusicStreamPlaying(voice->music))
                        UpdateMusicStream(voice->music);
                }
            }
            LeaveCriticalSection(&gAudioStateLock);
        }
        /* Keep raylib's stream buffers topped up without polling at 200 Hz. */
        Sleep(10);
    }
    return 0;
}

static void AudioCollectLoadResultsLocked(void) {
    EnterCriticalSection(&gAudioLoadLock);
    StellaAudioLoadResultNode *results = gAudioLoadResultsHead;
    gAudioLoadResultsHead = gAudioLoadResultsTail = NULL;
    LeaveCriticalSection(&gAudioLoadLock);

    while (results) {
        StellaAudioLoadResultNode *next = results->next;
        if (results->slot >= 0 && results->slot < STELLA_AUDIO_VOICES) {
            StellaAudioVoice *voice = &gAudioVoices[results->slot];
            if (voice->loading && voice->clipHash == results->clipHash && voice->pathHash == results->pathHash) {
                voice->loading = false;
                if (results->success) {
                    voice->music = results->music;
                    voice->loaded = true;
                    voice->failed = false;
                    /* Keep path/pathHash as the requested clip identity. The
                       resolved path may be a fallback only; changing identity
                       here would requeue the proxy on the next UI tick. */
                    SetMusicVolume(voice->music, 0.f);
                } else {
                    voice->failed = true;
                    voice->wasActive = true;
                    snprintf(gBackendMessage, sizeof(gBackendMessage), "Audio stream could not be opened: %.160s", voice->path);
                    AudioNoteStreamLoadFailure();
                }
            } else if (results->success) {
                /* The clip was removed/replaced while loading. Dispose of the
                   now-unreferenced stream on the UI/audio-state owner. */
                UnloadMusicStream(results->music);
            }
        } else if (results->success) {
            UnloadMusicStream(results->music);
        }
        free(results);
        results = next;
    }
}

static bool AudioPlaybackStartWorkers(void) {
    InitializeCriticalSection(&gAudioStateLock);
    InitializeCriticalSection(&gAudioLoadLock);
    InitializeConditionVariable(&gAudioLoadCondition);
    InterlockedExchange(&gAudioWorkersStop, 0);
    gAudioLoaderThread = CreateThread(NULL, 0, AudioLoaderThreadProc, NULL, 0, NULL);
    gAudioPumpThread = CreateThread(NULL, 0, AudioPumpThreadProc, NULL, 0, NULL);
    if (!gAudioLoaderThread || !gAudioPumpThread) {
        InterlockedExchange(&gAudioWorkersStop, 1);
        WakeAllConditionVariable(&gAudioLoadCondition);
        if (gAudioLoaderThread) { WaitForSingleObject(gAudioLoaderThread, INFINITE); CloseHandle(gAudioLoaderThread); gAudioLoaderThread = NULL; }
        if (gAudioPumpThread) { WaitForSingleObject(gAudioPumpThread, INFINITE); CloseHandle(gAudioPumpThread); gAudioPumpThread = NULL; }
        DeleteCriticalSection(&gAudioLoadLock);
        DeleteCriticalSection(&gAudioStateLock);
        return false;
    }
    gAudioWorkersReady = true;
    return true;
}
#endif

static void AudioVoiceRelease(StellaAudioVoice *voice) {
    if (!voice) return;
    if (voice->loaded) {
        if (!gAudioDeviceTransition && IsMusicStreamPlaying(voice->music)) StopMusicStream(voice->music);
        UnloadMusicStream(voice->music);
    }
    memset(voice, 0, sizeof(*voice));
}

static StellaAudioVoice *AudioVoiceForClip(const TimelineClipUi *clip) {
    const char *path = clip->audioPath[0] ? clip->audioPath :
        ((clip->track >= TIMELINE_MAX_VIDEO_TRACKS || clip->hasAudio) ? clip->path : "");
    if ((!path || !*path || !FileExists(path)) && clip->path[0] && FileExists(clip->path))
        path = clip->path;
    if (!path || !*path || !FileExists(path)) return NULL;
    const uint64_t clipHash = StellaAudioHash(clip->id);
    const uint64_t pathHash = StellaAudioHash(path);
    StellaAudioVoice *freeVoice = NULL;
    for (int i = 0; i < STELLA_AUDIO_VOICES; i++) {
        StellaAudioVoice *voice = &gAudioVoices[i];
        if ((voice->loaded || voice->loading || voice->failed) && voice->clipHash == clipHash &&
            strcmp(voice->clipId, clip->id) == 0) {
            if (voice->pathHash == pathHash && strcmp(voice->path, path) == 0) {
                voice->wasActive = true;
                if (voice->failed) return NULL;
                return voice; /* a loading voice is returned and marked active */
            }
            AudioVoiceRelease(voice);
            freeVoice = voice;
            break;
        }
        if (!voice->loaded && !voice->loading && !voice->failed && !freeVoice) freeVoice = voice;
    }
    if (!freeVoice) {
        /* Reclaim an inactive cached stream before giving up on a new voice. */
        for (int i = 0; i < STELLA_AUDIO_VOICES; i++) {
            StellaAudioVoice *voice = &gAudioVoices[i];
            if (!voice->wasActive && !voice->loading) { AudioVoiceRelease(voice); freeVoice = voice; break; }
        }
    }
    if (!freeVoice) return NULL;
    STELLA_AUDIO_PATH_COPY(freeVoice->clipId, clip->id);
    STELLA_AUDIO_PATH_COPY(freeVoice->path, path);
    freeVoice->clipHash = clipHash;
    freeVoice->pathHash = pathHash;
#if defined(_WIN32)
    if (gAudioWorkersReady) {
        StellaAudioLoadRequest request = {0};
        request.slot = (int)(freeVoice - gAudioVoices);
        request.clipHash = clipHash;
        request.pathHash = pathHash;
        snprintf(request.path, sizeof(request.path), "%s", path);
        if (clip->path[0] && strcmp(path, clip->path) != 0 && FileExists(clip->path))
            snprintf(request.fallbackPath, sizeof(request.fallbackPath), "%s", clip->path);
        freeVoice->loading = true;
        freeVoice->wasActive = true;
        if (!AudioQueueLoadRequest(&request)) {
            freeVoice->loading = false;
            freeVoice->failed = true;
            snprintf(gBackendMessage, sizeof(gBackendMessage), "Audio load queue is full; retry playback");
            return NULL;
        }
        return freeVoice;
    }
#endif
    /* Safe synchronous fallback for non-Windows builds or worker startup
       failure. Normal Windows playback always takes the async queue above. */
    freeVoice->music = LoadMusicStream(path);
    if (!freeVoice->music.stream.buffer && clip->path[0] && strcmp(path, clip->path) != 0 && FileExists(clip->path)) {
        if (freeVoice->music.stream.buffer) UnloadMusicStream(freeVoice->music);
        memset(&freeVoice->music, 0, sizeof(freeVoice->music));
        path = clip->path;
        STELLA_AUDIO_PATH_COPY(freeVoice->path, path);
        freeVoice->pathHash = StellaAudioHash(path);
        freeVoice->music = LoadMusicStream(path);
    }
    if (!freeVoice->music.stream.buffer) {
        freeVoice->failed = true;
        freeVoice->wasActive = true;
        snprintf(gBackendMessage, sizeof(gBackendMessage), "Audio stream could not be opened: %.160s", path);
        AudioNoteStreamLoadFailure();
        return NULL;
    }
    freeVoice->loaded = true;
    freeVoice->wasActive = false;
    SetMusicVolume(freeVoice->music, 0.f);
    return freeVoice;
}

static void AudioPlaybackTick(bool playing) {
#if defined(_WIN32)
    bool audioLockHeld = false;
    if (gAudioWorkersReady) {
        /* Never let the UI wait for a stream refill. If the audio pump owns
           this lock, skip this audio-management tick; transport timing is
           independent and continues from the monotonic main-loop clock. */
        if (!TryEnterCriticalSection(&gAudioStateLock)) return;
        audioLockHeld = true;
        AudioCollectLoadResultsLocked();
    }
    if (gAudioRecoveryPending) {
        if (audioLockHeld) LeaveCriticalSection(&gAudioStateLock);
        return;
    }
#endif
    if (!gAudioReady || !IsAudioDeviceReady()) {
#if defined(_WIN32)
        if (audioLockHeld) LeaveCriticalSection(&gAudioStateLock);
#endif
        return;
    }
    bool active[STELLA_AUDIO_VOICES] = {false};
    float mixTotalGain = 0.f;
    int mixActiveCount = 0;
    for (int i = 0; i < gTimelineClipCount; i++) {
        TimelineClipUi *clip = &gTimelineClips[i];
        if (!(clip->track >= TIMELINE_MAX_VIDEO_TRACKS || clip->hasAudio) || clip->duration <= 0.f ||
            gPlayhead < clip->start - .0005f || gPlayhead >= clip->start + clip->duration - .0005f) continue;
        StellaAudioVoice *voice = AudioVoiceForClip(clip);
        if (!voice) continue;
        int slot = (int)(voice - gAudioVoices);
        if (slot < 0 || slot >= STELLA_AUDIO_VOICES) continue;
        active[slot] = true;
        voice->wasActive = true;
        if (!voice->loaded) continue; /* async load still in flight */

        float sourceTime = fmaxf(0.f, clip->sourceOffset + (gPlayhead - clip->start) * (clip->speed > 0.f ? clip->speed : 1.f));
        float fade = 1.f;
        if (clip->audioFadeIn && clip->audioFadeInDuration > .001f)
            fade = fminf(fade, fmaxf(0.f, (gPlayhead - clip->start) / clip->audioFadeInDuration));
        float remaining = clip->start + clip->duration - gPlayhead;
        if (clip->audioFadeOut && clip->audioFadeOutDuration > .001f)
            fade = fminf(fade, fmaxf(0.f, remaining / clip->audioFadeOutDuration));
        float volume = fmaxf(0.f, fminf(STELLA_AUDIO_VOLUME_MAX / 100.f, clip->audioVolume / 100.f)) * fade;
        float pan = fmaxf(-1.f, fminf(1.f, clip->audioPan / 100.f));
        mixTotalGain += volume;
        mixActiveCount++;
        SetMusicVolume(voice->music, volume);
        SetMusicPan(voice->music, pan);

        bool streamPlaying = IsMusicStreamPlaying(voice->music);
        if (playing) {
            if (!streamPlaying) {
                /* Entering a clip (or resuming after it left the active range)
                   is the normal seek point. The device stream then advances
                   alongside the monotonic transport clock. */
                SeekMusicStream(voice->music, sourceTime);
                PlayMusicStream(voice->music);
            } else {
                /* A deliberate scrub/jump while playing may move the timeline
                   far from this stream. Small differences are normal output
                   buffer latency and must not trigger a seek every frame. */
                float requestedDelta = fabsf(sourceTime - voice->lastRequestedSourceTime);
                if (voice->hasRequestedSourceTime &&
                    ((gTimelineScrubbing && requestedDelta > .025f) || requestedDelta > .50f))
                    SeekMusicStream(voice->music, sourceTime);
            }
            voice->lastRequestedSourceTime = sourceTime;
            voice->hasRequestedSourceTime = true;
#if !defined(_WIN32)
            UpdateMusicStream(voice->music);
#endif
        } else {
            if (streamPlaying) PauseMusicStream(voice->music);
            /* While paused, seek only when the user actually moved the
               playhead instead of reopening decoder state on every UI tick. */
            if (!voice->hasRequestedSourceTime ||
                fabsf(sourceTime - voice->lastRequestedSourceTime) > .025f) {
                SeekMusicStream(voice->music, sourceTime);
                voice->lastRequestedSourceTime = sourceTime;
                voice->hasRequestedSourceTime = true;
            }
        }
    }
    /* Preserve the full requested gain for a single clip (including 10x).
       When multiple clips overlap, reduce the master bus according to their
       summed gains to avoid digital clipping. Smooth the change to prevent
       audible level jumps at track entrances and exits. */
    float targetHeadroom = mixActiveCount > 1 ? 1.f / fmaxf(1.f, mixTotalGain) : 1.f;
    float mixFollow = 1.f - expf(-8.f * fmaxf(0.f, gDt));
    gAudioMixHeadroom += (targetHeadroom - gAudioMixHeadroom) * mixFollow;
    SetMasterVolume(.92f * gAudioMixHeadroom);

    for (int i = 0; i < STELLA_AUDIO_VOICES; i++) {
        StellaAudioVoice *voice = &gAudioVoices[i];
        if (!voice->loaded && !voice->loading && !voice->failed) continue;
        bool clipStillExists = false;
        for (int clipIndex = 0; clipIndex < gTimelineClipCount; clipIndex++) {
            if (StellaAudioHash(gTimelineClips[clipIndex].id) == voice->clipHash &&
                strcmp(gTimelineClips[clipIndex].id, voice->clipId) == 0) {
                clipStillExists = true; break;
            }
        }
        if (!clipStillExists) { AudioVoiceRelease(voice); continue; }
        if (voice->loaded && !active[i] && IsMusicStreamPlaying(voice->music)) PauseMusicStream(voice->music);
        voice->wasActive = active[i] || voice->failed || voice->loading;
    }
#if defined(_WIN32)
    if (audioLockHeld) LeaveCriticalSection(&gAudioStateLock);
#endif
}

static bool AudioPlaybackShutdown(unsigned int workerWaitMs) {
#if defined(_WIN32)
    if (gAudioWorkersReady) {
        InterlockedExchange(&gAudioWorkersStop, 1);
        WakeAllConditionVariable(&gAudioLoadCondition);
        HANDLE workers[2] = {gAudioLoaderThread, gAudioPumpThread};
        if (!workers[0] || !workers[1] ||
            WaitForMultipleObjects(2, workers, TRUE, workerWaitMs) != WAIT_OBJECT_0) {
            /* Keep handles, locks, streams and the device alive while a worker
               may still be inside raylib/miniaudio. The UI retries teardown on
               a later frame rather than freezing the window indefinitely. */
            return false;
        }
        if (gAudioLoaderThread) { CloseHandle(gAudioLoaderThread); gAudioLoaderThread = NULL; }
        if (gAudioPumpThread) { CloseHandle(gAudioPumpThread); gAudioPumpThread = NULL; }
        EnterCriticalSection(&gAudioStateLock);
        AudioCollectLoadResultsLocked();
        for (int i = 0; i < STELLA_AUDIO_VOICES; i++) AudioVoiceRelease(&gAudioVoices[i]);
        if (gAudioReady) CloseAudioDevice();
        LeaveCriticalSection(&gAudioStateLock);
        gAudioWorkersReady = false;
        DeleteCriticalSection(&gAudioLoadLock);
        DeleteCriticalSection(&gAudioStateLock);
    } else
#endif
    {
        for (int i = 0; i < STELLA_AUDIO_VOICES; i++) AudioVoiceRelease(&gAudioVoices[i]);
        if (gAudioReady) CloseAudioDevice();
    }
    gAudioReady = false;
    return true;
}

static bool AudioPlaybackRecoverNow(void) {
    /* Audio device teardown/re-init is serialized on the UI thread. The
       stream workers are stopped and joined before any Music objects or the
       miniaudio device are destroyed. Timeline/video transport is untouched. */
    gAudioDeviceTransition = true;
    if (!AudioPlaybackShutdown(25)) {
        gAudioRecoveryNextAt = GetTime() + .20;
        snprintf(gBackendMessage, sizeof(gBackendMessage),
                 "Waiting for audio streams to release before restarting...");
        gAudioRecoveryPending = true;
        return false;
    }
    gAudioDeviceTransition = false;

    InitAudioDevice();
    gAudioReady = IsAudioDeviceReady();
    if (gAudioReady) {
        gAudioMixHeadroom = 1.f;
        SetMasterVolume(.92f);
#if defined(_WIN32)
        if (!AudioPlaybackStartWorkers())
            snprintf(gBackendMessage, sizeof(gBackendMessage),
                     "Audio output restored; using the synchronous stream fallback");
        else
            snprintf(gBackendMessage, sizeof(gBackendMessage), "Audio output restored; playback resumed");
#else
        snprintf(gBackendMessage, sizeof(gBackendMessage), "Audio output restored; playback resumed");
#endif
        gAudioRecoveryPending = false;
        gAudioRecoveryAttempts = 0;
        gAudioLoadFailureCount = 0;
        return true;
    }

    gAudioRecoveryAttempts++;
    unsigned shift = gAudioRecoveryAttempts > 4 ? 3 : (gAudioRecoveryAttempts - 1);
    double delay = 1.0 * (double)(1u << shift);
    if (delay > 8.0) delay = 8.0;
    gAudioRecoveryNextAt = GetTime() + delay;
    snprintf(gBackendMessage, sizeof(gBackendMessage),
             "Audio output unavailable; retrying automatically (%us)...", (unsigned)delay);
    gAudioRecoveryPending = true;
    return false;
}

static void AudioPlaybackMonitor(void) {
#if defined(_WIN32)
    AudioPollDefaultEndpoint();
#endif
    if (gAudioReady && !IsAudioDeviceReady())
        AudioRequestRecovery("Audio device stopped; restarting the audio engine...");
    if (!gAudioReady && !gAudioRecoveryPending)
        AudioRequestRecovery("Audio output unavailable; retrying automatically...");
    if (gAudioRecoveryPending && GetTime() >= gAudioRecoveryNextAt)
        (void)AudioPlaybackRecoverNow();
}


/* ------------------------------------------------------------------ */
/* UI: top bar                                                         */
/* ------------------------------------------------------------------ */
static float gAppLogoShinePhase = -1.f;
static bool gAppLogoShineWasHovered;

/* ---- editable project title (double-click to rename) ---- */
static void ProjectNameBegin(void) {
    snprintf(gProjectNameDraft, sizeof(gProjectNameDraft), "%s", gProjectName);
    gProjectNameEditing = true;
    gProjectNameSelectAll = true;               /* typing replaces the whole name, like a rename in Explorer */
    gProjectNameCaretT = GetTime();
    while (GetCharPressed() != 0) {}            /* drop anything typed before the field opened */
}
static void ProjectNameFinish(bool apply) {
    if (apply) {
        char *start = gProjectNameDraft;
        while (*start == ' ') start++;
        size_t n = strlen(start);
        while (n > 0 && start[n - 1] == ' ') start[--n] = 0;
        if (n > 0) snprintf(gProjectName, sizeof(gProjectName), "%s", start);   /* an empty name keeps the old one */
    }
    gProjectNameEditing = false;
    gProjectNameSelectAll = false;
}
static void ProjectNameEraseLast(void) {
    size_t n = strlen(gProjectNameDraft);
    if (n == 0) return;
    while (n > 1 && ((unsigned char)gProjectNameDraft[n - 1] & 0xC0) == 0x80) n--;   /* whole UTF-8 character */
    gProjectNameDraft[n - 1] = 0;
}
static void ProjectNameAppend(const char *text) {
    if (gProjectNameSelectAll) { gProjectNameDraft[0] = 0; gProjectNameSelectAll = false; }
    size_t n = strlen(gProjectNameDraft), add = strlen(text);
    if (n + add >= 60 || n + add >= sizeof(gProjectNameDraft)) return;
    memcpy(gProjectNameDraft + n, text, add + 1);
}
static void ProjectNameUpdateInput(bool over) {
    if (!gProjectNameEditing) return;
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) { ProjectNameFinish(true); return; }
    if (IsKeyPressed(KEY_ESCAPE)) { ProjectNameFinish(false); return; }
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !over) { ProjectNameFinish(true); return; }
    bool typed = false;
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    if (ctrl && IsKeyPressed(KEY_A)) { gProjectNameSelectAll = true; typed = true; }
    if (ctrl && IsKeyPressed(KEY_V)) {
        const char *clip = GetClipboardText();
        if (clip) {
            char line[64]; size_t n = 0;
            while (clip[n] && clip[n] != '\r' && clip[n] != '\n' && n < sizeof(line) - 1) { line[n] = clip[n]; n++; }
            line[n] = 0;
            ProjectNameAppend(line); typed = true;
        }
    }
    int ch;
    while ((ch = GetCharPressed()) != 0) {
        if (ch < 32 || ch == 127 || ctrl) continue;
        int bytes = 0; const char *utf8 = CodepointToUTF8(ch, &bytes);
        char one[8] = {0}; memcpy(one, utf8, (size_t)(bytes > 0 && bytes < 8 ? bytes : 0));
        ProjectNameAppend(one); typed = true;
    }
    /* Backspace with hold-to-repeat */
    double now = GetTime();
    if (IsKeyPressed(KEY_BACKSPACE)) {
        if (gProjectNameSelectAll) { gProjectNameDraft[0] = 0; gProjectNameSelectAll = false; }
        else ProjectNameEraseLast();
        gProjectNameBackspaceAt = now + .4; typed = true;
    } else if (IsKeyDown(KEY_BACKSPACE) && now >= gProjectNameBackspaceAt) {
        ProjectNameEraseLast(); gProjectNameBackspaceAt = now + .035; typed = true;
    }
    if (typed) gProjectNameCaretT = now;
}
/* Fit `text` into maxW. Display: cut the end with "...". Editing: keep the tail so the caret stays visible. */
static const char *ProjectNameFit(const char *text, float size, float maxW, bool keepTail) {
    static char out[160];
    snprintf(out, sizeof(out), "%s", text);
    if (TxtW(0, out, size) <= maxW) return out;
    if (keepTail) {
        const char *p = text;
        while (*p && TxtW(0, p, size) > maxW) { p++; while (((unsigned char)*p & 0xC0) == 0x80) p++; }
        snprintf(out, sizeof(out), "%s", p);
        return out;
    }
    size_t n = strlen(out);
    while (n > 1) {
        n--; while (n > 0 && ((unsigned char)out[n] & 0xC0) == 0x80) n--;
        out[n] = 0;
        char cand[170]; snprintf(cand, sizeof(cand), "%s...", out);
        if (TxtW(0, cand, size) <= maxW) { snprintf(out, sizeof(out), "%s", cand); break; }
    }
    return out;
}

/* Top-bar status is a transient hint, not a permanent extra label. Sanitize backend
   strings before handing them to Clay so embedded control bytes/newlines cannot paint
   stray glyphs beside Export. Keep the full message in gBackendMessage for the owning UI. */
static bool TopBarBackendStatus(char *out, size_t capacity) {
    static char observed[sizeof(gBackendMessage)];
    static double changedAt;
    if (!out || capacity < 2) return false;
    out[0] = 0;
    if (!gBackendMessage[0]) {
        observed[0] = 0;
        changedAt = 0.0;
        return false;
    }
    if (strcmp(observed, gBackendMessage) != 0) {
        snprintf(observed, sizeof(observed), "%s", gBackendMessage);
        changedAt = GetTime();
    }
    if (GetTime() - changedAt > 4.5) return false;

    size_t used = 0;
    bool pendingSpace = false;
    int visibleGlyphs = 0;
    const unsigned char *p = (const unsigned char *)gBackendMessage;
    while (*p && used + 1 < capacity) {
        unsigned char c = *p++;
        if (c < 0x20 || c == 0x7f) {
            if (used) pendingSpace = true;
            continue;
        }
        if (pendingSpace && used + 1 < capacity) {
            out[used++] = ' ';
            pendingSpace = false;
        }
        out[used++] = (char)c;
        if ((c & 0xC0u) != 0x80u) visibleGlyphs++;
    }
    while (used && out[used - 1] == ' ') used--;
    out[used] = 0;
    /* A single stray character (the persistent “C” seen beside Export) is not a
       useful status. Real status messages are descriptive and have several glyphs. */
    return visibleGlyphs >= 3;
}

static void TopBar(void) {
    Clay_ElementId logoId = CLAY_ID("Logo");
    bool logoHovered = Clay_PointerOver(logoId);
    if (!logoHovered) {
        gAppLogoShineWasHovered = false;
        gAppLogoShinePhase = -1.f;
    } else {
        if (!gAppLogoShineWasHovered) gAppLogoShinePhase = 0.f;
        if (gAppLogoShinePhase >= 0.f) {
            gAppLogoShinePhase += fmaxf(0.f, gDt) * 1.9f;
            if (gAppLogoShinePhase >= 1.f) gAppLogoShinePhase = -1.f;
        }
        gAppLogoShineWasHovered = true;
    }
    CLAY(CLAY_ID("TopBar"), {.layout = {.sizing = {GROW, FIX(48)}, .padding = {20, 20, 0, 0}, .childAlignment = AL_Y},
                             .backgroundColor = RGB(17, 18, 20)}) {
        CLAY(CLAY_ID("LeftCluster"), {.layout = {.sizing = {FIX(328), FIT}, .childAlignment = AL_Y}}) {
            CLAY(logoId, {.layout = {.sizing = {FIX(37.4f), FIX(37.4f)}},
                          .custom = {.customData = NC(K_APP_LOGO, C_TEXT, C_TEXT, C_CARD, gAppLogoShinePhase, 0, 0)}}) {}
            GAPX(14)
            Tx("Stella", 18.7f, C_TEXT, 0);
            GAPX(40)
            Clay_ElementId nameId = CLAY_ID("ProjectName");
            ProjectNameUpdateInput(Clay_PointerOver(nameId));
            Bs nameState = Interact(nameId);
            if (!gProjectNameEditing && nameState.clicked) {
                double now = GetTime();
                if (now - gProjectNameClickT < .38) { ProjectNameBegin(); gProjectNameClickT = 0.0; }
                else gProjectNameClickT = now;
            }
            if (gProjectNameEditing) {
                static char shown[160];
                snprintf(shown, sizeof(shown), "%s", ProjectNameFit(gProjectNameDraft, 16.9f, 136.f, true));
                bool caretOn = fmod(GetTime() - gProjectNameCaretT, 1.0) < .55;
                CLAY(nameId, {.layout = {.sizing = {FIX(160), FIX(32)}, .padding = {10, 8, 0, 0}, .childGap = 1, .childAlignment = AL_Y},
                              .backgroundColor = RGB(27, 28, 33), .cornerRadius = CLAY_CORNER_RADIUS(9),
                              .border = {.color = RGB(84, 87, 97), .width = CLAY_BORDER_OUTSIDE(1)}}) {
                    CLAY_AUTO_ID({.layout = {.sizing = {FIT, FIT}},
                                  .backgroundColor = gProjectNameSelectAll ? (Clay_Color){70, 120, 230, 120} : (Clay_Color){0, 0, 0, 0}}) {
                        Tx(shown, 16.9f, C_TEXT, 1);
                    }
                    CLAY_AUTO_ID({.layout = {.sizing = {FIX(2), FIX(18)}},
                                  .backgroundColor = (caretOn && !gProjectNameSelectAll) ? C_TEXT : (Clay_Color){0, 0, 0, 0},
                                  .cornerRadius = CLAY_CORNER_RADIUS(1)}) {}
                }
            } else {
                static char shown[160];
                snprintf(shown, sizeof(shown), "%s", ProjectNameFit(gProjectName, 16.9f, 170.f, false));
                CLAY(nameId, {.layout = {.sizing = {FIT, FIX(32)}, .childAlignment = AL_Y}}) {
                    Tx(shown, 16.9f, Mix(C_DIM, C_TEXT, nameState.hover * .6f), 0);
                }
            }
        }
        Clay_ElementId ex = CLAY_ID("Export");
        Bs b = Interact(ex);
        if (b.clicked) PlutoRequestExport();
        CLAY(ex, {.layout = {.sizing = {FIT, FIX(32)}, .padding = {12, 14, 0, 0}, .childGap = 8, .childAlignment = AL_Y},
                  .cornerRadius = CLAY_CORNER_RADIUS(9), .custom = {.customData = RaisedBtn(b, 9)}}) {
            Icon(I_EXPORT, 14, RGB(250, 250, 252));
            Tx("Export", 14, RGB(250, 250, 252), 1);
        }
        char status[sizeof(gBackendMessage)];
        if (TopBarBackendStatus(status, sizeof(status))) {
            GAPX(10)
            bool statusTruncated = false;
            while (strlen(status) > 3 && TxtW(0, status, 12.f) > 264.f) {
                size_t n = strlen(status) - 1;
                while (n > 0 && ((unsigned char)status[n] & 0xC0) == 0x80) n--;
                status[n] = 0;
                statusTruncated = true;
            }
            if (statusTruncated) strcat(status, "...");
            CLAY(CLAY_ID("BackendStatus"), {.layout = {.sizing = {FIX(300), FIT}},
                                             .clip = {.horizontal = true}}) {
                Tx(status, 12, C_MUTED, 0);
            }
        }
        HSPACE
        WindowButton("WindowMinimize", I_MINIMIZE);
        WindowButton("WindowMaximize", I_MAXIMIZE);
        WindowButton("WindowClose", I_CLOSE);
    }
}


#include "left_panel.h"
#include "center_panel.h"
#include "right_panel.h"
#include "timeline.h"
#include "speed_ramp.h"
#include "export_panel.h"

static void DrawRecoveryPrompt(void) {
    if (!gStellaRecoveryPromptOpen) return;

    /* Centered alert: bold title, two centered lines + a dim hint, and two equal buttons
       (translucent grey Discard, white Restore session). Proportions follow the 809x543 reference. */
    const float sw = (float)GetScreenWidth(), sh = (float)GetScreenHeight();
    float scale = fminf(1.f, fminf((sw - 36.f) / 440.f, (sh - 36.f) / 295.f));
    scale = fmaxf(.72f, scale);
    const float width = fminf(440.f * scale, sw - 24.f);
    const float height = fminf(295.f * scale, sh - 24.f);
    Rectangle card = {roundf((sw - width) * .5f), roundf((sh - height) * .5f), width, height};
    Vector2 mouse = (GetMousePosition)();

    FillRR((Rectangle){0, 0, sw, sh}, 0.f, (Color){0, 0, 0, 150});
    FillRR((Rectangle){card.x - 3.f * scale, card.y + 6.f * scale, card.width + 6.f * scale, card.height}, 18.f * scale,
           (Color){0, 0, 0, 110});
    GradRR(card, 16.f * scale, (Color){34, 34, 36, 255}, (Color){28, 28, 30, 255});
    StrokeRR(card, 16.f * scale, 1.f, (Color){58, 59, 63, 255});

    float cx = card.x + width * .5f;
    const char *title = "Restore previous session?";
    float titleSize = 24.15f * scale;
    TxtAt(1, title, cx - TxtW(1, title, titleSize) * .5f, card.y + height * .075f, titleSize, (Color){236, 236, 238, 255});

    const char *line1 = "Stella found an autosaved project from your";
    const char *line2 = "previous session.";
    const char *hint1 = "Media files must still be available at their";
    const char *hint2 = "original locations.";
    float bodySize = 17.25f * scale, hintSize = 15.525f * scale;
    float line1Y = card.y + height * .315f;
    TxtAt(0, line1, cx - TxtW(0, line1, bodySize) * .5f, line1Y, bodySize, (Color){226, 226, 229, 255});
    TxtAt(0, line2, cx - TxtW(0, line2, bodySize) * .5f, line1Y + 25.3f * scale, bodySize, (Color){226, 226, 229, 255});
    float hintY = card.y + height * .535f;
    TxtAt(0, hint1, cx - TxtW(0, hint1, hintSize) * .5f, hintY, hintSize, (Color){142, 143, 149, 255});
    TxtAt(0, hint2, cx - TxtW(0, hint2, hintSize) * .5f, hintY + 19.f * scale, hintSize, (Color){142, 143, 149, 255});

    const float margin = width * .055f, gap = width * .027f;
    const float btnH = height * .127f;
    const float buttonY = card.y + height * .78f;
    const float btnW = (width - 2.f * margin - gap) * .5f;

    if (gStellaRecoveryPromptStatus[0]) {
        char statusLine[192];
        PlutoWhisperFitLabel(statusLine, sizeof(statusLine), gStellaRecoveryPromptStatus,
                             card.width - 2.f * margin, 13.8f * scale);
        TxtAt(0, statusLine, card.x + margin, buttonY - 25.3f * scale, 13.8f * scale, (Color){224, 157, 137, 255});
    }

    Rectangle discard = {card.x + margin, buttonY, btnW, btnH};
    Rectangle restore = {discard.x + btnW + gap, buttonY, btnW, btnH};
    bool discardHover = CheckCollisionPointRec(mouse, discard);
    bool restoreHover = CheckCollisionPointRec(mouse, restore);
    if (discardHover || restoreHover) gHand = true;

    float cr = 10.f * scale;
    FillRR(discard, cr, discardHover ? (Color){82, 83, 87, 255} : (Color){72, 73, 77, 255});
    StrokeRR(discard, cr, 1.f, (Color){92, 93, 98, 255});
    FillRR(restore, cr, restoreHover ? (Color){255, 255, 255, 255} : (Color){246, 246, 248, 255});

    const char *discardText = "Discard";
    const char *restoreText = "Restore session";
    float fs = 19.55f * scale;
    float textY = buttonY + (btnH - fs) * .5f - 2.f * scale;
    TxtAt(0, discardText, discard.x + (discard.width - TxtW(0, discardText, fs)) * .5f, textY, fs, (Color){190, 191, 195, 255});
    TxtAt(0, restoreText, restore.x + (restore.width - TxtW(0, restoreText, fs)) * .5f, textY, fs, (Color){18, 18, 20, 255});

    if ((IsMouseButtonPressed)(MOUSE_BUTTON_LEFT)) {
        if (restoreHover) (void)PlutoAutosaveResolveRecovery(true);
        else if (discardHover) (void)PlutoAutosaveResolveRecovery(false);
    }
}

/* ------------------------------------------------------------------ */
/* frame                                                               */
/* ------------------------------------------------------------------ */
static Clay_RenderCommandArray BuildUI(void) {
    gClayAutoId = 0;
    gFbN = 0;
    TickState();
    UpdateSplits();
    UpdateInspScroll();
    Clay_BeginLayout();
    CLAY(CLAY_ID("Root"), {.layout = {COLM, .sizing = {GROW, GROW}}, .backgroundColor = C_BG}) {
        TopBar();
        CLAY(CLAY_ID("Body"), {.layout = {COLM, .sizing = {GROW, GROW}, .padding = {8, 8, 0, 12}}}) {
            CLAY_AUTO_ID({.layout = {.sizing = {GROW, CLAY_SIZING_FIXED(10)}}}) {}
            CLAY(CLAY_ID("Main"), {.layout = {.sizing = {GROW, GROW}}}) {
                LeftPanel();
                Splitter(0);
                CenterPanel();
                Splitter(1);
                RightPanel();
            }
            Splitter(2);
            CLAY(CLAY_ID("TimelineRow"), {.layout = {.sizing = {GROW, CLAY_SIZING_FIXED(gTimeH)}}}) {
                Timeline();
                SpeedRampPanel();
            }
            if (STELLA_GRAPH_EDITOR_ENABLED && gCurveEditorOpen && gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount) {
                Clay_ElementId curveSplitId = CLAY_ID("CurveDockResize");
                Bs curveSplitState = Interact(curveSplitId);
                float curveSplitHover = Anim(curveSplitId.id,
                    curveSplitState.hover > .01f || gSplit == 4 ? 1.f : 0.f, 22.f);
                CLAY(curveSplitId, {.layout = {.sizing = {GROW, FIX(8)}},
                    .custom = {.customData = NC(K_SPLIT, C_ACCENT, C_ACCENT, C_ACCENT, curveSplitHover, 0.f, 0)}}) {}
                CLAY(CLAY_ID("GraphDock"), {.layout = {.sizing = {GROW, CLAY_SIZING_FIXED(gCurveDockHeight)}},
                    .backgroundColor = C_PANEL,
                    .cornerRadius = CLAY_CORNER_RADIUS(14),
                    .border = {.color = C_PBORDER, .width = CLAY_BORDER_OUTSIDE(1)}}) {}
            }
        }
    }
    return Clay_EndLayout();
}

/* unitsPerEm / (hhea ascender - descender) of a TTF.
   raylib/stb size a font so that (ascender - descender) == fontSize, so the real em height
   is fontSize * this ratio; Segoe UI gives 0.752, Inter 0.826, DejaVu 0.86 ... */
static float FontEmRatio(const char *path) {
    int n = 0;
    unsigned char *d = LoadFileData(path, &n);
    float k = 0.f;
    if (d && n > 64) {
#define BE16(p) ((unsigned)(((p)[0] << 8) | (p)[1]))
        int nt = (int)BE16(d + 4);
        unsigned upm = 0; int asc = 0, desc = 0;
        for (int i = 0; i < nt && 12 + 16 * (i + 1) <= n; i++) {
            unsigned char *rec = d + 12 + 16 * i;
            unsigned off = ((unsigned)rec[8] << 24) | ((unsigned)rec[9] << 16) | ((unsigned)rec[10] << 8) | (unsigned)rec[11];
            if ((long long)off + 20 > n) continue;
            if (memcmp(rec, "head", 4) == 0) upm = BE16(d + off + 18);
            else if (memcmp(rec, "hhea", 4) == 0) { asc = (short)BE16(d + off + 4); desc = (short)BE16(d + off + 6); }
        }
#undef BE16
        if (upm && asc - desc > 0) k = (float)upm / (float)(asc - desc);
    }
    if (d) UnloadFileData(d);
    return k;
}

/* pick the first existing font file; atlases are rasterised lazily per exact pixel size */
static bool FindFont(const char **paths, int n, int slot) {
    for (int i = 0; i < n; i++) {
        if (FileExists(paths[i])) {
            /* every size in this file was tuned on Segoe UI (ratio 0.752); keep the same em for any other font */
            float er = FontEmRatio(paths[i]);
            gFK[slot] = (er > 0.3f && er < 1.3f) ? 0.752f / er : 1.f;
            strncpy(gFontPath[slot], paths[i], sizeof(gFontPath[slot]) - 1);
            gFontPath[slot][sizeof(gFontPath[slot]) - 1] = 0;
            gFontOK[slot] = true;
            return true;
        }
    }
    gFK[slot] = 1.f;
    return false;
}

#ifdef _WIN32
static LRESULT CALLBACK PlutoWindowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_DEVICECHANGE) {
        gAudioDeviceChangePending = true;
        gAudioEndpointPollAt = 0.0;
    }
    if (msg == WM_NCHITTEST && gPreviousWndProc) {
        LRESULT base = CallWindowProc(gPreviousWndProc, hwnd, msg, wParam, lParam);
        if (base != HTCLIENT) return base;

        POINT p = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ScreenToClient(hwnd, &p);
        RECT r; GetClientRect(hwnd, &r);

        if (!IsZoomed(hwnd)) {
            const int edge = 7;
            bool left = p.x < edge, right = p.x >= r.right - edge;
            bool top = p.y < edge, bottom = p.y >= r.bottom - edge;
            if (top && left) return HTTOPLEFT;
            if (top && right) return HTTOPRIGHT;
            if (bottom && left) return HTBOTTOMLEFT;
            if (bottom && right) return HTBOTTOMRIGHT;
            if (left) return HTLEFT;
            if (right) return HTRIGHT;
            if (top) return HTTOP;
            if (bottom) return HTBOTTOM;
        }

        /* The empty middle of the custom top bar behaves like a normal title bar. */
        /* While the export drawer is up its header sits in the caption strip; it must receive the click. */
        if (gExportPanelOpen || gExportPanelT > .02f) return HTCLIENT;
        if (p.y >= 7 && p.y < 50 && p.x >= 450 && p.x < r.right - 132) return HTCAPTION;
        return HTCLIENT;
    }
    return gPreviousWndProc ? CallWindowProc(gPreviousWndProc, hwnd, msg, wParam, lParam)
                            : DefWindowProc(hwnd, msg, wParam, lParam);
}
#endif

#ifdef _WIN32
/* The old zero-copy crash guard is gone. It dropped zero_copy_active.marker at start and, if
   the app was ever closed without a clean exit (stopped from an IDE, killed, crashed), wrote
   zero_copy_disabled.flag and switched zero-copy off on the next launch. Now we create nothing,
   read nothing, and only clean up leftover files from older builds. Set
   STELLA_DISABLE_WGPU_GL_INTEROP=1 yourself if you ever want the readback path. */
static void ZeroCopyGuardBegin(void) {
    char dir[MAX_PATH], path[MAX_PATH];
    DWORD n = GetModuleFileNameA(NULL, dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
    char *slash = strrchr(dir, '\\');
    if (!slash) return;
    slash[1] = 0;
    snprintf(path, sizeof(path), "%szero_copy_disabled.flag", dir);  DeleteFileA(path);
    snprintf(path, sizeof(path), "%szero_copy_active.marker", dir);  DeleteFileA(path);
}
static void ZeroCopyGuardEnd(void) {}
#else
static void ZeroCopyGuardBegin(void) {}
static void ZeroCopyGuardEnd(void) {}
#endif

#ifdef _WIN32
/* Ask the Windows compositor to round the outer edge of the undecorated app
   window. Resolve DwmSetWindowAttribute dynamically so this remains compatible
   with Windows SDKs that predate DWMWA_WINDOW_CORNER_PREFERENCE. */
static void ApplyNativeWindowCorners(HWND hwnd) {
    if (!hwnd) return;
    HMODULE dwm = GetModuleHandleA("dwmapi.dll");
    if (!dwm) dwm = LoadLibraryA("dwmapi.dll");
    if (!dwm) return;
    typedef HRESULT (WINAPI *DwmSetWindowAttributeFn)(HWND, DWORD, LPCVOID, DWORD);
    DwmSetWindowAttributeFn setAttribute = (DwmSetWindowAttributeFn)(uintptr_t)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (!setAttribute) return;
    const DWORD DWMWA_WINDOW_CORNER_PREFERENCE_VALUE = 33;
    const DWORD DWMWCP_ROUND_VALUE = 2;
    DWORD preference = DWMWCP_ROUND_VALUE;
    (void)setAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE_VALUE, &preference, sizeof(preference));
}
#endif

int main(void) {
#ifdef _WIN32
    /* Prevent Windows bitmap-scaling the UI on scaled displays. */
    SetProcessDPIAware();
#endif
    /* MSAA stays on by default for smoother UI edges. Set STELLA_NO_MSAA=1 to test whether the
       multisampled pixel format is what stops WGPU/OpenGL zero-copy preview sharing. */
    unsigned int windowFlags = FLAG_WINDOW_RESIZABLE | FLAG_WINDOW_UNDECORATED | FLAG_VSYNC_HINT | FLAG_WINDOW_HIGHDPI;
    if (!getenv("STELLA_NO_MSAA")) windowFlags |= FLAG_MSAA_4X_HINT;
    ZeroCopyGuardBegin();
    SetConfigFlags(windowFlags);
    InitWindow(1600, 967, "Stella");   /* borderless custom title bar; 967 px tall => Transform fits */
    SetExitKey(KEY_NULL);              /* Escape closes drawers, not the app */
#if defined(_WIN32)
    HRESULT audioComResult = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    gAudioComAvailable = SUCCEEDED(audioComResult) || audioComResult == RPC_E_CHANGED_MODE;
    gAudioComNeedsUninitialize = SUCCEEDED(audioComResult);
#endif
    InitAudioDevice();
    gAudioReady = IsAudioDeviceReady();
    if (gAudioReady) {
        SetMasterVolume(.92f);
#if defined(_WIN32)
        if (!AudioPlaybackStartWorkers())
            snprintf(gBackendMessage, sizeof(gBackendMessage), "Audio background workers unavailable; using synchronous audio fallback");
#endif
    } else {
        snprintf(gBackendMessage, sizeof(gBackendMessage), "Audio output unavailable; retrying automatically...");
        AudioRequestRecovery("Audio output unavailable; retrying automatically...");
    }
#if defined(_WIN32)
    AudioCaptureInitialEndpoint();
#endif
    Vector2 dpiScale = GetWindowScaleDPI();
    gDpiScale = fmaxf(1.f, fminf(3.f, fmaxf(dpiScale.x, dpiScale.y)));
    LoadUiIcons();
    PlutoEnumerateSystemFonts();
    LoadKnobTexture();
    if (PlutoBackendLoad()) {
#ifdef _WIN32
        if (!PlutoBackendShareHostGLContext())
            OutputDebugStringA("Stella: WGPU/OpenGL sharing unavailable; preview will use async readback\n");
#endif
        PlutoTimelineCall("{\"command\":\"timeline_get\"}");
        PlutoAutosaveOfferRecovery();
    }
    SetWindowMinSize(1180, 720);
#ifdef _WIN32
    HWND hwnd = (HWND)GetWindowHandle();
    if (hwnd) {
        ApplyNativeWindowCorners(hwnd);
        HICON appIcon = (HICON)LoadImageA(GetModuleHandleA(NULL), MAKEINTRESOURCEA(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
        if (appIcon) {
            SendMessageA(hwnd, WM_SETICON, ICON_BIG, (LPARAM)appIcon);
            SendMessageA(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)appIcon);
        }
        gPreviousWndProc = (WNDPROC)(LONG_PTR)GetWindowLongPtr(hwnd, GWLP_WNDPROC);
        if (gPreviousWndProc) SetWindowLongPtr(hwnd, GWLP_WNDPROC, (LONG_PTR)PlutoWindowProc);
    }
#endif

    const char *reg[] = {"resources/Inter-Regular.ttf", "Inter-Regular.ttf", "C:/Windows/Fonts/segoeui.ttf",
                         "/System/Library/Fonts/Supplemental/Arial.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                         "/usr/share/fonts/TTF/DejaVuSans.ttf"};
    const char *medium[] = {"resources/Inter-Medium.ttf", "Inter-Medium.ttf", "C:/Windows/Fonts/seguisb.ttf",
                            "C:/Windows/Fonts/segoeuisl.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf",
                            "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
                            "/usr/share/fonts/TTF/DejaVuSans.ttf"};
    const char *semiBold[] = {"resources/Inter-SemiBold.ttf", "Inter-SemiBold.ttf", "C:/Windows/Fonts/segoeuisb.ttf",
                          "C:/Windows/Fonts/seguisb.ttf", "C:/Windows/Fonts/segoeuib.ttf",
                          "/System/Library/Fonts/Supplemental/Arial Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
                          "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"};
    gFcpN = 0;
    for (int c = 32; c < 127; c++) gFcps[gFcpN++] = c;
    gFcps[gFcpN++] = 0xB0; gFcps[gFcpN++] = 0xD7; gFcps[gFcpN++] = 0xB7; gFcps[gFcpN++] = 0x2026;
    bool okR = FindFont(reg, 6, 0);
    bool okM = FindFont(medium, 7, 1);
    bool okSB = FindFont(semiBold, 8, 2);
    if (!okM && okR) {
        strcpy(gFontPath[1], gFontPath[0]);
        gFontOK[1] = true;
        gFK[1] = gFK[0];
    }
    if (!okSB && (okM || okR)) {
        int source = okM ? 1 : 0;
        strcpy(gFontPath[2], gFontPath[source]);
        gFontOK[2] = true;
        gFK[2] = gFK[source];
    }

    /* Title typography has its own small, cross-platform font set. Keep the
       existing three UI weights untouched; title slots are 3..6 regular and
       7..10 bold so inspector typography never changes the application UI. */
    if (okR) { strcpy(gFontPath[3], gFontPath[0]); gFontOK[3] = true; gFK[3] = gFK[0]; }
    if (okSB) { strcpy(gFontPath[7], gFontPath[2]); gFontOK[7] = true; gFK[7] = gFK[2]; }
    const char *arialRegular[] = {
        "C:/Windows/Fonts/arial.ttf", "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/usr/share/fonts/truetype/msttcorefonts/Arial.ttf",
        "/usr/share/fonts/truetype/liberation2/LiberationSans-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    };
    const char *arialBold[] = {
        "C:/Windows/Fonts/arialbd.ttf", "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
        "/usr/share/fonts/truetype/msttcorefonts/Arial_Bold.ttf",
        "/usr/share/fonts/truetype/liberation2/LiberationSans-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
    };
    const char *georgiaRegular[] = {
        "C:/Windows/Fonts/georgia.ttf", "/System/Library/Fonts/Supplemental/Georgia.ttf",
        "/usr/share/fonts/truetype/msttcorefonts/Georgia.ttf",
        "/usr/share/fonts/truetype/liberation2/LiberationSerif-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSerif.ttf"
    };
    const char *georgiaBold[] = {
        "C:/Windows/Fonts/georgiab.ttf", "/System/Library/Fonts/Supplemental/Georgia Bold.ttf",
        "/usr/share/fonts/truetype/msttcorefonts/Georgia_Bold.ttf",
        "/usr/share/fonts/truetype/liberation2/LiberationSerif-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf"
    };
    const char *monoRegular[] = {
        "C:/Windows/Fonts/consola.ttf", "/System/Library/Fonts/Supplemental/Courier New.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf",
        "/usr/share/fonts/truetype/liberation2/LiberationMono-Regular.ttf"
    };
    const char *monoBold[] = {
        "C:/Windows/Fonts/consolab.ttf", "/System/Library/Fonts/Supplemental/Courier New Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf",
        "/usr/share/fonts/truetype/liberation2/LiberationMono-Bold.ttf"
    };
    FindFont(arialRegular, (int)(sizeof(arialRegular) / sizeof(arialRegular[0])), 4);
    FindFont(georgiaRegular, (int)(sizeof(georgiaRegular) / sizeof(georgiaRegular[0])), 5);
    FindFont(monoRegular, (int)(sizeof(monoRegular) / sizeof(monoRegular[0])), 6);
    FindFont(arialBold, (int)(sizeof(arialBold) / sizeof(arialBold[0])), 8);
    FindFont(georgiaBold, (int)(sizeof(georgiaBold) / sizeof(georgiaBold[0])), 9);
    FindFont(monoBold, (int)(sizeof(monoBold) / sizeof(monoBold[0])), 10);
    for (int i = 0; i < 4; i++) {
        int regularSlot = 3 + i, boldSlot = 7 + i;
        if (!gFontOK[regularSlot]) {
            int source = gFontOK[3] ? 3 : 0;
            strcpy(gFontPath[regularSlot], gFontPath[source]);
            gFontOK[regularSlot] = gFontOK[source];
            gFK[regularSlot] = gFK[source];
        }
        if (!gFontOK[boldSlot]) {
            int source = gFontOK[7] ? 7 : (gFontOK[regularSlot] ? regularSlot : 0);
            strcpy(gFontPath[boldSlot], gFontPath[source]);
            gFontOK[boldSlot] = gFontOK[source];
            gFK[boldSlot] = gFK[source];
        }
    }

    for (int i = 0; i < NSL; i++) gSl[i] = gSlT[i] = SlDefault(i);

    uint64_t mem = Clay_MinMemorySize();
    Clay_Arena arena = Clay_CreateArenaWithCapacityAndMemory(mem, malloc(mem));
    Clay_Initialize(arena, (Clay_Dimensions){(float)GetScreenWidth(), (float)GetScreenHeight()}, (Clay_ErrorHandler){OnClayError, 0});
    Clay_SetMeasureTextFunction(MeasureTxt, NULL);

    int observedPreviewRes = gPreviewRes;
    int observedPreviewFps = gPreviewFps;
    float observedPlayhead = gPlayhead;
    float navigationRepeat = 0.f;
    bool transportWasPlaying = gTimelinePlaying;
    double transportLastTickAt = GetTime();
    int previousWindowPowerState = -1; /* 0 foreground, 1 unfocused, 2 minimized */
    while (!WindowShouldClose() && !gWantQuit) {
        /* Do not let an unfocused editor render at the monitor's full refresh rate.
           A minimized window is handled below without rebuilding or drawing the UI. */
        const bool windowMinimized = IsWindowState(FLAG_WINDOW_MINIMIZED);
        const bool windowFocused = IsWindowFocused();
        const int windowPowerState = windowMinimized ? 2 : (windowFocused ? 0 : 1);
        if (windowPowerState != previousWindowPowerState) {
            if (windowPowerState == 0) SetTargetFPS(0);  /* foreground: keep VSync behaviour */
            else if (windowPowerState == 1) SetTargetFPS(15); /* background: low refresh */
            else SetTargetFPS(10); /* minimized: maintenance/event-pump only */
            previousWindowPowerState = windowPowerState;
            if (windowPowerState == 0) {
                /* Rebuild the preview after a long background/minimized interval. */
                gPreviewDirty = true;
                gPreviewDebounce = 1.f;
            }
        }

        gDt = GetFrameTime(); if (gDt > 0.05f) gDt = 0.05f;
        /* Block until the drawer has fully faded out, so the click that closes it can't land underneath. */
        {
            static bool exportHoldGuard;
            bool panelBlocking = gExportPanelOpen || gExportPanelT > .02f || gStellaRecoveryPromptOpen ||
                                 gSubtitleTranscribePopupOpen || gTextFontMenuOpen;
            bool realDown = (IsMouseButtonDown)(MOUSE_BUTTON_LEFT);
            /* A button still held from a click inside the drawer must not become a drag/press behind it
               once the drawer finishes fading out; keep blocking until that button is released. */
            if (panelBlocking && realDown) exportHoldGuard = true;
            else if (!realDown) exportHoldGuard = false;
            gMouseBlocked = panelBlocking || exportHoldGuard;
            gKeyboardBlocked = gStellaRecoveryPromptOpen || gSubtitleTranscribePopupOpen || gTextFontMenuOpen;
        }
        UpdateExportPanel();
        if (gPreviewRes != observedPreviewRes) {
            observedPreviewRes = gPreviewRes;
            gPreviewDirty = true;
            gPreviewDebounce = 1.f;
        }
        if (gPreviewFps != observedPreviewFps) {
            observedPreviewFps = gPreviewFps;
            gPreviewLastSubmittedFrame = -1;
            gPreviewDisplayedAt = -1.f;
            gPreviewDirty = true;
        }
        if (fabsf(gPlayhead - observedPlayhead) > 0.0001f) {
            observedPlayhead = gPlayhead;
            if (!gTimelinePropertyEditOpen && gEditValueId == 0 && gKeyframeDragClip < 0 &&
                !gValueDragging && !gRotDrag && !gSlDrag[0] && !gTextInputFocused) {
                if (!PlutoTimelineHydrateInspectorAt(gPlayhead)) PlutoApplyKeyframeValues();
            }
            if (!gTimelinePlaying && !gTimelineScrubbing) {
                gPreviewDirty = true;
                gPreviewDebounce = 1.f;
            }
        }
        bool textEntryOwnsKeyboard = !gSubtitleTranscribePopupOpen && !gTextFontMenuOpen &&
                                     StellaKeyboardInputCaptured();
        /* Nothing owns the keyboard: discard queued characters so they can't leak into a field opened later. */
        if (!textEntryOwnsKeyboard) while (GetCharPressed() != 0) {}
        if (IsKeyPressed(KEY_SPACE) && gEditValueId == 0 && !textEntryOwnsKeyboard) PlutoTogglePlayback();
        if (!textEntryOwnsKeyboard && IsKeyPressed(KEY_F3)) gPerfOverlay = !gPerfOverlay;
        gCtrlDown = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        gShiftDown = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        bool altDown = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);
        if (gEditValueId == 0 && !textEntryOwnsKeyboard) {
            if (gCtrlDown && IsKeyPressed(KEY_Z)) TimelineHistoryAction(gShiftDown);
            else if (gCtrlDown && IsKeyPressed(KEY_Y)) TimelineHistoryAction(true);
            else if (!gCtrlDown && !altDown) {
                if (IsKeyPressed(KEY_V)) StellaSetTimelineTool(0);
                if (IsKeyPressed(KEY_H)) StellaSetTimelineTool(1);
                if (IsKeyPressed(KEY_C)) StellaSetTimelineTool(2);
                if (IsKeyPressed(KEY_T)) { StellaSetTimelineTool(3); gRightTab = 3; }
                if (IsKeyPressed(KEY_P)) StellaSetTimelineTool(4);
                if (IsKeyPressed(KEY_S)) PlutoTimelineSnap(!gTimelineSnap);
            }
        }
        if (gEditValueId == 0 && !textEntryOwnsKeyboard &&
            gShiftDown && !gCtrlDown && !altDown && IsKeyPressed(KEY_Q) &&
            gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount) {
            PlutoTimelineEndPropertyEdit();
            if (PlutoTimelineAddKeyframe(gPlayhead)) {
                gSelectedKeyframeClip = gTimelineSelected;
                gSelectedKeyframeTime = gPlayhead;
                TimelineCurveGraphRangeInvalidate();
            }
        }
        bool kPressed = IsKeyPressed(KEY_K);
        bool kShift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        if (gEditValueId == 0 && !textEntryOwnsKeyboard && !gTimelinePlaying && kPressed) {
            /* K cuts only the selected clip (and its linked AV partner, if any).
               Shift+K is the explicit all-layers cut at the playhead. */
            PlutoTimelineEndPropertyEdit();
            if (kShift) TimelineCutAtPlayhead(true, true);
            else TimelineCutSelectedAtPlayhead();
            StellaSetTimelineTool(0);
        }
        bool deletePressed = IsKeyPressed(KEY_DELETE) || IsKeyPressed(KEY_BACKSPACE);
        if (gEditValueId == 0 && !textEntryOwnsKeyboard && deletePressed &&
            !(gCurveEditorOpen && gCurvePresetContextIndex >= 0)) {
            /* Library removal is allowed while the transport runs: it only
               detaches the selected browser entry and never deletes source media.
               Timeline structure edits remain paused during playback. */
            if (gLeftTab == 0 && gMediaSelected >= 0 && gMediaSelected < gImportedCount) {
                MediaDeleteSelected();
            } else if (!gTimelinePlaying && gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount) {
                /* A focused/selected keyframe takes priority over clip deletion.
                   Clicking a diamond selects it; placing the playhead over one is
                   also enough to target it, matching the toolbar's add/remove toggle. */
                int keyIndex = TimelineSelectedKeyframeIndex(gTimelineSelected);
                if (keyIndex < 0) keyIndex = TimelineKeyframeAtPlayhead(gTimelineSelected);
                if (keyIndex >= 0) {
                    float keyTime = gTimelineClips[gTimelineSelected].keyframes[keyIndex].time;
                    PlutoTimelineDeleteKeyframe(gTimelineSelected, keyTime);
                } else {
                    int multiCount = 0;
                    for (int i = 0; i < gTimelineClipCount; i++) if (gTimelineMultiSelect[i]) multiCount++;
                    if (multiCount > 1) {
                        for (int i = gTimelineClipCount - 1; i >= 0; i--)
                            if (gTimelineMultiSelect[i]) PlutoTimelineDelete(i);
                    } else {
                        PlutoTimelineDelete(gTimelineSelected);
                    }
                    memset(gTimelineMultiSelect, 0, sizeof(gTimelineMultiSelect));
                    gTimelineSelected = -1;
                    gSelectedKeyframeClip = -1;
                    gSelectedKeyframeTime = -1.f;
                }
            }
        }
        bool navLeft = IsKeyDown(KEY_LEFT), navRight = IsKeyDown(KEY_RIGHT);
        bool navActive = gEditValueId == 0 && !textEntryOwnsKeyboard && !gTimelinePlaying && (navLeft || navRight);
        gPreviewNavigating = navActive;
        bool navStep = false;
        if (navActive) {
            bool pressed = navLeft ? IsKeyPressed(KEY_LEFT) : IsKeyPressed(KEY_RIGHT);
            if (pressed) { navigationRepeat = 0.f; navStep = true; }
            else {
                navigationRepeat += gDt;
                if (navigationRepeat >= .24f) {
                    navigationRepeat -= 1.f / (float)fmaxf(1, gPreviewFps);
                    navStep = true;
                }
            }
        } else navigationRepeat = 0.f;
        if (navStep) {
            const float stepFps = (float)fmaxf(1, gPreviewFps);
            float frame = floorf(gPlayhead * stepFps + .5f);
            frame += navLeft ? -1.f : 1.f;
            gPlayhead = fmaxf(0.f, fminf(TimelineDuration(), frame / stepFps));
            gPreviewDirty = true;
            gPreviewDebounce = 1.f;
        }
        /* There is exactly one transport clock, independent of audio presence.
           gDt is intentionally capped for UI animations; using it here slows
           playback whenever a preview frame stalls. GetTime() is monotonic and
           advances the playhead by real elapsed time even during dropped frames. */
        double transportNow = GetTime();
        if (gTimelinePlaying != transportWasPlaying) {
            transportWasPlaying = gTimelinePlaying;
            transportLastTickAt = transportNow;
        }
        double transportElapsed = transportNow - transportLastTickAt;
        transportLastTickAt = transportNow;
        if (!isfinite(transportElapsed) || transportElapsed < 0.0) transportElapsed = 0.0;

        if (gTimelinePlaying) {
            float end = TimelineDuration();
            const int previewFps = (int)fmaxf(1.f, (float)gPreviewFps);
            gPlayhead += (float)transportElapsed;
            if (gPlayhead >= end) {
                gPlayhead = end;
                gTimelinePlaying = false;
                /* Finish with an exact still frame at the project endpoint; the
                   last cadence request may have been snapped to the prior frame. */
                gPreviewDirty = true;
            }
            /* Do not schedule from a per-UI-tick half-frame threshold. At 24 fps
               half a frame is longer than one 60 Hz UI tick, so most ticks never
               request a refresh; at 30 fps it sits exactly on the tick and is
               sensitive to tiny timing jitter. Schedule on output-frame changes. */
            const int64_t wantedFrame = (int64_t)floor((double)gPlayhead * previewFps + 1e-4);
            if (wantedFrame != gPreviewLastSubmittedFrame) gPreviewDirty = true;
        }
        AudioPlaybackMonitor();
        if (!gAudioRecoveryPending) AudioPlaybackTick(gTimelinePlaying);
        gExportWheelDelta = GetMouseWheelMove();
        Vector2 wheelMouse = (GetMousePosition)();
        bool overCurvePopup = gCurveEditorOpen && CheckCollisionPointRec(wheelMouse, gCurvePopupRect);
        gWheelDelta = (gMouseBlocked || overCurvePopup) ? 0.f : gExportWheelDelta;
        gCtrlDown = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
        gShiftDown = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        Vector2 currentDpi = GetWindowScaleDPI();
        float currentDpiScale = fmaxf(1.f, fminf(3.f, fmaxf(currentDpi.x, currentDpi.y)));
        if (fabsf(currentDpiScale - gDpiScale) > 0.01f) gDpiScale = currentDpiScale;
        Clay_SetLayoutDimensions((Clay_Dimensions){(float)GetScreenWidth(), (float)GetScreenHeight()});
        Vector2 m = GetMousePosition();
        /* Modal overlays and the font menu own pointer input. The floating text-colour
           editor is interactive itself, but clicks outside it must not reach controls
           underneath while the outside-click handler closes it. */
        bool clayPointerAllowed = !gSubtitleTranscribePopupOpen && !gExportPanelOpen &&
                                  !gStellaRecoveryPromptOpen && !gTextFontMenuOpen &&
                                  gExportPanelT < .02f;
        if (clayPointerAllowed && gTextColorEditorOpen && !TextColorPopoverPointerAllowed(m)) {
            m = (Vector2){-10000.f, -10000.f};
            clayPointerAllowed = false;
        }
        Clay_SetPointerState((Clay_Vector2){m.x, m.y}, clayPointerAllowed && IsMouseButtonDown(MOUSE_BUTTON_LEFT));
        Clay_BoundingBox timeBodyForWheel = Clay_GetElementData(CLAY_ID("TimeBody")).boundingBox;
        bool shiftTimelineWheel = gShiftDown && !gCtrlDown && timeBodyForWheel.width > 0.f &&
            CheckCollisionPointRec(m, (Rectangle){timeBodyForWheel.x, timeBodyForWheel.y,
                                                  timeBodyForWheel.width, timeBodyForWheel.height});
        bool overFontMenu = gTextFontMenuOpen && CheckCollisionPointRec(m, gTextFontMenuRect);
        Clay_UpdateScrollContainers(false, (Clay_Vector2){0, (gExportPanelOpen || gExportPanelT > .02f ||
            gCtrlDown || shiftTimelineWheel || overFontMenu || gTextColorEditorOpen) ? 0.f : gWheelDelta * 28.f}, gDt);

        if (!IsMouseButtonDown(MOUSE_BUTTON_LEFT)) gDragId = 0;
        PlutoPollBackend();
        PlutoAutosaveQueueRecoveryImports();
        PlutoWhisperApplyTranscriptionResult();
        PlutoAutosaveTick();
        if (windowMinimized) {
            /* Keep backend completions, audio recovery, transport timing, and autosave
               alive, but avoid Clay layout, preview submission, and GPU drawing while
               Windows has the window minimized. On restore we request a fresh frame. */
            PlutoTextAutoUpdateTick();
            /* EndDrawing still pumps OS/window events so restoring the window works. */
            BeginDrawing();
            EndDrawing();
            continue;
        }
        gCustN = 0; gHand = false; gCross = false; gResize = 0; gScrubCursor = false; gOverTransitionButton = false;
        gMediaHoverName[0] = 0;
        Clay_RenderCommandArray cmds = BuildUI();
        if (gTimelinePropertyEditOpen && (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) || gValueEditCommitPending) &&
            !gTextAutoUpdatePending && gTextAutoUpdateCommitAt <= 0.0) {
            PlutoTimelineEndPropertyEdit();
        }
        gValueEditCommitPending = false;
        PlutoTextAutoUpdateTick();
        bool curvePreviewThrottle = gCurveEditorOpen &&
            (gCurveTimelineScrubbing || gCurveGraphScrubbing || gCurveDragValueField >= 0);
        int previewRequestLimit = curvePreviewThrottle ? 1 : STELLA_PREVIEW_REQUESTS;
        if (gPreviewDirty && gPreviewInFlightCount < previewRequestLimit) {
            gPreviewDebounce += gDt;
            bool normalTimelineScrub = gTimelineScrubbing && !gCurveTimelineScrubbing && !gCurveGraphScrubbing;
            bool responsiveEdit = gTimelinePropertyEditOpen || gKeyframeDragClip >= 0 ||
                gValueDragging || gRotDrag || gSlDrag[0];
            if (curvePreviewThrottle) responsiveEdit = false;
            float previewCadence = curvePreviewThrottle ? .04f :
                (normalTimelineScrub || gTimelinePlaying || gPreviewNavigating || responsiveEdit ? 0.f : .075f);
            if (gPreviewDebounce >= previewCadence) {
                if (PlutoRequestPreview()) { gPreviewDirty = false; gPreviewDebounce = 0.f; }
                else { gPreviewDebounce = .045f; }
            }
        } else gPreviewDebounce = 0.f;

        if (gWindowAction == 1) MinimizeWindow();
        else if (gWindowAction == 2) {
            if (IsWindowState(FLAG_WINDOW_MAXIMIZED)) RestoreWindow();
            else MaximizeWindow();
        }
        else if (gWindowAction == 3) gWantQuit = true;
        gWindowAction = 0;
        if (gWantQuit) break;

        BeginDrawing();
        ClearBackground((Color){7, 7, 8, 255});
        RenderUI(cmds);
        DrawSpeedRamp();
        DrawTextFontMenuOverlay();
        DrawPreviewQualityDropdown();
        DrawPreviewFpsDropdown();
        DrawTimelineContextMenu();
        DrawTimelineKeyframeInterpolationMenu();
        DrawTimelineBlendModeMenu();
        if (STELLA_GRAPH_EDITOR_ENABLED) DrawTimelineCurvePopup();
        DrawMediaContextMenu();
        DrawMediaDragCard();
        DrawSubtitleTranscribePopup();
        DrawPerfOverlay();
        DrawExportPanel();
        DrawRecoveryPrompt();
        EndDrawing();
        /* The menu consumes only pointer hits inside its own bounds, and only
           for the rest of this frame. Don't carry a click shield into the next
           Clay pointer sample, where it could disable normal timeline buttons. */
        if (gKeyframeInterpolationMenuShieldFrame) {
            gKeyframeInterpolationMenuShieldFrame = false;
            if (!gKeyframeInterpolationMenuOpen)
                gKeyframeInterpolationMenuRect = (Rectangle){0, 0, 0, 0};
        }
        PlutoAfterDraw();
        SetMouseCursor(gResize == 1 ? MOUSE_CURSOR_RESIZE_EW : gResize == 2 ? MOUSE_CURSOR_RESIZE_NS :
                       gCross ? MOUSE_CURSOR_CROSSHAIR : gScrubCursor ? MOUSE_CURSOR_RESIZE_EW :
                       gHand ? MOUSE_CURSOR_POINTING_HAND : MOUSE_CURSOR_DEFAULT);
    }
    PlutoTextAutoUpdateFlush();
    PlutoTimelineEndPropertyEdit();
    (void)PlutoAutosaveSave(true);
    gAudioDeviceTransition = true;
    (void)AudioPlaybackShutdown(1000);
#if defined(_WIN32)
    if (gAudioComNeedsUninitialize) CoUninitialize();
#endif
    PlutoReleasePreviewPbos();
    PlutoUnloadMedia();
    UnloadUiIcons();
    CloseWindow();
    ZeroCopyGuardEnd();
    return 0;
}
