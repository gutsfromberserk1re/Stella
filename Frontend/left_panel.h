/* Left panel: media library and audio controls. */
/* ------------------------------------------------------------------ */
/* UI: library (left)                                                  */
/* ------------------------------------------------------------------ */
static bool ValBoxEditable(Clay_ElementId id, float *value, const char *unit,
                           float w, float h, float fs, float ufs, float pad,
                           float minimum, float maximum, int decimals);
static bool ValBoxTyped(Clay_ElementId id, float *value, const char *unit,
                        float w, float h, float fs, float ufs, float pad,
                        float minimum, float maximum, int decimals);
static bool LeftPanelValBoxTyped(Clay_ElementId id, float *value, const char *unit,
                                 float w, float h, float fs, float ufs, float pad,
                                 float minimum, float maximum, int decimals);
static bool LeftPanelValBoxEditable(Clay_ElementId id, float *value, const char *unit,
                                    float w, float h, float fs, float ufs, float pad,
                                    float minimum, float maximum, int decimals);
static void SliderLogic(Clay_ElementId id, int gi, float kr);

/* Panel-local typography scaling: keep all left-panel labels proportional to
   their existing hierarchy while applying the requested +3% size lift. */
static void LeftPanelTx(const char *text, float size, Clay_Color color, int font) {
    Tx(text, size * 1.03f, color, font);
}
static void LeftPanelTxtAt(int font, const char *text, float x, float y, float size, Color color) {
    TxtAt(font, text, x, y, size * 1.03f, color);
}
static void MediaBinsEnsureInitialized(void) {
    if (gMediaBinsInitialized) return;
    for (int i = 0; i < MAX_IMPORTED_MEDIA; i++) gMediaBinAssignment[i] = -1;
    for (int i = 0; i < MAX_MEDIA_BINS; i++) gMediaBins[i].parent = -1;
    gMediaBinsInitialized = true;
}

static void MediaCreateBin(void) {
    MediaBinsEnsureInitialized();
    if (gMediaBinCount >= MAX_MEDIA_BINS) return;
    MediaBin *bin = &gMediaBins[gMediaBinCount];
    snprintf(bin->name, sizeof(bin->name), "Folder %d", gMediaBinCount + 1);
    bin->accent = (Color){220, 112, 166, 255}; /* soft Stella-pink folder marker */
    bin->parent = gMediaActiveBin;
    gMediaBinCount++;
}

static void MediaDeleteBin(int removeIndex) {
    if (removeIndex < 0 || removeIndex >= gMediaBinCount) return;
    int parent = gMediaBins[removeIndex].parent;
    for (int i = 0; i < gImportedCount; i++) {
        if (gMediaBinAssignment[i] == removeIndex) gMediaBinAssignment[i] = parent;
        else if (gMediaBinAssignment[i] > removeIndex) gMediaBinAssignment[i]--;
    }
    for (int i = 0; i < gMediaBinCount; i++) {
        if (i == removeIndex) continue;
        if (gMediaBins[i].parent == removeIndex) gMediaBins[i].parent = parent;
        else if (gMediaBins[i].parent > removeIndex) gMediaBins[i].parent--;
    }
    if (gMediaActiveBin == removeIndex) gMediaActiveBin = parent;
    else if (gMediaActiveBin > removeIndex) gMediaActiveBin--;
    for (int i = removeIndex; i + 1 < gMediaBinCount; i++) gMediaBins[i] = gMediaBins[i + 1];
    gMediaBinCount--;
    memset(&gMediaBins[gMediaBinCount], 0, sizeof(gMediaBins[gMediaBinCount]));
    gMediaSelected = -1;
}

static bool MediaDeleteSelected(void) {
    int removeIndex = gMediaSelected;
    if (removeIndex < 0 || removeIndex >= gImportedCount) return false;

    /* Detach cached indices from any timeline clips that still reference this
       library entry. Their source path remains on the clip, so playback is not
       destroyed; a later library re-import can restore thumbnails/waveforms.
       Also consume the autosave recovery entry so a deliberately deleted item
       does not silently reappear after restarting Stella. */
    for (int r = 0; r < gRecoveryMediaCount; r++) {
        if (gRecoveryMediaPaths[r][0] &&
            strcmp(gRecoveryMediaPaths[r], gImported[removeIndex].path) == 0)
            gRecoveryMediaConsumed[r] = true;
    }
    for (int c = 0; c < gTimelineClipCount; c++) {
        if (gTimelineClips[c].mediaIndex == removeIndex) gTimelineClips[c].mediaIndex = -1;
        else if (gTimelineClips[c].mediaIndex > removeIndex) gTimelineClips[c].mediaIndex--;
    }
    PlutoFreeWavePeaks(&gImported[removeIndex].peaks);
    if (gImported[removeIndex].waveform.id) UnloadTexture(gImported[removeIndex].waveform);
    if (gImported[removeIndex].thumbnail.id) UnloadTexture(gImported[removeIndex].thumbnail);

    for (int i = removeIndex; i + 1 < gImportedCount; i++) {
        gImported[i] = gImported[i + 1];
        gMediaBinAssignment[i] = gMediaBinAssignment[i + 1];
    }
    gImportedCount--;
    memset(&gImported[gImportedCount], 0, sizeof(gImported[gImportedCount]));
    gMediaBinAssignment[gImportedCount] = -1;
    if (gMediaDragIndex == removeIndex) gMediaDragIndex = -1;
    else if (gMediaDragIndex > removeIndex) gMediaDragIndex--;
    if (gMediaDropPreviewMedia == removeIndex) {
        gMediaDropPreviewMedia = -1;
        gMediaDropPreviewVisible = false;
    } else if (gMediaDropPreviewMedia > removeIndex) gMediaDropPreviewMedia--;
    gMediaSelected = -1;
    gMediaHoverName[0] = 0;
    gMediaContextOpen = false;
    gPreviewDirty = true;
    gPreviewDebounce = 0.f;
    snprintf(gBackendMessage, sizeof(gBackendMessage), "Removed media from Library; source file kept on disk");
    return true;
}

static bool MediaInsertSolid(bool white, bool adjustment) {
    MediaBinsEnsureInitialized();
    if (gImportedCount >= MAX_IMPORTED_MEDIA) return false;
    const char *base = NULL;
#ifdef _WIN32
    base = getenv("TEMP");
    if (!base || !base[0]) base = getenv("LOCALAPPDATA");
#else
    base = getenv("TMPDIR");
#endif
    if (!base || !base[0]) base = GetApplicationDirectory();
    char folder[1024], path[1024];
    snprintf(folder, sizeof(folder), "%s%sStellaGenerated", base,
             (base[strlen(base) - 1] == '/' || base[strlen(base) - 1] == '\\') ? "" : "/");
    MakeDirectory(folder);
    unsigned int serial = (unsigned int)(GetTime() * 1000.0) + (unsigned int)gImportedCount;
    snprintf(path, sizeof(path), "%s/%s_%u.png", folder,
             adjustment ? "Adjustment" : white ? "White" : "Black", serial);
    Image image = GenImageColor(192, 108, adjustment ? BLANK : white ? RAYWHITE : BLACK);
    bool saved = ExportImage(image, path);
    UnloadImage(image);
    if (!saved) return false;

    int index = gImportedCount++;
    ImportedMedia *asset = &gImported[index];
    memset(asset, 0, sizeof(*asset));
    snprintf(asset->path, sizeof(asset->path), "%s", path);
    snprintf(asset->name, sizeof(asset->name), "%s", adjustment ? "Adjustment Layer" : white ? "White Video" : "Black Video");
    snprintf(asset->kind, sizeof(asset->kind), "image");
    asset->duration = 10.f;
    asset->hasAudio = false;
    asset->isAdjustment = adjustment;
    asset->thumbnail = LoadTexture(path);
    if (asset->thumbnail.id) { GenTextureMipmaps(&asset->thumbnail); SetTextureFilter(asset->thumbnail, TEXTURE_FILTER_TRILINEAR); }
    gMediaBinAssignment[index] = gMediaActiveBin;
    gMediaSelected = index;
    gPreviewDirty = true;
    return true;
}

static void MediaView(void) {
    MediaBinsEnsureInitialized();
    gMediaHoverName[0] = 0;
    Clay_BoundingBox mediaBox = Clay_GetElementData(CLAY_ID("LibBody")).boundingBox;
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    Vector2 mouse = GetMousePosition();
    float wheel = gWheelDelta;
    if (ctrl && wheel != 0.f && mouse.x >= mediaBox.x && mouse.x <= mediaBox.x + mediaBox.width &&
        mouse.y >= mediaBox.y && mouse.y <= mediaBox.y + mediaBox.height) {
        gMediaZoom += wheel > 0.f ? .1f : -.1f;
        if (gMediaZoom < .65f) gMediaZoom = .65f;
        if (gMediaZoom > 2.2f) gMediaZoom = 2.2f;
    }
    if (gLeftTab == 0) {
        if (!StellaKeyboardInputCaptured() && (IsKeyPressed(KEY_EQUAL) || IsKeyPressed(KEY_KP_ADD)))
            gMediaZoom = fminf(2.2f, gMediaZoom + .1f);
        if (!StellaKeyboardInputCaptured() && (IsKeyPressed(KEY_MINUS) || IsKeyPressed(KEY_KP_SUBTRACT)))
            gMediaZoom = fmaxf(.65f, gMediaZoom - .1f);
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && mediaBox.width > 0.f &&
        CheckCollisionPointRec(mouse, (Rectangle){mediaBox.x, mediaBox.y, mediaBox.width, mediaBox.height})) {
        gMediaContextPos = mouse;
        gMediaContextOpen = true;
        gMediaContextTarget = -1;
        gMediaInsertSubmenuOpen = false;
    }

    float desiredTileWidth = 100.f * gMediaZoom;
    int columns = (int)floorf((mediaBox.width - 18.f + 9.f) / (desiredTileWidth + 9.f));
    if (columns < 1) columns = 1;
    if (columns > 3) columns = 3;
    /* Tiles stretch to share the full row, so no dead strip is left on the right. */
    float tileWidth = fmaxf(60.f, (mediaBox.width - 18.f - 9.f * (columns - 1)) / columns);
    for (int j = gImportJobCount - 1; j >= 0; j--)
        if (gImportJobs[j].failed && GetTime() - gImportJobs[j].failedAt > 8.0) PlutoImportJobRemoveAt(j);

    int visibleMedia[MAX_IMPORTED_MEDIA], visibleCount = 0;
    for (int i = 0; i < gImportedCount; i++)
        if (gMediaBinAssignment[i] == gMediaActiveBin)
            visibleMedia[visibleCount++] = i;
    int visibleFolders[MAX_MEDIA_BINS], visibleFolderCount = 0;
    for (int b = 0; b < gMediaBinCount; b++)
        if (gMediaBins[b].parent == gMediaActiveBin)
            visibleFolders[visibleFolderCount++] = b;
    int visibleJobs = gMediaActiveBin < 0 ? gImportJobCount : 0;
    int mediaCount = visibleFolderCount + visibleCount + visibleJobs;
    int rows = (mediaCount + columns - 1) / columns;
    memset(gMediaFolderRects, 0, sizeof(gMediaFolderRects));
    gMediaBackRect = (Rectangle){0};

    CLAY(CLAY_ID("LibContent"), {.layout = {COLM, .sizing = {GROW, FIT}, .childGap = 9, .padding = {0, 0, 0, 12}}}) {
        Clay_ElementId sid = CLAY_ID("Search");
        Bs sb = Interact(sid);
        CLAY(sid, {.layout = {.sizing = {GROW, FIX(40)}, .padding = {14, 12, 0, 0}, .childGap = 10, .childAlignment = AL_Y},
                   .backgroundColor = Mix(RGB(30, 31, 36), RGB(36, 37, 43), sb.hover), .cornerRadius = CLAY_CORNER_RADIUS(12)}) {
            Icon(I_SEARCH, 19, Mix(C_MUTED, C_TEXT, sb.hover * .6f));
            LeftPanelTx("Search media", 16, C_MUTED, 0);
        }
        CLAY(CLAY_ID("MediaFolderNav"), {.layout = {.layoutDirection = CLAY_LEFT_TO_RIGHT, .sizing = {GROW, FIX(32)}, .childGap = 8, .childAlignment = AL_Y}}) {
            if (gMediaActiveBin >= 0 && gMediaActiveBin < gMediaBinCount) {
                Clay_ElementId backId = CLAY_ID("MediaFolderBack");
                Bs backButton = Interact(backId);
                Clay_BoundingBox backBox = Clay_GetElementData(backId).boundingBox;
                gMediaBackRect = (Rectangle){backBox.x, backBox.y, backBox.width, backBox.height};
                if (backButton.clicked && gMediaDragIndex < 0) {
                    gMediaActiveBin = gMediaBins[gMediaActiveBin].parent;
                    gMediaSelected = -1;
                }
                CLAY(backId, {.layout = {.sizing = {FIX(34), GROW}, .padding = {0, 0, 0, 0}, .childAlignment = AL_C},
                              .backgroundColor = Mix(RGB(31, 32, 38), RGB(45, 47, 55), backButton.hover),
                              .cornerRadius = CLAY_CORNER_RADIUS(8),
                              .border = {.color = RGB(65, 68, 78), .width = CLAY_BORDER_OUTSIDE(1)}}) {
                    Icon(I_CHEV_L, 16, C_TEXT);
                }
                LeftPanelTx(gMediaBins[gMediaActiveBin].name, 13.f, C_TEXT, 0);
            } else {
                LeftPanelTx("All Media", 13.f, C_TEXT, 0);
                HSPACE
                LeftPanelTx(TextFormat("%d folders", visibleFolderCount), 11.5f, C_MUTED, 0);
            }
        }
        /* Folder cards live in their parent folder. Clicking opens one; dropping
           a media tile onto it moves that asset into the folder. */
        for (int fi = 0; fi < visibleFolderCount; fi++) {
            int binIndex = visibleFolders[fi];
            Clay_ElementId folderId = CLAY_IDI("MediaFolder", binIndex);
            Bs folderButton = Interact(folderId);
            Clay_BoundingBox folderBox = Clay_GetElementData(folderId).boundingBox;
            gMediaFolderRects[binIndex] = (Rectangle){folderBox.x, folderBox.y, folderBox.width, folderBox.height};
            if (folderButton.clicked && gMediaDragIndex < 0) {
                gMediaActiveBin = binIndex;
                gMediaSelected = -1;
            }
        }
        /* The folder element cards are emitted as a first row block before media. */
        if (gMediaDragIndex >= 0 && gMediaDragIndex < gImportedCount && IsMouseButtonReleased(MOUSE_BUTTON_LEFT) &&
            CheckCollisionPointRec(mouse, (Rectangle){mediaBox.x, mediaBox.y, mediaBox.width, mediaBox.height})) {
            int targetFolder = -1;
            for (int b = 0; b < gMediaBinCount; b++)
                if (gMediaFolderRects[b].width > 0.f && CheckCollisionPointRec(mouse, gMediaFolderRects[b])) {
                    targetFolder = b;
                    break;
                }
            if (targetFolder >= 0) {
                gMediaBinAssignment[gMediaDragIndex] = targetFolder;
                gMediaSelected = gMediaDragIndex;
                gTimelinePendingVideoTrack = -1;
                gTimelinePendingAudioTrack = -1;
            } else if (gMediaActiveBin >= 0 && CheckCollisionPointRec(mouse, gMediaBackRect)) {
                gMediaBinAssignment[gMediaDragIndex] = gMediaBins[gMediaActiveBin].parent;
                gMediaSelected = gMediaDragIndex;
            }
            gMediaDragIndex = -1;
        }
        for (int row = 0; row < rows; row++) {
            CLAY(CLAY_IDI("MRow", row), {.layout = {.sizing = {GROW, FIT}, .childGap = 9}}) {
                for (int col = 0; col < columns; col++) {
                    int item = row * columns + col;
                    if (item >= mediaCount) break;
                    if (item < visibleFolderCount) {
                        int binIndex = visibleFolders[item];
                        Clay_ElementId fid = CLAY_IDI("MediaFolder", binIndex);
                        Bs fb = Interact(fid);
                        Clay_BoundingBox fbBox = Clay_GetElementData(fid).boundingBox;
                        gMediaFolderRects[binIndex] = (Rectangle){fbBox.x, fbBox.y, fbBox.width, fbBox.height};
                        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && CheckCollisionPointRec(mouse, gMediaFolderRects[binIndex])) {
                            gMediaContextPos = mouse; gMediaContextTarget = -2 - binIndex;
                            gMediaContextOpen = true; gMediaInsertSubmenuOpen = false;
                        }
                        int folderItems = 0;
                        for (int k = 0; k < gImportedCount; k++) if (gMediaBinAssignment[k] == binIndex) folderItems++;
                        CLAY(CLAY_IDI("MediaFolderTile", binIndex), {.layout = {COLM, .sizing = {FIX(tileWidth), FIT}, .childGap = 5}}) {
                            Clay_Color accent = (Clay_Color){gMediaBins[binIndex].accent.r, gMediaBins[binIndex].accent.g,
                                                             gMediaBins[binIndex].accent.b, 255};
                            CLAY(fid, {.layout = {.sizing = {GROW, FIX(tileWidth * 9.f / 16.f)}},
                                       .custom = {.customData = NC(K_MEDIA_FOLDER, accent, accent, C_CARD, fb.hover, 0.f, binIndex)}}) {}
                            CLAY_AUTO_ID({.layout = {.sizing = {GROW, FIX(17)}, .padding = {2, 2, 0, 0}}}) {
                                LeftPanelTx(TextFormat("%s  (%d)", gMediaBins[binIndex].name, folderItems), 11.5f,
                                  gMediaActiveBin == binIndex ? C_TEXT : C_MUTED, 0);
                            }
                        }
                        continue;
                    }
                    int mediaItem = item - visibleFolderCount;
                    if (mediaItem >= visibleCount) {
                        /* Ghost tile for a file that is still being prepared. */
                        int jobIndex = mediaItem - visibleCount;
                        ImportJob *job = &gImportJobs[jobIndex];
                        Clay_ElementId gid = CLAY_IDI("ImportGhost", jobIndex);
                        Bs gb = Interact(gid);
                        if (job->failed && gb.clicked) job->failedAt = -1e9;
                        if (Clay_PointerOver(gid)) {
                            Clay_BoundingBox gbx = Clay_GetElementData(gid).boundingBox;
                            snprintf(gMediaHoverName, sizeof(gMediaHoverName), "%s  -  %s", job->name, job->stage);
                            gMediaHoverRect = (Rectangle){gbx.x, gbx.y, gbx.width, gbx.height};
                        }
                        float shown = Anim(gid.id + 5u, job->progress, 9.f);
                        CLAY(CLAY_IDI("Media", gImportedCount + jobIndex), {.layout = {COLM, .sizing = {FIX(tileWidth), FIT}, .childGap = 6}}) {
                            CLAY(gid, {.layout = {.sizing = {GROW, FIX(tileWidth * 9.f / 16.f)}},
                                       .custom = {.customData = NC(K_IMPORT, C_CARD, C_CARD, C_CARD, shown, job->failed ? 1.f : 0.f, jobIndex)}}) {}
                        }
                        continue;
                    }
                    int i = visibleMedia[mediaItem];
                    ImportedMedia *m = &gImported[i];
                    const char *name = m->name;
                    bool mediaMissing = !m->path[0] || !FileExists(m->path);
                    const char *duration = Fmt("%d:%02d", (int)m->duration / 60, (int)m->duration % 60);
                    CLAY(CLAY_IDI("Media", i), {.layout = {COLM, .sizing = {FIX(tileWidth), FIT}, .childGap = 6}}) {
                        Clay_ElementId tid = CLAY_IDI("Thumb", i);
                        Bs b = Interact(tid);
                        Clay_BoundingBox tb = Clay_GetElementData(tid).boundingBox;
                        if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT) && CheckCollisionPointRec(mouse, (Rectangle){tb.x, tb.y, tb.width, tb.height})) {
                            gMediaContextPos = mouse; gMediaContextTarget = i;
                            gMediaContextOpen = true; gMediaInsertSubmenuOpen = false;
                            gMediaSelected = i;
                        }
                        if (Clay_PointerOver(tid)) {
                            strncpy(gMediaHoverName, name, sizeof(gMediaHoverName) - 1);
                            gMediaHoverName[sizeof(gMediaHoverName) - 1] = 0;
                            gMediaHoverRect = (Rectangle){tb.x, tb.y, tb.width, tb.height};
                        }
                        if (!mediaMissing && Clay_PointerOver(tid) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) gMediaDragIndex = i;
                        if (b.clicked) gMediaSelected = i;
                        CLAY(tid, {.layout = {.sizing = {GROW, FIX(tileWidth * 9.f / 16.f)}, .padding = {6, 6, 6, 6}, .childAlignment = {.y = CLAY_ALIGN_Y_BOTTOM}},
                                   .custom = {.customData = NC(K_THUMB, C_CARD, C_CARD, C_CARD,
                                       mediaMissing ? 1.f : 0.f, mediaMissing ? 0.f : b.hover,
                                       0x1000 | (i << 4) | (gMediaSelected == i ? 1 : 0))}}) {
                            CLAY_AUTO_ID({.layout = {.sizing = {FIT, FIT}, .padding = {5, 5, 1, 2}},
                                          .backgroundColor = RGBA(0, 0, 0, 150), .cornerRadius = CLAY_CORNER_RADIUS(5)}) {
                                LeftPanelTx(duration, 12.5f, C_TEXT, 1);
                            }
                        }
                        if (m->isAdjustment) {
                            CLAY_AUTO_ID({.layout = {.sizing = {GROW, FIX(15)}, .childAlignment = AL_Y}}) {
                                LeftPanelTx("ADJUSTMENT", 10.5f, (Clay_Color){220, 142, 181, 255}, 0);
                            }
                        }
                    }
                }
            }
        }
    }
}

static void DrawMediaContextMenu(void) {
    if (gMediaFolderRenameActive) {
        const float w = 240.f, h = 76.f;
        Rectangle panel = {gMediaContextPos.x, gMediaContextPos.y, w, h};
        if (panel.x + w > GetScreenWidth()) panel.x = (float)GetScreenWidth() - w - 8.f;
        if (panel.y + h > GetScreenHeight()) panel.y = (float)GetScreenHeight() - h - 8.f;
        Rectangle field = {panel.x + 8.f, panel.y + 8.f, w - 16.f, 30.f};
        Rectangle save = {panel.x + w - 80.f, panel.y + 43.f, 72.f, 26.f};
        FillRR(panel, 9.f, (Color){25, 26, 30, 252}); StrokeRR(panel, 9.f, 1.f, (Color){54, 57, 65, 255});
        FillRR(field, 6.f, (Color){37, 38, 44, 255});
        LeftPanelTxtAt(0, gMediaFolderRenameDraft, field.x + 8.f, field.y + 7.f, 13.f, (Color){236, 237, 241, 255});
        bool saveHover = CheckCollisionPointRec(GetMousePosition(), save);
        FillRR(save, 6.f, saveHover ? (Color){66, 105, 197, 255} : (Color){52, 84, 159, 255});
        LeftPanelTxtAt(0, "Save", save.x + 22.f, save.y + 5.f, 13.f, WHITE);
        bool commit = IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER) ||
                      (saveHover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
        if (IsKeyPressed(KEY_ESCAPE)) { gMediaFolderRenameActive = false; gMediaFolderRenameIndex = -1; return; }
        if (IsKeyPressed(KEY_BACKSPACE)) {
            size_t n = strlen(gMediaFolderRenameDraft);
            if (n) { n--; while (n && ((unsigned char)gMediaFolderRenameDraft[n] & 0xC0) == 0x80) n--; gMediaFolderRenameDraft[n] = 0; }
        }
        int ch;
        while ((ch = GetCharPressed()) != 0) {
            size_t n = strlen(gMediaFolderRenameDraft);
            if (ch >= 32 && ch < 127 && n + 1 < sizeof(gMediaFolderRenameDraft)) {
                gMediaFolderRenameDraft[n] = (char)ch; gMediaFolderRenameDraft[n + 1] = 0;
            }
        }
        if (commit) {
            if (gMediaFolderRenameIndex >= 0 && gMediaFolderRenameIndex < gMediaBinCount && gMediaFolderRenameDraft[0])
                snprintf(gMediaBins[gMediaFolderRenameIndex].name, sizeof(gMediaBins[gMediaFolderRenameIndex].name), "%s", gMediaFolderRenameDraft);
            gMediaFolderRenameActive = false; gMediaFolderRenameIndex = -1;
        }
        gHand = true;
        return;
    }
    if (!gMediaContextOpen) return;
    const int target = gMediaContextTarget;
    const bool isMedia = target >= 0;
    const bool isFolder = target <= -2;
    const float rowH = 30.f, menuW = 176.f;
    int rows = 2;
    Rectangle menu = {gMediaContextPos.x, gMediaContextPos.y, menuW, rowH * rows + 8.f};
    if (menu.x + menu.width > GetScreenWidth()) menu.x = (float)GetScreenWidth() - menu.width - 8.f;
    if (menu.y + menu.height > GetScreenHeight()) menu.y = (float)GetScreenHeight() - menu.height - 8.f;
    Rectangle create = {menu.x + 4.f, menu.y + 4.f, menu.width - 8.f, rowH};
    Rectangle insert = {menu.x + 4.f, menu.y + 4.f + rowH, menu.width - 8.f, rowH};
    Vector2 mouse = GetMousePosition();
    bool overMenu = CheckCollisionPointRec(mouse, menu);
    bool overCreate = CheckCollisionPointRec(mouse, create);
    bool overInsert = CheckCollisionPointRec(mouse, insert);
    Rectangle sub = {menu.x + menu.width - 2.f, insert.y - 8.f, 166.f, rowH * 3.f + 16.f};
    if (sub.x + sub.width > GetScreenWidth()) sub.x = menu.x - sub.width + 2.f;
    bool overSub = CheckCollisionPointRec(mouse, sub);
    gMediaInsertSubmenuOpen = !isMedia && !isFolder && (overInsert || overSub);

    FillRR(menu, 9.f, (Color){25, 26, 30, 250});
    StrokeRR(menu, 9.f, 1.f, (Color){54, 57, 65, 255});
    if (overCreate) FillRR(create, 6.f, (Color){43, 45, 52, 255});
    if (overInsert) FillRR(insert, 6.f, (Color){43, 45, 52, 255});
    if (isMedia || isFolder) {
        const char *first = isFolder ? "Rename Folder" : "Remove from Library";
        LeftPanelTxtAt(0, first, create.x + 10.f, create.y + 7.f, 13.f, (Color){228, 230, 235, 255});
        if (overCreate) FillRR(create, 6.f, (Color){43, 45, 52, 255});
        LeftPanelTxtAt(0, isFolder ? "Delete Folder" : "Cancel", insert.x + 10.f, insert.y + 7.f, 13.f, (Color){228, 230, 235, 255});
    } else {
        LeftPanelTxtAt(0, "New Folder", create.x + 10.f, create.y + 7.f, 13.f, (Color){228, 230, 235, 255});
        LeftPanelTxtAt(0, "Insert Item     >", insert.x + 10.f, insert.y + 7.f, 13.f, (Color){228, 230, 235, 255});
    }
    if (gMediaInsertSubmenuOpen) {
        FillRR(sub, 9.f, (Color){25, 26, 30, 252});
        StrokeRR(sub, 9.f, 1.f, (Color){54, 57, 65, 255});
        const char *labels[3] = {"Black Video", "White Video", "Adjustment Layer"};
        for (int i = 0; i < 3; i++) {
            Rectangle item = {sub.x + 4.f, sub.y + 4.f + i * rowH, sub.width - 8.f, rowH};
            bool hover = CheckCollisionPointRec(mouse, item);
            if (hover) FillRR(item, 6.f, (Color){43, 45, 52, 255});
            LeftPanelTxtAt(0, labels[i], item.x + 10.f, item.y + 7.f, 13.f,
                  i == 2 ? (Color){223, 154, 190, 255} : (Color){228, 230, 235, 255});
            if (hover && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                MediaInsertSolid(i == 1, i == 2);
                gMediaContextOpen = false;
                return;
            }
        }
    }
    if ((isMedia || isFolder) && overCreate && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (isMedia) { gMediaSelected = target; MediaDeleteSelected(); }
        else {
            gMediaFolderRenameIndex = -2 - target;
            snprintf(gMediaFolderRenameDraft, sizeof(gMediaFolderRenameDraft), "%s", gMediaBins[gMediaFolderRenameIndex].name);
            gMediaFolderRenameActive = true; gMediaContextOpen = false;
        }
    } else if ((isMedia || isFolder) && overInsert && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        if (isFolder) MediaDeleteBin(-2 - target);
        gMediaContextOpen = false;
    } else if (!isMedia && !isFolder && overCreate && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        MediaCreateBin(); gMediaContextOpen = false;
    } else if (!overMenu && !overSub && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        gMediaContextOpen = false;
    } else if (!overMenu && !overSub && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        gMediaContextOpen = false;
    }
    if (overMenu || overSub) gHand = true;
}

/* value text for knob idx */
/* draggable knob: drag up/down to change, snaps to the centre detent */
static void KnobGroup(int idx, const char *label) {
    static double lastClickTime[4];
    static bool clickMoved[4];
    static const char *paths[4] = {"props.audio.volume", "props.audio.pan", "props.audio.bass", "props.audio.treble"};
    CLAY(CLAY_IDI("KG", idx), {.layout = {COLM, .sizing = {FIT, FIT}, .childGap = 5, .childAlignment = {.x = CLAY_ALIGN_X_CENTER}}}) {
        Clay_ElementId kid = CLAY_IDI("Knob", idx);
        Bs b = Interact(kid);
        if (Clay_PointerOver(kid) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            double now = GetTime();
            if (lastClickTime[idx] > 0.0 && now - lastClickTime[idx] < 0.38 && !clickMoved[idx]) {
                gKnob[idx] = .5f;
                gDragId = 0;
                lastClickTime[idx] = 0.0;
            } else {
                gDragId = kid.id;
                gKnobStartV = gKnob[idx];
                gKnobStartY = GetMousePosition().y;
                clickMoved[idx] = false;
                lastClickTime[idx] = now;
            }
        }
        bool drag = false;
        if (gDragId == kid.id) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                float mouseY = GetMousePosition().y;
                if (fabsf(mouseY - gKnobStartY) > 2.5f) clickMoved[idx] = true;
                float v = gKnobStartV + (gKnobStartY - mouseY) / 145.f;
                v = v < 0.f ? 0.f : v > 1.f ? 1.f : v;
                if (fabsf(v - .5f) < .015f) v = .5f;
                gKnob[idx] = v; drag = true;
            } else gDragId = 0;
        }
        if (!drag && fabsf(gKnob[idx] - gKnobSent[idx]) > .002f) {
            double value = idx == 0 ? StellaAudioVolumeFromKnob(gKnob[idx]) :
                           idx == 1 ? (gKnob[idx] - .5) * 200.0 : (gKnob[idx] - .5) * 24.0;
            PlutoTimelineSetProperty(paths[idx], value);
            gKnobSent[idx] = gKnob[idx];
        }
        float act = Anim(kid.id + 9u, drag ? 1.f : b.hover * .6f, 20.f);
        float shown = Anim(kid.id + 13u, gKnob[idx], 30.f);      /* smooth pointer motion */
        static float sPos[4] = {1.f, 1.f, 1.f, 1.f}, sVel[4] = {0.f, 0.f, 0.f, 0.f};
        float target = drag ? .93f : 1.f, dtc = gDt > 1.f / 30.f ? 1.f / 30.f : gDt;
        const float k = 380.f, damp = 2.f * .42f * sqrtf(k);
        for (float t = 0.f; t < dtc; t += 1.f / 240.f) {
            float h = fminf(1.f / 240.f, dtc - t);
            sVel[idx] += (-k * (sPos[idx] - target) - damp * sVel[idx]) * h;
            sPos[idx] += sVel[idx] * h;
        }
        CLAY(kid, {.layout = {.sizing = {FIX(64), FIX(64)}},
                   .custom = {.customData = NC(K_KNOB, C_CARD, ((Clay_Color){sPos[idx], 0, 0, 255}), C_CARD, shown, act, 0)}}) {}
        LeftPanelTx(label, 14, C_MUTED, 0);
        float shownValue = idx == 0 ? roundf(StellaAudioVolumeFromKnob(gKnob[idx])) :
                           idx == 1 ? roundf((gKnob[idx] - .5f) * 200.f) : roundf((gKnob[idx] - .5f) * 24.f);
        const char *unit = idx == 0 ? "%" : idx >= 2 ? "dB" : NULL;
        float minimum = idx == 0 ? 0.f : idx == 1 ? -100.f : -12.f;
        float maximum = idx == 0 ? STELLA_AUDIO_VOLUME_MAX : idx == 1 ? 100.f : 12.f;
        if (LeftPanelValBoxTyped(CLAY_IDI("KnobValue", idx), &shownValue, unit, 68, 25, 14.5f, 11.5f, 8,
                        minimum, maximum, 0)) {
            gKnob[idx] = idx == 0 ? StellaAudioKnobFromVolume(shownValue) :
                         idx == 1 ? shownValue / 200.f + .5f : shownValue / 24.f + .5f;
            PlutoTimelineSetProperty(paths[idx], (double)shownValue);
            gKnobSent[idx] = gKnob[idx];
        }
    }
}

static void SwitchItem(int idx, const char *label) {
    Clay_ElementId id = CLAY_IDI("Switch", idx);
    Bs b = Interact(id);
    if (b.clicked) {
        gSwOn[idx] = !gSwOn[idx];
        PlutoTimelineSetBoolProperty(idx == 0 ? "props.audio.fadeIn" : "props.audio.fadeOut", gSwOn[idx]);
    }
    float on = Anim(id.id + 5u, gSwOn[idx] ? 1.f : 0.f, 22.f);
    CLAY(id, {.layout = {.sizing = {FIT, FIT}, .childGap = 8, .childAlignment = AL_Y}}) {
        CLAY_AUTO_ID({.layout = {.sizing = {FIX(46), FIX(26)}},
                      .custom = {.customData = NC(K_SWITCH, C_CARD, C_CARD, C_CARD, on, b.hover * 1.f - b.press * 1.5f, 0)}}) {}
        if (label && label[0]) LeftPanelTx(label, 14, Mix(C_MUTED, C_DIM, b.hover), 0);
    }
}

static void DurRow(int gi, const char *label) {
    static float sent[2] = {0.f, 0.f};
    int slot = gi == 40 ? 0 : 1;
    CLAY_AUTO_ID({.layout = {.sizing = {GROW, FIT}, .padding = {3, 0, 0, 0}, .childGap = 14, .childAlignment = AL_Y}}) {
        /* left column: label + value on one line, slider underneath */
        CLAY_AUTO_ID({.layout = {COLM, .sizing = {GROW, FIT}, .childGap = 4}}) {
            CLAY_AUTO_ID({.layout = {.sizing = {GROW, FIT}, .childGap = 10, .childAlignment = AL_Y}}) {
                LeftPanelTx(label, 13.5f, C_DIM, 0);
                HSPACE
                float durationValue = 1.f + roundf(gSl[gi] * 9.f);
                if (LeftPanelValBoxEditable(CLAY_IDI("DurationValue", gi), &durationValue, "s", 58, 25, 13.5f, 11.f, 7, 1.f, 10.f, 0)) {
                    gSl[gi] = gSlT[gi] = (durationValue - 1.f) / 9.f;
                    PlutoTimelineSetProperty(slot == 0 ? "props.audio.fadeInDuration" : "props.audio.fadeOutDuration", durationValue);
                    sent[slot] = gSlT[gi];
                }
            }
            Clay_ElementId sid = CLAY_IDI("Dur", gi);
            Bs bs = Interact(sid);
            SliderLogic(sid, gi, 9.f);
            if (!gSlDrag[gi] && fabsf(gSlT[gi] - sent[slot]) > .002f) {
                PlutoTimelineSetProperty(slot == 0 ? "props.audio.fadeInDuration" : "props.audio.fadeOutDuration", 1.0 + gSlT[gi] * 9.0);
                sent[slot] = gSlT[gi];
            }
            CLAY(sid, {.layout = {.sizing = {GROW, FIX(20)}},
                       .custom = {.customData = NC(K_SLIDER, RGB(40, 42, 48), RGB(150, 152, 160), C_CARD, gSl[gi],
                                                   (bs.hover + (gSlDrag[gi] ? 1.f : 0.f)) * 1.5f, 0)}}) {}
        }
        /* right column: the toggle */
        SwitchItem(slot, NULL);
    }
}

/* Audio page content (scrolling is handled by the shared left-panel scroller). */
static bool PlutoSelectedClipHasAudio(void) {
    if (gTimelineSelected < 0 || gTimelineSelected >= gTimelineClipCount) return false;
    const TimelineClipUi *clip = &gTimelineClips[gTimelineSelected];
    return clip->track >= TIMELINE_MAX_VIDEO_TRACKS || clip->hasAudio;
}

static void AudioView(void) {
    CLAY(CLAY_ID("LibContent"), {.layout = {COLM, .sizing = {GROW, GROW}, .childGap = 7, .padding = {0, 0, 0, 12}}}) {
        CLAY(CLAY_ID("AudioHead"), {.layout = {.sizing = {GROW, FIT}, .padding = {4, 0, 0, 6}, .childGap = 10, .childAlignment = AL_Y}}) {
            Icon(I_NOTE, 22, C_DIM);
            LeftPanelTx("Audio", 21.f, C_TEXT, 1);
        }
        if (!PlutoSelectedClipHasAudio()) {
            CLAY(CLAY_ID("AudioNoSource"), {.layout = {COLM, .sizing = {GROW, GROW},
                                                        .childGap = 12, .childAlignment = AL_C},
                                            .clip = {.horizontal = true}}) {
                Icon(I_NOTE, 30, C_MUTED);
                /* This prompt is short enough to stay centered in the narrow
                   library column; the former explanatory paragraph overflowed. */
                CLAY_AUTO_ID({.layout = {.sizing = {GROW, FIT}, .childAlignment = {.x = CLAY_ALIGN_X_CENTER}}}) {
                    LeftPanelTx("Select a media with audio", 15, C_TEXT, 1);
                }
            }
        } else {
            /* Knob diamond takes the free height and sits centred in it; the fades sit at the
               bottom, so nothing is left as dead space. Control IDs and handlers are unchanged. */
            CLAY_AUTO_ID({.layout = {.layoutDirection = CLAY_LEFT_TO_RIGHT, .sizing = {GROW, GROW}, .padding = {4, 4, 0, 0},
                                     .childGap = 14, .childAlignment = {.x = CLAY_ALIGN_X_CENTER, .y = CLAY_ALIGN_Y_CENTER}}}) {
                CLAY_AUTO_ID({.layout = {COLM, .sizing = {FIT, FIT}, .padding = {0, 0, 48, 0}}}) { KnobGroup(1, "Pan"); }
                CLAY_AUTO_ID({.layout = {COLM, .sizing = {FIT, FIT}, .childGap = 18, .childAlignment = {.x = CLAY_ALIGN_X_CENTER}}}) {
                    KnobGroup(0, "Volume");
                    KnobGroup(3, "Treble");
                }
                CLAY_AUTO_ID({.layout = {COLM, .sizing = {FIT, FIT}, .padding = {0, 0, 48, 0}}}) { KnobGroup(2, "Bass"); }
            }
            CLAY_AUTO_ID({.layout = {COLM, .sizing = {GROW, FIT}, .padding = {4, 4, 10, 18}, .childGap = 22}}) {
                DurRow(40, "Fade In Duration");
                DurRow(41, "Fade Out Duration");
            }
        }
    }
}

#define LTAB_SLIDE_SECS 0.20f
#define LTAB_SLIDE_PX   13.f
static int gLTabDir = 1;
static float gLSbV = 0.f, gLSbF = 1.f;   /* scrollbar position / visible fraction for this frame */

/* Shared scroller for both left tabs: wheel + smooth follow + draggable scrollbar. Uses last frame's sizes. */
static void LeftScrollUpdate(void) {
    Clay_BoundingBox vb = Clay_GetElementData(CLAY_ID("LibScroll")).boundingBox;
    Clay_BoundingBox cb = Clay_GetElementData(CLAY_ID("LibContent")).boundingBox;
    Clay_BoundingBox bar = Clay_GetElementData(CLAY_ID("LibBar")).boundingBox;
    Clay_BoundingBox body = Clay_GetElementData(CLAY_ID("LibBody")).boundingBox;
    Vector2 m = GetMousePosition();
    gLTabT = fminf(1.f, gLTabT + fminf(gDt, 1.f / 30.f) / LTAB_SLIDE_SECS);
    { float u = 1.f - gLTabT; gLTabE = 1.f - u * u * u * u; }
    float maxS = fmaxf(0.f, cb.height - vb.height);
    bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
    float wh = gWheelDelta;
    if (wh != 0.f && !(ctrl && gLeftTab == 0) && body.width > 0.f &&
        m.x >= body.x && m.x <= body.x + body.width && m.y >= body.y && m.y <= body.y + body.height)
        gAudT -= wh * 60.f;

    static bool drag = false; static float grab = 0.f;
    float track = bar.height;
    float thumb = (maxS > 1.f && cb.height > 1.f) ? fmaxf(30.f, track * vb.height / cb.height) : track;
    if (maxS > 1.f && bar.height > 0.f) {
        Rectangle hit = {bar.x - 14.f, bar.y, bar.width + 20.f, bar.height};
        float thumbY = bar.y + (track - thumb) * (gAudS / maxS);
        if (CheckCollisionPointRec(m, hit)) gHand = true;
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(m, hit)) {
            drag = true;
            grab = (m.y >= thumbY && m.y <= thumbY + thumb) ? m.y - thumbY : thumb * .5f;
        }
        if (drag) {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT)) {
                float f = (m.y - grab - bar.y) / fmaxf(1.f, track - thumb);
                f = f < 0.f ? 0.f : f > 1.f ? 1.f : f;
                gAudT = gAudS = f * maxS;
            } else drag = false;
        }
    } else drag = false;
    if (gAudT > maxS) gAudT = maxS;
    if (gAudT < 0.f) gAudT = 0.f;
    if (!drag) gAudS += (gAudT - gAudS) * (1.f - expf(-20.f * gDt));
    if (fabsf(gAudT - gAudS) < 0.3f) gAudS = gAudT;
    if (gAudS > maxS) gAudS = maxS;
    gLSbV = maxS > 1.f ? gAudS / maxS : 0.f;
    gLSbF = maxS > 1.f && cb.height > 1.f ? vb.height / cb.height : 1.f;
}

static void LeftPanel(void) {
    /* Changing the selected clip must reveal the top of its audio controls.
       Otherwise a prior scroll offset can hide Volume and the Audio header. */
    static char lastAudioSelectionId[64] = {0};
    static bool audioSelectionInitialized;
    if (gLeftTab == 1) {
        char selectedId[64] = {0};
        if (gTimelineSelected >= 0 && gTimelineSelected < gTimelineClipCount)
            snprintf(selectedId, sizeof(selectedId), "%s", gTimelineClips[gTimelineSelected].id);
        if (!audioSelectionInitialized || strcmp(lastAudioSelectionId, selectedId) != 0) {
            snprintf(lastAudioSelectionId, sizeof(lastAudioSelectionId), "%s", selectedId);
            audioSelectionInitialized = true;
            gAudT = gAudS = 0.f;
        }
    }
    /* Keep the panel geometry fixed while switching media/audio content. */
    gLFadeA = 0.f;
    LeftScrollUpdate();
    float pill = Anim(CLAY_ID("LibPillAnim").id, (float)gLeftTab, 20.f);

    CLAY(CLAY_ID("Library"), {.layout = {COLM, .sizing = {CLAY_SIZING_FIXED(gLeftW), GROW}, .padding = {13, 13, 12, 12}, .childGap = 12}, PANEL}) {
        CLAY(CLAY_ID("LibHead"), {.layout = {.sizing = {GROW, FIT}, .padding = {4, 0, 0, 0}, .childGap = 10, .childAlignment = AL_Y}}) {
            Icon(I_LIBRARY, 22, C_DIM);
            LeftPanelTx("Library", 21.f, C_TEXT, 1);
            HSPACE
            Clay_ElementId imp = CLAY_ID("Import");
            Bs b = Interact(imp);
            if (b.clicked) PlutoRequestMediaImport();
            CLAY(imp, {.layout = {.sizing = {FIT, FIX(32)}, .padding = {13, 15, 0, 0}, .childGap = 6, .childAlignment = AL_Y},
                       .cornerRadius = CLAY_CORNER_RADIUS(9), .custom = {.customData = RaisedBtn(b, 9)}}) {
                Icon(I_PLUS, 14, C_DIM);
                LeftPanelTx("Import", 15.5f, C_TEXT, 0);
            }
        }
        /* sliding-pill segmented control (shares K_PILL with the right panel, 2 tabs) */
        CLAY(CLAY_ID("LibTabs"), {.layout = {.sizing = {GROW, FIX(40)}, .padding = CLAY_PADDING_ALL(4), .childGap = 4},
                                  .cornerRadius = CLAY_CORNER_RADIUS(13),
                                  .custom = {.customData = NC(K_PILL, C_CARD, C_CARD, C_CARD, pill, 0, 2)}}) {
            for (int i = 0; i < 2; i++) {
                if (TabBtn(CLAY_IDI("LibTab", i), i == 0 ? "Media" : "Audio", gLeftTab == i, 17.0f, 10, true) && gLeftTab != i) {
                    gLTabDir = i > gLeftTab ? 1 : -1; gLeftTab = i; gLTabT = gLTabE = 0.f; gAudT = gAudS = 0.f;
                }
            }
        }
        CLAY(CLAY_ID("LibBody"), {.layout = {.sizing = {GROW, GROW}, .childGap = 6}}) {
            CLAY(CLAY_ID("LibScroll"), {.layout = {COLM, .sizing = {GROW, GROW}},
                                        .clip = {.horizontal = true, .vertical = true,
                                                 .childOffset = {gLTabDir * (1.f - gLTabE) * LTAB_SLIDE_PX, -gAudS}}}) {
                if (gLeftTab == 0) MediaView(); else AudioView();
            }
            CLAY(CLAY_ID("LibBar"), {.layout = {.sizing = {CLAY_SIZING_FIXED(3), GROW}},
                                     .custom = {.customData = NC(K_SCROLLBAR, C_CARD, C_CARD, C_CARD, gLSbV, gLSbF, 0)}}) {}
        }
    }
}

