#pragma once

// Authentic 1998 LEGO Chess 9-slice modal windows & multi-profile registration UI.
// Included directly by game_main.cpp after AppState and core helpers are declared.

enum UiAct : int {
    ACT_NONE = 0,
    ACT_CONFIRM_YES = 1,
    ACT_CONFIRM_NO  = 2,
    // Registration ("Who's Playing?")
    ACT_REG_SELECT = 10,
    ACT_REG_NEW    = 11,
    ACT_REG_DELETE = 12,
    ACT_REG_ENTER  = 13,
    ACT_REG_CANCEL = 14,
    ACT_REG_PREV   = 15,
    ACT_REG_NEXT   = 16,
    // Quick Start Setup
    ACT_QS_THEME   = 20,
    ACT_QS_SCENE   = 21,
    ACT_QS_MODE    = 22,
    ACT_QS_SIDE    = 23,
    ACT_QS_DIFF    = 24,
    ACT_QS_START   = 25,
    ACT_QS_CANCEL  = 26,
    // Story Campaign
    ACT_STORY_THEME  = 30,
    ACT_STORY_LEVEL  = 31,
    ACT_STORY_CANCEL = 32,
    // Scrapbook
    ACT_SCRAP_PAGE   = 40,
    ACT_SCRAP_PREV   = 41,
    ACT_SCRAP_NEXT   = 42,
    ACT_SCRAP_WATCH  = 43,
    ACT_SCRAP_FILTER = 44,
    ACT_SCRAP_CLOSE  = 45,
    // Options / Settings
    ACT_OPT_TOGGLE = 50,
    ACT_OPT_CLOSE  = 51,
    // In-Game Options / Pause Menu
    ACT_IGM_SAVE       = 60,
    ACT_IGM_LOAD       = 61,
    ACT_IGM_OPTIONS    = 62,
    ACT_IGM_SWAP       = 63,
    ACT_IGM_QUICKSTART = 64,
    ACT_IGM_ROOM       = 65,
    ACT_IGM_RESUME     = 66,
    // Load Game
    ACT_LOAD_SELECT  = 70,
    ACT_LOAD_CONFIRM = 71,
    ACT_LOAD_DELETE  = 72,
    ACT_LOAD_CANCEL  = 73,
    // Game Over
    ACT_GO_NEXT   = 80,
    ACT_GO_REPLAY = 81,
    ACT_GO_ROOM   = 82,
};

static void showToast(const std::wstring& msg, float sec) {
    gApp.toastMsg = msg;
    gApp.toastTimer = sec;
    gApp.toastPanel.renderLines(
        gApp.ctx.Get(), {msg},
        RGB(28, 38, 66), RGB(224, 184, 70), RGB(255, 248, 210), 20, true, false);
}

static void syncActiveProfileToApp() {
    auto& prof = gApp.profiles.current();
    gApp.playerName = prof.name;
    gApp.tutorial.solvedMask = prof.puzzlesSolvedMask;
    gApp.regPanelDirty = true;
    gApp.roomBannerDirty = true;
    updateTitle();
}

static void openDialog(ActiveDialog dlg) {
    gApp.activeDialog = dlg;
    gApp.dialogDirty = true;
    gApp.hoverUiAction = -1;
    gApp.hoverUiParam = -1;
    if (dlg == DLG_QUICKSTART) {
        gApp.qsTheme = gApp.activeTheme;
        gApp.qsScene = gApp.themes[gApp.qsTheme].activeScene;
        gApp.qsVsAI = gApp.vsAI;
        gApp.qsHumanSide = (gApp.humanColor == chess::BLACK) ? 1 : 0;
        gApp.qsDifficulty = gApp.aiDifficulty;
    } else if (dlg == DLG_STORY) {
        gApp.storyTheme = (gApp.campaignTheme == THEME_WESTERN) ? THEME_WESTERN : THEME_PIRATES;
    } else if (dlg == DLG_LOADGAME) {
        gApp.cachedSaves = gApp.profiles.listSaves();
        gApp.selectedSaveIdx = 0;
    }
}

static void closeDialog() {
    gApp.activeDialog = DLG_NONE;
    gApp.dialogDirty = true;
    gApp.uiHits.clear();
    gApp.hoverUiAction = -1;
    gApp.hoverUiParam = -1;
}

static void triggerGameOverDialog(bool resignedByHuman) {
    auto st = gApp.engine.status();
    if (!resignedByHuman && st != chess::GameStatus::CheckmateWhiteWins &&
        st != chess::GameStatus::CheckmateBlackWins && st != chess::GameStatus::Stalemate) {
        return;
    }

    const wchar_t* oppName = L"The King";
    if (gApp.activeTheme == THEME_PIRATES)      oppName = L"Captain Redbeard";
    else if (gApp.activeTheme == THEME_WESTERN) oppName = L"The Bandit's Gang";

    bool humanWon = false;
    gApp.gameOverCanNextStage = false;

    if (resignedByHuman) {
        gApp.gameOverTitle = L"You Resigned!";
        gApp.gameOverSub = gApp.vsAI
            ? (std::wstring(oppName) + L" wins this match.")
            : ((gApp.engine.turn == chess::WHITE) ? L"Red Side wins by resignation!" : L"Blue Side wins by resignation!");
        playSfx(L"staunton\\Lose.wav");
    } else if (st == chess::GameStatus::Stalemate) {
        gApp.gameOverTitle = L"Stalemate — It's a Draw!";
        gApp.gameOverSub = L"No legal moves remain for either side.";
    } else {
        chess::Color winner = (st == chess::GameStatus::CheckmateWhiteWins) ? chess::WHITE : chess::BLACK;
        humanWon = (!gApp.vsAI) || (winner == gApp.humanColor);
        if (gApp.vsAI) {
            if (humanWon) {
                gApp.gameOverTitle = L"Checkmate! Congratulations, " + gApp.playerName + L"!";
                gApp.gameOverSub = L"You defeated " + std::wstring(oppName) + L"!";
                auto& prof = gApp.profiles.current();
                if (gApp.campaignMode) {
                    if (gApp.campaignTheme == THEME_PIRATES) {
                        int cleared = std::max(prof.pirateStage, (gApp.campaignStage % 3) + 1);
                        prof.pirateStage = std::min(3, cleared);
                        if (gApp.campaignStage % 3 < 2) gApp.gameOverCanNextStage = true;
                        else gApp.gameOverSub = L"You won the Pirate Adventure Certificate! Check your Scrapbook!";
                    } else if (gApp.campaignTheme == THEME_WESTERN) {
                        int cleared = std::max(prof.westernStage, (gApp.campaignStage % 3) + 1);
                        prof.westernStage = std::min(3, cleared);
                        if (gApp.campaignStage % 3 < 2) gApp.gameOverCanNextStage = true;
                        else gApp.gameOverSub = L"You won the Western Adventure Certificate! Check your Scrapbook!";
                    }
                } else if (gApp.activeTheme == THEME_STAUNTON) {
                    prof.stauntonWon = true;
                }
                gApp.profiles.save();
            } else {
                gApp.gameOverTitle = L"Checkmate!";
                gApp.gameOverSub = std::wstring(oppName) + L" won this match. Try again!";
            }
        } else {
            gApp.gameOverTitle = (winner == chess::WHITE) ? L"Checkmate — Blue Wins!" : L"Checkmate — Red Wins!";
            gApp.gameOverSub = L"Well played! Start another match or return to the Study.";
        }
    }
    openDialog(DLG_GAMEOVER);
}

// Draws LEGO Chess's authentic 9-slice wooden/gold window frame (Graphics\menubits\Menu-*.tga)
static void drawNineSliceDialog(float x, float y, float w, float h, float borderPx = 22.0f) {
    float b = std::min(borderPx, std::min(w * 0.25f, h * 0.25f));
    float mw = std::max(0.0f, w - b * 2.0f);
    float mh = std::max(0.0f, h - b * 2.0f);
    if (!gApp.ui.frameC) {
        drawOverlayRect(x - 4, y - 4, w + 8, h + 8, nullptr, {0.82f, 0.66f, 0.24f, 0.96f});
        drawOverlayRect(x, y, w, h, nullptr, {0.14f, 0.17f, 0.26f, 0.95f});
        return;
    }
    Vec4f tint{1.0f, 1.0f, 1.0f, 0.97f};
    drawOverlayRect(x,         y,         b,  b,  gApp.ui.frameTL.Get(), tint);
    drawOverlayRect(x + b,     y,         mw, b,  gApp.ui.frameT.Get(),  tint);
    drawOverlayRect(x + b + mw,y,         b,  b,  gApp.ui.frameTR.Get(), tint);
    drawOverlayRect(x,         y + b,     b,  mh, gApp.ui.frameL.Get(),  tint);
    drawOverlayRect(x + b,     y + b,     mw, mh, gApp.ui.frameC.Get(),  tint);
    drawOverlayRect(x + b + mw,y + b,     b,  mh, gApp.ui.frameR.Get(),  tint);
    drawOverlayRect(x,         y + b + mh,b,  b,  gApp.ui.frameBL.Get(), tint);
    drawOverlayRect(x + b,     y + b + mh,mw, b,  gApp.ui.frameB.Get(),  tint);
    drawOverlayRect(x + b + mw,y + b + mh,b,  b,  gApp.ui.frameBR.Get(), tint);
}

static void addUiHit(float x, float y, float w, float h, int action, int param = 0) {
    gApp.uiHits.push_back({x, y, w, h, action, param});
}

static bool isUiHovered(int action, int param = 0) {
    return gApp.hoverUiAction == action && gApp.hoverUiParam == param;
}

static void drawIconButton(float x, float y, float w, float h, ID3D11ShaderResourceView* srv,
                           int action, int param = 0, bool selected = false, float dimAlpha = 1.0f) {
    addUiHit(x, y, w, h, action, param);
    bool hov = isUiHovered(action, param);
    if (selected) {
        // Subtle crisp golden selection rim (doesn't look blocky behind circular TGA portraits)
        float r = 4.0f;
        Vec4f gold{0.96f, 0.80f, 0.24f, 0.92f};
        drawOverlayRect(x - r, y - r, w + r * 2.0f, r, gold.w > 0 ? nullptr : nullptr, gold);
        drawOverlayRect(x - r, y + h, w + r * 2.0f, r, nullptr, gold);
        drawOverlayRect(x - r, y, r, h, nullptr, gold);
        drawOverlayRect(x + w, y, r, h, nullptr, gold);
        drawOverlayRect(x, y, w, h, nullptr, {0.96f, 0.82f, 0.30f, 0.16f});
    } else if (hov) {
        drawOverlayRect(x - 2.0f, y - 2.0f, w + 4.0f, h + 4.0f, nullptr, {0.92f, 0.94f, 1.0f, 0.22f});
    }
    float pad = hov ? 2.5f : 0.0f;
    Vec4f tint = hov ? Vec4f{1.12f, 1.12f, 1.05f, 1.0f} : Vec4f{dimAlpha, dimAlpha, dimAlpha, 1.0f};
    if (srv) {
        drawOverlayRect(x - pad, y - pad, w + pad * 2.0f, h + pad * 2.0f, srv, tint);
    } else {
        drawOverlayRect(x, y, w, h, nullptr, {0.22f, 0.28f, 0.42f, 0.90f});
    }
}

// Renders the upgraded "Who's Playing?" Multi-Profile Registration UI over Registration Screen.msh
static void renderRegisterUi() {
    gApp.uiHits.clear();
    float scale = std::min(static_cast<float>(gApp.width) / 1180.0f, static_cast<float>(gApp.height) / 680.0f);
    scale = std::clamp(scale, 0.68f, 1.45f);
    const float lw = 860.0f, lh = 480.0f;
    float pw = lw * scale, ph = lh * scale;
    float px = (static_cast<float>(gApp.width) - pw) * 0.5f;
    float py = (static_cast<float>(gApp.height) - ph) * 0.46f;
    auto sx = [&](float vx) { return px + vx * scale; };
    auto sy = [&](float vy) { return py + vy * scale; };
    auto sw = [&](float vw) { return vw * scale; };
    auto sh = [&](float vh) { return vh * scale; };

    drawNineSliceDialog(px, py, pw, ph, 24.0f * scale);

    static bool lastBlink = false;
    bool blink = (static_cast<int>(gApp.timeSec * 2.2f) & 1) == 0;
    if (gApp.regPanelDirty || (gApp.regAddingNew && blink != lastBlink)) {
        lastBlink = blink;
        gApp.regPanelDirty = false;
        std::vector<lc::UiTextItem> items;
        items.push_back({40, 22, 780, 44, L"LEGO CHESS — WHO'S PLAYING?", RGB(255, 226, 128), 28, true, true});

        if (gApp.regAddingNew) {
            items.push_back({80, 96, 700, 38, L"Register a New Player in the King's Book:", RGB(248, 238, 206), 22, true, true});
            std::wstring field = L"Name:  " + gApp.regNewNameBuf + (blink ? L"_" : L" ");
            items.push_back({130, 164, 600, 68, field, RGB(44, 28, 12), 26, true, false, true, RGB(246, 234, 200), true, RGB(196, 152, 54)});
            items.push_back({80, 260, 700, 34, L"Type your name and press ENTER (or click the green Tick)", RGB(230, 220, 190), 18, true, true});
            items.push_back({250, 412, 160, 28, L"Confirm", RGB(220, 255, 200), 17, true, true});
            items.push_back({450, 412, 160, 28, L"Cancel",  RGB(255, 205, 205), 17, true, true});
        } else {
            items.push_back({60, 70, 740, 28, L"Select your name from the King's Register, or add a New Player:", RGB(238, 228, 198), 18, true, true});
            // Parchment list frame
            items.push_back({68, 108, 724, 248, L"", RGB(0, 0, 0), 16, true, false, true, RGB(242, 230, 196), true, RGB(148, 104, 42)});

            int total = static_cast<int>(gApp.profiles.profiles.size());
            const int maxVis = 5;
            gApp.regListScroll = std::clamp(gApp.regListScroll, 0, std::max(0, total - maxVis));
            for (int row = 0; row < maxVis && (gApp.regListScroll + row) < total; ++row) {
                int idx = gApp.regListScroll + row;
                const auto& prof = gApp.profiles.profiles[idx];
                bool sel = (idx == gApp.profiles.activeIdx);
                int ry = 118 + row * 46;
                wchar_t lineBuf[160];
                std::swprintf(lineBuf, 160, L"%s    [%zu/60 Clips  |  %d/3 Certs]",
                              prof.name.c_str(), prof.unlockedCutscenes.size(), prof.certCount());
                items.push_back({
                    82, ry, 696, 40, lineBuf,
                    sel ? RGB(255, 246, 205) : RGB(46, 30, 14),
                    20, false, sel,
                    true, sel ? RGB(42, 68, 122) : RGB(232, 218, 180),
                    true, sel ? RGB(238, 196, 68) : RGB(178, 146, 92)
                });
            }
            items.push_back({108, 434, 140, 26, L"New Player", RGB(220, 246, 255), 16, true, true});
            items.push_back({278, 434, 140, 26, L"Delete",     RGB(255, 216, 196), 16, true, true});
            items.push_back({456, 434, 140, 26, L"Play!",      RGB(210, 255, 196), 16, true, true});
            items.push_back({622, 434, 140, 26, L"Exit",       RGB(255, 206, 206), 16, true, true});
        }
        gApp.regPanel.renderItems(gApp.ctx.Get(), items);
    }

    drawOverlayRect(px, py, pw, ph, gApp.regPanel.srv.Get(), {1, 1, 1, 1});

    if (gApp.regAddingNew) {
        drawIconButton(sx(298), sy(338), sw(68), sh(68), gApp.ui.tick.Get(),  ACT_REG_ENTER,  0);
        drawIconButton(sx(494), sy(338), sw(68), sh(68), gApp.ui.cross.Get(), ACT_REG_CANCEL, 0);
    } else {
        int total = static_cast<int>(gApp.profiles.profiles.size());
        const int maxVis = 5;
        for (int row = 0; row < maxVis && (gApp.regListScroll + row) < total; ++row) {
            int idx = gApp.regListScroll + row;
            addUiHit(sx(82), sy(118 + row * 46), sw(696), sh(40), ACT_REG_SELECT, idx);
        }
        if (total > maxVis) {
            drawIconButton(sx(24),  sy(204), sw(38), sh(38), gApp.ui.pageLeft.Get(),  ACT_REG_PREV, 0);
            drawIconButton(sx(798), sy(204), sw(38), sh(38), gApp.ui.pageRight.Get(), ACT_REG_NEXT, 0);
        }
        drawIconButton(sx(148), sy(368), sw(60), sh(60), gApp.ui.plus.Get(),    ACT_REG_NEW,    0);
        drawIconButton(sx(318), sy(368), sw(60), sh(60), gApp.ui.dustbin.Get(), ACT_REG_DELETE, 0);
        drawIconButton(sx(494), sy(364), sw(66), sh(66), gApp.ui.tick.Get(),    ACT_REG_ENTER,  0);
        drawIconButton(sx(660), sy(364), sw(66), sh(66), gApp.ui.cross.Get(),   ACT_REG_CANCEL, 0);
    }
}

// Renders whichever modal dialog is active on top of any screen!
static void renderActiveModalDialog() {
    if (gApp.activeDialog == DLG_NONE) {
        // Still render transient toast notification (e.g., "Game Saved!") if active
        if (gApp.toastTimer > 0.0f && gApp.toastPanel.srv) {
            float tw = std::clamp(static_cast<float>(gApp.width) * 0.44f, 340.0f, 540.0f);
            float th = 48.0f;
            float tx = (static_cast<float>(gApp.width) - tw) * 0.5f;
            float ty = static_cast<float>(gApp.height) - th - 22.0f;
            drawOverlayRect(tx, ty, tw, th, gApp.toastPanel.srv.Get(), {1, 1, 1, 1});
        }
        return;
    }

    // Dim the underlying 3D scene so the dialog pops crisply
    drawOverlayRect(0, 0, static_cast<float>(gApp.width), static_cast<float>(gApp.height), nullptr, {0.0f, 0.0f, 0.0f, 0.54f});

    gApp.uiHits.clear();
    const float lw = 900.0f, lh = 560.0f;
    float scale = std::min(static_cast<float>(gApp.width) * 0.88f / lw, static_cast<float>(gApp.height) * 0.88f / lh);
    scale = std::clamp(scale, 0.62f, 1.45f);
    float dw = lw * scale, dh = lh * scale;
    float dx = (static_cast<float>(gApp.width) - dw) * 0.5f;
    float dy = (static_cast<float>(gApp.height) - dh) * 0.5f;
    auto sx = [&](float vx) { return dx + vx * scale; };
    auto sy = [&](float vy) { return dy + vy * scale; };
    auto sw = [&](float vw) { return vw * scale; };
    auto sh = [&](float vh) { return vh * scale; };

    // Confirmation dialogs use a compact centered frame
    if (gApp.activeDialog == DLG_CONFIRM_RESIGN ||
        gApp.activeDialog == DLG_CONFIRM_QUIT ||
        gApp.activeDialog == DLG_CONFIRM_EXIT_TO_ROOM ||
        gApp.activeDialog == DLG_CONFIRM_DELETE_PROFILE)
    {
        drawNineSliceDialog(sx(170), sy(130), sw(560), sh(290), 24.0f * scale);
        if (gApp.dialogDirty) {
            gApp.dialogDirty = false;
            std::wstring title = L"Confirm";
            std::wstring body  = L"Are you sure?";
            if (gApp.activeDialog == DLG_CONFIRM_RESIGN) {
                title = L"RESIGN MATCH";
                body  = L"Are you sure you want to resign?";
            } else if (gApp.activeDialog == DLG_CONFIRM_QUIT) {
                title = L"EXIT LEGO CHESS";
                body  = L"Are you sure you want to exit LEGO Chess?";
            } else if (gApp.activeDialog == DLG_CONFIRM_EXIT_TO_ROOM) {
                title = L"LEAVE MATCH";
                body  = L"Return to the King's Study?";
            } else if (gApp.activeDialog == DLG_CONFIRM_DELETE_PROFILE) {
                title = L"DELETE PLAYER";
                body  = L"Delete player \"" + gApp.profiles.current().name + L"\"?";
            }
            std::vector<lc::UiTextItem> items;
            items.push_back({195, 152, 510, 44, title, RGB(255, 224, 120), 26, true, true});
            items.push_back({195, 212, 510, 44, body,  RGB(252, 246, 224), 22, true, true});
            items.push_back({305, 366, 110, 28, L"Yes", RGB(205, 255, 196), 18, true, true});
            items.push_back({485, 366, 110, 28, L"No",  RGB(255, 200, 200), 18, true, true});
            gApp.dialogCanvas.renderItems(gApp.ctx.Get(), items);
        }
        drawOverlayRect(dx, dy, dw, dh, gApp.dialogCanvas.srv.Get(), {1, 1, 1, 1});
        drawIconButton(sx(326), sy(292), sw(68), sh(68), gApp.ui.tick.Get(),  ACT_CONFIRM_YES, 0);
        drawIconButton(sx(506), sy(292), sw(68), sh(68), gApp.ui.cross.Get(), ACT_CONFIRM_NO,  0);
        return;
    }

    // Full-size 9-slice window for rich menus
    drawNineSliceDialog(dx, dy, dw, dh, 24.0f * scale);

    if (gApp.activeDialog == DLG_QUICKSTART) {
        static const wchar_t* kDiffNames[4] = {L"Novice", L"Casual", L"Club", L"Master"};
        static const wchar_t* kBoardNames[3][3] = {
            {L"King's Study", L"", L""},
            {L"Garrison Town", L"Sea Battle", L"Treasure Island"},
            {L"Silver City", L"Rattlesnake Camp", L"Fort Legoredo"}
        };
        if (gApp.dialogDirty) {
            gApp.dialogDirty = false;
            std::vector<lc::UiTextItem> items;
            items.push_back({40, 18, 820, 42, L"QUICK START — MATCH SETUP", RGB(255, 226, 128), 26, true, true});
            items.push_back({46,  66, 380, 26, L"1. Select Theme", RGB(248, 236, 198), 18, true, true});
            items.push_back({474, 66, 380, 26, L"2. Select Board", RGB(248, 236, 198), 18, true, true});
            items.push_back({52,  198, 116, 22, L"Staunton", RGB(250, 244, 220), 15, true, true});
            items.push_back({178, 198, 116, 22, L"Pirates",  RGB(250, 244, 220), 15, true, true});
            items.push_back({304, 198, 116, 22, L"Western",  RGB(250, 244, 220), 15, true, true});

            int nBoards = gApp.themes[gApp.qsTheme].sceneCount;
            for (int i = 0; i < nBoards; ++i) {
                int bx = (nBoards == 1) ? 606 : (480 + i * 126);
                items.push_back({bx, 198, 116, 22, kBoardNames[gApp.qsTheme][i], RGB(250, 244, 220), 14, true, true});
            }

            items.push_back({46,  238, 380, 26, L"3. Players & Side", RGB(248, 236, 198), 18, true, true});
            items.push_back({474, 238, 380, 26, std::wstring(L"4. AI Difficulty: ") + kDiffNames[gApp.qsDifficulty - 1], RGB(248, 236, 198), 18, true, true});

            items.push_back({58,  274, 168, 42, L"vs Computer", gApp.qsVsAI ? RGB(255,244,180) : RGB(220,220,220), 17, true, true, true,
                             gApp.qsVsAI ? RGB(42, 74, 128) : RGB(38, 44, 60), true, gApp.qsVsAI ? RGB(240, 198, 66) : RGB(110, 118, 140)});
            items.push_back({244, 274, 168, 42, L"2 Players", !gApp.qsVsAI ? RGB(255,244,180) : RGB(220,220,220), 17, true, true, true,
                             !gApp.qsVsAI ? RGB(42, 74, 128) : RGB(38, 44, 60), true, !gApp.qsVsAI ? RGB(240, 198, 66) : RGB(110, 118, 140)});
            items.push_back({94,  426, 110, 24, (gApp.qsTheme == THEME_STAUNTON) ? L"Play White" : L"Play Blue", RGB(195, 228, 255), 15, true, true});
            items.push_back({262, 426, 110, 24, (gApp.qsTheme == THEME_STAUNTON) ? L"Play Black" : L"Play Red",  RGB(255, 198, 198), 15, true, true});

            for (int d = 1; d <= 4; ++d) {
                bool sel = (gApp.qsDifficulty == d);
                items.push_back({474 + (d - 1) * 96, 368, 88, 36, kDiffNames[d - 1],
                                 sel ? RGB(255, 244, 180) : RGB(215, 215, 215), 15, true, true, true,
                                 sel ? RGB(44, 82, 134) : RGB(36, 42, 58), true, sel ? RGB(240, 198, 66) : RGB(110, 118, 140)});
            }

            items.push_back({295, 514, 120, 26, L"Start Match", RGB(205, 255, 195), 17, true, true});
            items.push_back({485, 514, 120, 26, L"Cancel",      RGB(255, 200, 200), 17, true, true});
            gApp.dialogCanvas.renderItems(gApp.ctx.Get(), items);
        }

        // Theme cards
        for (int t = 0; t < 3; ++t) {
            drawIconButton(sx(62 + t * 126), sy(98), sw(96), sh(96), gApp.ui.themePic[t].Get(),
                           ACT_QS_THEME, t, gApp.qsTheme == t);
        }
        // Board cards for chosen theme
        int nBoards = gApp.themes[gApp.qsTheme].sceneCount;
        for (int b = 0; b < nBoards; ++b) {
            float bx = (nBoards == 1) ? 616.0f : (490.0f + b * 126.0f);
            drawIconButton(sx(bx), sy(98), sw(96), sh(96), gApp.ui.boardPic[gApp.qsTheme][b].Get(),
                           ACT_QS_SCENE, b, gApp.qsScene == b);
        }
        // King side selector icons
        drawIconButton(sx(108), sy(332), sw(84), sh(88), gApp.ui.kingSide[gApp.qsTheme][0].Get(), ACT_QS_SIDE, 0, gApp.qsHumanSide == 0);
        drawIconButton(sx(276), sy(332), sw(84), sh(88), gApp.ui.kingSide[gApp.qsTheme][1].Get(), ACT_QS_SIDE, 1, gApp.qsHumanSide == 1);
        // Authentic Dunce -> SlideBar -> Clever visual
        if (gApp.ui.dunceIcon)  drawOverlayRect(sx(482), sy(284), sw(58), sh(58), gApp.ui.dunceIcon.Get(),  {1,1,1,1});
        if (gApp.ui.slideMid)   drawOverlayRect(sx(546), sy(300), sw(236), sh(26), gApp.ui.slideMid.Get(),  {1,1,1,1});
        if (gApp.ui.cleverIcon) drawOverlayRect(sx(788), sy(284), sw(58), sh(58), gApp.ui.cleverIcon.Get(), {1,1,1,1});
        if (gApp.ui.slideBall) {
            float ballX = 556.0f + static_cast<float>(gApp.qsDifficulty - 1) * 66.0f;
            drawOverlayRect(sx(ballX), sy(292), sw(40), sh(40), gApp.ui.slideBall.Get(), {1,1,1,1});
        }

        // Composite crisp labels & mode pills
        drawOverlayRect(dx, dy, dw, dh, gApp.dialogCanvas.srv.Get(), {1, 1, 1, 1});
        addUiHit(sx(58),  sy(274), sw(168), sh(42), ACT_QS_MODE, 0);
        addUiHit(sx(244), sy(274), sw(168), sh(42), ACT_QS_MODE, 1);
        for (int d = 1; d <= 4; ++d) {
            addUiHit(sx(474 + (d - 1) * 96), sy(368), sw(88), sh(36), ACT_QS_DIFF, d);
        }
        drawIconButton(sx(322), sy(446), sw(66), sh(66), gApp.ui.tick.Get(),  ACT_QS_START,  0);
        drawIconButton(sx(512), sy(446), sw(66), sh(66), gApp.ui.cross.Get(), ACT_QS_CANCEL, 0);
        return;
    }

    if (gApp.activeDialog == DLG_STORY) {
        const auto& prof = gApp.profiles.current();
        int cleared = (gApp.storyTheme == THEME_PIRATES) ? prof.pirateStage : prof.westernStage;
        static const wchar_t* kPirNames[3] = {L"Level 1: Garrison Town", L"Level 2: Sea Battle", L"Level 3: Treasure Island"};
        static const wchar_t* kWesNames[3] = {L"Level 1: Silver City", L"Level 2: Rattlesnake Camp", L"Level 3: Fort Legoredo"};
        const wchar_t** lvNames = (gApp.storyTheme == THEME_PIRATES) ? kPirNames : kWesNames;

        if (gApp.dialogDirty) {
            gApp.dialogDirty = false;
            std::vector<lc::UiTextItem> items;
            items.push_back({40, 20, 820, 42, L"STORY MODE — CHOOSE YOUR ADVENTURE", RGB(255, 226, 128), 26, true, true});
            items.push_back({185, 212, 220, 28, L"Pirates Adventure", (gApp.storyTheme == THEME_PIRATES) ? RGB(255,230,120) : RGB(220,220,220), 19, true, true});
            items.push_back({495, 212, 220, 28, L"Western Adventure", (gApp.storyTheme == THEME_WESTERN) ? RGB(255,230,120) : RGB(220,220,220), 19, true, true});
            items.push_back({60, 250, 780, 28, L"Click any level below to begin that stage:", RGB(242, 232, 198), 18, true, true});
            for (int lv = 0; lv < 3; ++lv) {
                int lx = 90 + lv * 255;
                items.push_back({lx - 15, 420, 240, 26, lvNames[lv], RGB(255, 246, 210), 16, true, true});
                std::wstring status = (lv < cleared) ? L"COMPLETED!" : ((lv == cleared) ? L"NEXT STAGE" : L"PLAYABLE");
                COLORREF scol = (lv < cleared) ? RGB(160, 255, 165) : RGB(255, 222, 130);
                items.push_back({lx - 15, 446, 240, 22, status, scol, 14, true, true});
            }
            items.push_back({390, 520, 120, 24, L"Back", RGB(255, 210, 210), 16, true, true});
            gApp.dialogCanvas.renderItems(gApp.ctx.Get(), items);
        }
        drawIconButton(sx(235), sy(78), sw(124), sh(124), gApp.ui.themePic[THEME_PIRATES].Get(), ACT_STORY_THEME, THEME_PIRATES, gApp.storyTheme == THEME_PIRATES);
        drawIconButton(sx(545), sy(78), sw(124), sh(124), gApp.ui.themePic[THEME_WESTERN].Get(), ACT_STORY_THEME, THEME_WESTERN, gApp.storyTheme == THEME_WESTERN);
        for (int lv = 0; lv < 3; ++lv) {
            float lx = 135.0f + lv * 255.0f;
            drawIconButton(sx(lx), sy(286), sw(128), sh(128), gApp.ui.boardPic[gApp.storyTheme][lv].Get(), ACT_STORY_LEVEL, lv, lv == cleared);
        }
        drawOverlayRect(dx, dy, dw, dh, gApp.dialogCanvas.srv.Get(), {1, 1, 1, 1});
        drawIconButton(sx(424), sy(468), sw(52), sh(52), gApp.ui.cross.Get(), ACT_STORY_CANCEL, 0);
        return;
    }

    if (gApp.activeDialog == DLG_SCRAPBOOK) {
        const auto& prof = gApp.profiles.current();
        if (gApp.dialogDirty) {
            gApp.dialogDirty = false;
            std::vector<lc::UiTextItem> items;
            wchar_t hdr[160];
            if (gApp.scrapPage == 0)
                std::swprintf(hdr, 160, L"SCRAPBOOK — PIRATES CUTSCENES (%zu/60 Unlocked)", prof.unlockedCutscenes.size());
            else if (gApp.scrapPage == 1)
                std::swprintf(hdr, 160, L"SCRAPBOOK — WESTERN CUTSCENES (%zu/60 Unlocked)", prof.unlockedCutscenes.size());
            else
                std::swprintf(hdr, 160, L"SCRAPBOOK — %s's VICTORY CERTIFICATES (%d/3)", prof.name.c_str(), prof.certCount());
            items.push_back({40, 18, 820, 38, hdr, RGB(255, 226, 128), 24, true, true});

            const wchar_t* tabs[3] = {L"Pirates (30)", L"Western (30)", L"Certificates"};
            for (int t = 0; t < 3; ++t) {
                bool sel = (gApp.scrapPage == t);
                items.push_back({155 + t * 200, 62, 184, 34, tabs[t],
                                 sel ? RGB(255, 244, 180) : RGB(220, 220, 220), 16, true, true, true,
                                 sel ? RGB(44, 78, 132) : RGB(36, 42, 58), true, sel ? RGB(240, 198, 66) : RGB(115, 122, 145)});
            }

            if (gApp.scrapPage < 2) {
                items.push_back({60, 468, 520, 30, L"Click any thumbnail to watch its 3D capture cutscene!", RGB(244, 234, 196), 16, false, true});
                items.push_back({590, 466, 250, 34, gApp.scrapShowAll ? L"Mode: Watch All" : L"Mode: Unlocked Only",
                                 RGB(255, 240, 185), 15, true, true, true, RGB(46, 64, 96), true, RGB(220, 182, 70)});
            } else {
                items.push_back({72,  400, 232, 28, prof.pirateStage >= 3 ? L"Pirate Admiral — EARNED!" : L"Pirate Cert (Beat 3 Stages)",
                                 prof.pirateStage >= 3 ? RGB(170, 255, 175) : RGB(225, 215, 190), 15, true, true});
                items.push_back({334, 400, 232, 28, prof.westernStage >= 3 ? L"Western Sheriff — EARNED!" : L"Western Cert (Beat 3 Stages)",
                                 prof.westernStage >= 3 ? RGB(170, 255, 175) : RGB(225, 215, 190), 15, true, true});
                items.push_back({596, 400, 232, 28, prof.stauntonWon ? L"Chess Champion — EARNED!" : L"Staunton Cert (Win Classic)",
                                 prof.stauntonWon ? RGB(170, 255, 175) : RGB(225, 215, 190), 15, true, true});
            }
            gApp.dialogCanvas.renderItems(gApp.ctx.Get(), items);
        }

        if (gApp.scrapPage < 2) {
            static const char* kAttLow[6] = {"pawn", "rook", "knight", "bishop", "queen", "king"};
            static const char* kVicLow[5] = {"pawn", "rook", "knight", "bishop", "queen"};
            const char* pfx = (gApp.scrapPage == 0) ? "pirates/" : "western/";
            // 6 columns (attacker) x 5 rows (victim) = 30 thumbnails
            for (int r = 0; r < 5; ++r) {
                for (int c = 0; c < 6; ++c) {
                    int idx = c * 5 + r;
                    std::string key = std::string(pfx) + kAttLow[c] + "v" + kVicLow[r];
                    bool unlocked = prof.unlockedCutscenes.count(key) > 0;
                    float tx = 148.0f + c * 102.0f;
                    float ty = 110.0f + r * 68.0f;
                    float dim = unlocked ? 1.0f : (gApp.scrapShowAll ? 0.65f : 0.28f);
                    drawIconButton(sx(tx), sy(ty), sw(60), sh(60), gApp.ui.scrapThumbs[gApp.scrapPage][idx].Get(),
                                   ACT_SCRAP_WATCH, idx, unlocked, dim);
                }
            }
        } else {
            // 3 Certificates + earned royal wax Seal!
            bool earned[3] = {prof.pirateStage >= 3, prof.westernStage >= 3, prof.stauntonWon};
            ID3D11ShaderResourceView* certs[3] = {gApp.ui.certPirate.Get(), gApp.ui.certWestern.Get(), gApp.ui.certStaunton.Get()};
            for (int i = 0; i < 3; ++i) {
                float cx = 82.0f + i * 262.0f;
                float dim = earned[i] ? 1.0f : 0.35f;
                if (certs[i]) drawOverlayRect(sx(cx), sy(142), sw(212), sh(244), certs[i], {dim, dim, dim, 1.0f});
                if (earned[i] && gApp.ui.certSeal) {
                    drawOverlayRect(sx(cx + 136), sy(310), sw(68), sh(68), gApp.ui.certSeal.Get(), {1,1,1,1});
                }
            }
        }

        drawOverlayRect(dx, dy, dw, dh, gApp.dialogCanvas.srv.Get(), {1, 1, 1, 1});
        for (int t = 0; t < 3; ++t) addUiHit(sx(155 + t * 200), sy(62), sw(184), sh(34), ACT_SCRAP_PAGE, t);
        if (gApp.scrapPage < 2) addUiHit(sx(590), sy(466), sw(250), sh(34), ACT_SCRAP_FILTER, 0);
        drawIconButton(sx(34),  sy(250), sw(58), sh(58), gApp.ui.pageLeft.Get(),  ACT_SCRAP_PREV,  0);
        drawIconButton(sx(808), sy(250), sw(58), sh(58), gApp.ui.pageRight.Get(), ACT_SCRAP_NEXT,  0);
        drawIconButton(sx(420), sy(492), sw(56), sh(56), gApp.ui.cross.Get(),     ACT_SCRAP_CLOSE, 0);
        return;
    }

    if (gApp.activeDialog == DLG_OPTIONS) {
        static const wchar_t* kDiffNames[4] = {L"Novice", L"Casual", L"Club", L"Master"};
        struct OptRow { const wchar_t* label; std::wstring val; bool on; };
        OptRow rows[8] = {
            {L"Background Music",       gApp.musicEnabled     ? L"ON" : L"OFF", gApp.musicEnabled},
            {L"Sound Effects & Voices", gApp.soundEnabled     ? L"ON" : L"OFF", gApp.soundEnabled},
            {L"Animated Advisors",      gApp.advisorVisible   ? L"ON" : L"OFF", gApp.advisorVisible},
            {L"3D Capture Cutscenes",   gApp.cutscenesEnabled ? L"ON" : L"OFF", gApp.cutscenesEnabled},
            {L"Cinematic Follow-Cam",   gApp.followCamEnabled ? L"ON" : L"OFF", gApp.followCamEnabled},
            {L"Show Possible Moves",    gApp.showHints        ? L"ON" : L"OFF", gApp.showHints},
            {L"3D Environment Scenery", gApp.showScenery      ? L"ON" : L"OFF", gApp.showScenery},
            {L"AI Difficulty Level",    kDiffNames[gApp.aiDifficulty - 1],      true},
        };
        if (gApp.dialogDirty) {
            gApp.dialogDirty = false;
            std::vector<lc::UiTextItem> items;
            items.push_back({40, 22, 820, 42, L"SETTINGS & OPTIONS", RGB(255, 226, 128), 26, true, true});
            for (int i = 0; i < 8; ++i) {
                int col = i / 4;
                int row = i % 4;
                int bx = 56 + col * 410;
                int by = 92 + row * 84;
                items.push_back({bx, by, 380, 64, L"", RGB(0,0,0), 16, false, false, true, RGB(34, 42, 62), true, RGB(154, 132, 74)});
                items.push_back({bx + 12, by + 12, 236, 40, rows[i].label, RGB(250, 244, 218), 18, false, true});
                items.push_back({bx + 258, by + 14, 108, 36, rows[i].val,
                                 rows[i].on ? RGB(220, 255, 200) : RGB(255, 200, 200), 17, true, true, true,
                                 rows[i].on ? RGB(38, 98, 52) : RGB(112, 42, 42), true, RGB(226, 190, 80)});
            }
            items.push_back({390, 514, 120, 26, L"Done", RGB(210, 255, 200), 17, true, true});
            gApp.dialogCanvas.renderItems(gApp.ctx.Get(), items);
        }
        drawOverlayRect(dx, dy, dw, dh, gApp.dialogCanvas.srv.Get(), {1, 1, 1, 1});
        for (int i = 0; i < 8; ++i) {
            int col = i / 4, row = i % 4;
            addUiHit(sx(56 + col * 410), sy(92 + row * 84), sw(380), sh(64), ACT_OPT_TOGGLE, i);
        }
        drawIconButton(sx(418), sy(446), sw(64), sh(64), gApp.ui.tick.Get(), ACT_OPT_CLOSE, 0);
        return;
    }

    if (gApp.activeDialog == DLG_IN_GAME_MENU) {
        if (gApp.dialogDirty) {
            gApp.dialogDirty = false;
            std::vector<lc::UiTextItem> items;
            items.push_back({40, 22, 820, 42, L"GAME OPTIONS MENU", RGB(255, 226, 128), 26, true, true});
            struct BtnLbl { int x, y; const wchar_t* txt; };
            BtnLbl lbls[6] = {
                {110, 214, L"Save Game"},     {360, 214, L"Load Game"},       {610, 214, L"Settings"},
                {110, 394, L"Swap Sides"},    {360, 394, L"New / Quick Start"},{610, 394, L"King's Study"},
            };
            for (const auto& l : lbls) {
                items.push_back({l.x, l.y, 180, 30, l.txt, RGB(252, 244, 215), 18, true, true});
            }
            items.push_back({375, 514, 150, 26, L"Resume Match", RGB(205, 255, 200), 17, true, true});
            gApp.dialogCanvas.renderItems(gApp.ctx.Get(), items);
        }
        drawIconButton(sx(148), sy(100), sw(104), sh(104), gApp.ui.iconSave.Get(),    ACT_IGM_SAVE,       0);
        drawIconButton(sx(398), sy(100), sw(104), sh(104), gApp.ui.iconLoad.Get(),    ACT_IGM_LOAD,       0);
        drawIconButton(sx(648), sy(100), sw(104), sh(104), gApp.ui.iconOptions.Get(), ACT_IGM_OPTIONS,    0);
        drawIconButton(sx(148), sy(280), sw(104), sh(104), gApp.ui.iconSwap.Get(),    ACT_IGM_SWAP,       0);
        drawIconButton(sx(398), sy(280), sw(104), sh(104), gApp.ui.iconSetup.Get(),   ACT_IGM_QUICKSTART, 0);
        drawIconButton(sx(648), sy(280), sw(104), sh(104), gApp.ui.cross.Get(),       ACT_IGM_ROOM,       0);
        drawOverlayRect(dx, dy, dw, dh, gApp.dialogCanvas.srv.Get(), {1, 1, 1, 1});
        drawIconButton(sx(418), sy(446), sw(64), sh(64), gApp.ui.tick.Get(), ACT_IGM_RESUME, 0);
        return;
    }

    if (gApp.activeDialog == DLG_LOADGAME) {
        if (gApp.dialogDirty) {
            gApp.dialogDirty = false;
            std::vector<lc::UiTextItem> items;
            items.push_back({40, 22, 820, 42, L"LOAD SAVED GAME", RGB(255, 226, 128), 26, true, true});
            items.push_back({64, 80, 772, 344, L"", RGB(0,0,0), 16, false, false, true, RGB(242, 230, 196), true, RGB(154, 112, 46)});
            if (gApp.cachedSaves.empty()) {
                items.push_back({80, 220, 740, 44, L"No saved games yet. Open the Options menu (!) during a match to Save!", RGB(76, 52, 24), 20, true, false});
            } else {
                int maxShow = std::min(6, static_cast<int>(gApp.cachedSaves.size()));
                for (int i = 0; i < maxShow; ++i) {
                    const auto& s = gApp.cachedSaves[i];
                    bool sel = (i == gApp.selectedSaveIdx);
                    std::wstring txt(s.label.begin(), s.label.end());
                    if (!s.timestamp.empty()) {
                        txt += L"   (" + std::wstring(s.timestamp.begin(), s.timestamp.end()) + L")";
                    }
                    items.push_back({
                        80, 96 + i * 52, 740, 44, txt,
                        sel ? RGB(255, 246, 200) : RGB(44, 28, 12), 18, false, sel,
                        true, sel ? RGB(42, 72, 126) : RGB(232, 218, 180),
                        true, sel ? RGB(238, 196, 68) : RGB(178, 146, 92)
                    });
                }
            }
            items.push_back({220, 514, 120, 26, L"Delete", RGB(255, 214, 194), 17, true, true});
            items.push_back({390, 514, 120, 26, L"Load",   RGB(210, 255, 196), 17, true, true});
            items.push_back({560, 514, 120, 26, L"Cancel", RGB(255, 202, 202), 17, true, true});
            gApp.dialogCanvas.renderItems(gApp.ctx.Get(), items);
        }
        drawOverlayRect(dx, dy, dw, dh, gApp.dialogCanvas.srv.Get(), {1, 1, 1, 1});
        int maxShow = std::min(6, static_cast<int>(gApp.cachedSaves.size()));
        for (int i = 0; i < maxShow; ++i) {
            addUiHit(sx(80), sy(96 + i * 52), sw(740), sh(44), ACT_LOAD_SELECT, i);
        }
        drawIconButton(sx(248), sy(446), sw(62), sh(62), gApp.ui.dustbin.Get(), ACT_LOAD_DELETE,  0);
        drawIconButton(sx(418), sy(446), sw(64), sh(64), gApp.ui.tick.Get(),    ACT_LOAD_CONFIRM, 0);
        drawIconButton(sx(588), sy(446), sw(64), sh(64), gApp.ui.cross.Get(),   ACT_LOAD_CANCEL,  0);
        return;
    }

    if (gApp.activeDialog == DLG_GAMEOVER) {
        if (gApp.dialogDirty) {
            gApp.dialogDirty = false;
            std::vector<lc::UiTextItem> items;
            items.push_back({40, 82,  820, 52, gApp.gameOverTitle, RGB(255, 228, 118), 30, true, true});
            items.push_back({60, 160, 780, 44, gApp.gameOverSub,   RGB(250, 244, 220), 22, true, true});
            if (gApp.gameOverCanNextStage) {
                items.push_back({280, 256, 340, 54, L"Continue to Next Story Level!", RGB(255, 248, 200), 20, true, true, true, RGB(42, 108, 56), true, RGB(240, 204, 72)});
            }
            items.push_back({270, 444, 150, 28, L"Play Again",    RGB(210, 255, 200), 18, true, true});
            items.push_back({480, 444, 160, 28, L"King's Study",  RGB(255, 214, 194), 18, true, true});
            gApp.dialogCanvas.renderItems(gApp.ctx.Get(), items);
        }
        drawOverlayRect(dx, dy, dw, dh, gApp.dialogCanvas.srv.Get(), {1, 1, 1, 1});
        if (gApp.gameOverCanNextStage) {
            addUiHit(sx(280), sy(256), sw(340), sh(54), ACT_GO_NEXT, 0);
        }
        drawIconButton(sx(312), sy(368), sw(68), sh(68), gApp.ui.tick.Get(),  ACT_GO_REPLAY, 0);
        drawIconButton(sx(526), sy(368), sw(68), sh(68), gApp.ui.cross.Get(), ACT_GO_ROOM,   0);
        return;
    }
}

static bool hitTestUiRects(int mx, int my, int& outAction, int& outParam) {
    for (int i = static_cast<int>(gApp.uiHits.size()) - 1; i >= 0; --i) {
        const auto& r = gApp.uiHits[i];
        if (mx >= r.x && mx <= r.x + r.w && my >= r.y && my <= r.y + r.h) {
            outAction = r.action;
            outParam  = r.param;
            return true;
        }
    }
    return false;
}

static void handleUiAction(int action, int param) {
    switch (action) {
        // ---- Confirmation dialogs ----
        case ACT_CONFIRM_YES:
            playSfx(L"menus\\sounds\\Ok.wav");
            if (gApp.activeDialog == DLG_CONFIRM_RESIGN) {
                closeDialog();
                triggerGameOverDialog(true);
            } else if (gApp.activeDialog == DLG_CONFIRM_QUIT) {
                saveSettings();
                gApp.profiles.save();
                PostQuitMessage(0);
            } else if (gApp.activeDialog == DLG_CONFIRM_EXIT_TO_ROOM) {
                closeDialog();
                enterScreen(SCREEN_KINGS_ROOM, false);
            } else if (gApp.activeDialog == DLG_CONFIRM_DELETE_PROFILE) {
                gApp.profiles.deleteProfile(gApp.profiles.activeIdx);
                syncActiveProfileToApp();
                closeDialog();
            }
            break;
        case ACT_CONFIRM_NO:
            playSfx(L"menus\\sounds\\Cancel.wav");
            closeDialog();
            break;

        // ---- Registration ("Who's Playing?") ----
        case ACT_REG_SELECT:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.profiles.activeIdx = std::clamp(param, 0, static_cast<int>(gApp.profiles.profiles.size()) - 1);
            gApp.profiles.save();
            syncActiveProfileToApp();
            break;
        case ACT_REG_PREV:
            gApp.regListScroll = std::max(0, gApp.regListScroll - 1);
            gApp.regPanelDirty = true;
            break;
        case ACT_REG_NEXT:
            gApp.regListScroll = std::min(std::max(0, static_cast<int>(gApp.profiles.profiles.size()) - 5), gApp.regListScroll + 1);
            gApp.regPanelDirty = true;
            break;
        case ACT_REG_NEW:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.regAddingNew = true;
            gApp.regNewNameBuf.clear();
            gApp.regPanelDirty = true;
            break;
        case ACT_REG_DELETE:
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_CONFIRM_DELETE_PROFILE);
            break;
        case ACT_REG_ENTER:
            playSfx(L"menus\\sounds\\Ok.wav");
            if (gApp.regAddingNew) {
                gApp.profiles.addOrSelectProfile(gApp.regNewNameBuf);
                gApp.regAddingNew = false;
                gApp.regNewNameBuf.clear();
                syncActiveProfileToApp();
            } else {
                syncActiveProfileToApp();
                saveSettings();
                enterScreen(SCREEN_KINGS_ROOM, true);
            }
            break;
        case ACT_REG_CANCEL:
            playSfx(L"menus\\sounds\\Cancel.wav");
            if (gApp.regAddingNew) {
                gApp.regAddingNew = false;
                gApp.regNewNameBuf.clear();
                gApp.regPanelDirty = true;
            } else {
                openDialog(DLG_CONFIRM_QUIT);
            }
            break;

        // ---- Quick Start Match Setup ----
        case ACT_QS_THEME:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.qsTheme = std::clamp(param, 0, THEME_COUNT - 1);
            gApp.qsScene = std::clamp(gApp.qsScene, 0, std::max(0, gApp.themes[gApp.qsTheme].sceneCount - 1));
            gApp.dialogDirty = true;
            break;
        case ACT_QS_SCENE:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.qsScene = std::clamp(param, 0, std::max(0, gApp.themes[gApp.qsTheme].sceneCount - 1));
            gApp.dialogDirty = true;
            break;
        case ACT_QS_MODE:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.qsVsAI = (param == 0);
            gApp.dialogDirty = true;
            break;
        case ACT_QS_SIDE:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.qsHumanSide = (param != 0) ? 1 : 0;
            gApp.dialogDirty = true;
            break;
        case ACT_QS_DIFF:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.qsDifficulty = std::clamp(param, 1, 4);
            gApp.dialogDirty = true;
            break;
        case ACT_QS_START:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.tutorial.active = false;
            gApp.campaignMode = false;
            gApp.activeTheme = gApp.qsTheme;
            gApp.themes[gApp.activeTheme].activeScene = gApp.qsScene;
            gApp.vsAI = gApp.qsVsAI;
            gApp.humanColor = (gApp.qsHumanSide == 1) ? chess::BLACK : chess::WHITE;
            gApp.aiDifficulty = gApp.qsDifficulty;
            closeDialog();
            resetGame();
            enterScreen(SCREEN_GAME, false);
            if (gApp.musicEnabled) updateMusic();
            saveSettings();
            break;
        case ACT_QS_CANCEL:
            playSfx(L"menus\\sounds\\Cancel.wav");
            closeDialog();
            break;

        // ---- Story Campaign ----
        case ACT_STORY_THEME:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.storyTheme = (param == THEME_WESTERN) ? THEME_WESTERN : THEME_PIRATES;
            gApp.dialogDirty = true;
            break;
        case ACT_STORY_LEVEL: {
            playSfx(L"menus\\sounds\\Ok.wav");
            int base = (gApp.storyTheme == THEME_WESTERN) ? 3 : 0;
            gApp.campaignTheme = gApp.storyTheme;
            gApp.humanColor = chess::WHITE;
            closeDialog();
            startCampaignStage(base + std::clamp(param, 0, 2));
            break;
        }
        case ACT_STORY_CANCEL:
            playSfx(L"menus\\sounds\\Cancel.wav");
            closeDialog();
            break;

        // ---- Scrapbook ----
        case ACT_SCRAP_PAGE:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.scrapPage = std::clamp(param, 0, 2);
            gApp.dialogDirty = true;
            break;
        case ACT_SCRAP_PREV:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.scrapPage = (gApp.scrapPage + 2) % 3;
            gApp.dialogDirty = true;
            break;
        case ACT_SCRAP_NEXT:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.scrapPage = (gApp.scrapPage + 1) % 3;
            gApp.dialogDirty = true;
            break;
        case ACT_SCRAP_FILTER:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.scrapShowAll = !gApp.scrapShowAll;
            gApp.dialogDirty = true;
            break;
        case ACT_SCRAP_WATCH: {
            static const char* kAttLow[6] = {"pawn", "rook", "knight", "bishop", "queen", "king"};
            static const char* kVicLow[5] = {"pawn", "rook", "knight", "bishop", "queen"};
            int a = std::clamp(param / 5, 0, 5);
            int v = std::clamp(param % 5, 0, 4);
            int tid = (gApp.scrapPage == 0) ? THEME_PIRATES : THEME_WESTERN;
            std::string matchup = std::string(kAttLow[a]) + "v" + kVicLow[v];
            std::string fullKey = std::string(tid == THEME_PIRATES ? "pirates/" : "western/") + matchup;
            if (!gApp.scrapShowAll && gApp.profiles.current().unlockedCutscenes.count(fullKey) == 0) {
                playSfx(L"menus\\sounds\\Cancel.wav");
                showToast(L"Unlock this clip by capturing in Pirates/Western, or switch to 'Watch All'!");
                break;
            }
            gApp.returnDialogAfterCutscene = DLG_SCRAPBOOK;
            gApp.returnScreenAfterCutscene = gApp.screen;
            closeDialog();
            gApp.screen = SCREEN_GAME;
            if (!startCaptureCutscene(tid, matchup)) {
                gApp.screen = gApp.returnScreenAfterCutscene;
                openDialog(DLG_SCRAPBOOK);
            }
            break;
        }
        case ACT_SCRAP_CLOSE:
            playSfx(L"menus\\sounds\\Cancel.wav");
            closeDialog();
            break;

        // ---- Settings / Options ----
        case ACT_OPT_TOGGLE:
            playSfx(L"menus\\sounds\\Ok.wav");
            if (param == 0) { gApp.musicEnabled = !gApp.musicEnabled; updateMusic(); }
            else if (param == 1) { gApp.soundEnabled = !gApp.soundEnabled; }
            else if (param == 2) { gApp.advisorVisible = !gApp.advisorVisible; if (gApp.screen == SCREEN_GAME) refreshAdvisorVideo(); }
            else if (param == 3) { gApp.cutscenesEnabled = !gApp.cutscenesEnabled; }
            else if (param == 4) { gApp.followCamEnabled = !gApp.followCamEnabled; if (!gApp.followCamEnabled) gApp.followCamBlend = 0.0f; }
            else if (param == 5) { gApp.showHints = !gApp.showHints; }
            else if (param == 6) { gApp.showScenery = !gApp.showScenery; }
            else if (param == 7) { gApp.aiDifficulty = (gApp.aiDifficulty % 4) + 1; }
            saveSettings();
            updateTitle();
            gApp.dialogDirty = true;
            break;
        case ACT_OPT_CLOSE:
            playSfx(L"menus\\sounds\\Ok.wav");
            closeDialog();
            break;

        // ---- In-Game Options / Pause Menu ----
        case ACT_IGM_SAVE: {
            playSfx(L"menus\\sounds\\Ok.wav");
            std::string savedPath;
            if (gApp.profiles.saveGame(
                    gApp.engine, gApp.profiles.current().narrowName(),
                    gApp.activeTheme, gApp.themes[gApp.activeTheme].activeScene,
                    gApp.vsAI, gApp.aiDifficulty,
                    gApp.campaignMode, gApp.campaignTheme, gApp.campaignStage, savedPath)) {
                closeDialog();
                showToast(L"Game saved to Treasure Chest!");
            } else {
                showToast(L"Could not save game.");
            }
            break;
        }
        case ACT_IGM_LOAD:
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_LOADGAME);
            break;
        case ACT_IGM_OPTIONS:
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_OPTIONS);
            break;
        case ACT_IGM_SWAP:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.humanColor = (gApp.humanColor == chess::WHITE) ? chess::BLACK : chess::WHITE;
            gApp.yaw += 3.14159265f;
            if (gApp.vsAI && gApp.engine.turn != gApp.humanColor) {
                gApp.aiThinking = true;
                gApp.aiDelayTimer = 0.45f;
            }
            closeDialog();
            showToast(gApp.humanColor == chess::WHITE ? L"Now playing Blue / White side" : L"Now playing Red / Black side");
            break;
        case ACT_IGM_QUICKSTART:
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_QUICKSTART);
            break;
        case ACT_IGM_ROOM:
            playSfx(L"menus\\sounds\\Ok.wav");
            openDialog(DLG_CONFIRM_EXIT_TO_ROOM);
            break;
        case ACT_IGM_RESUME:
            playSfx(L"menus\\sounds\\Cancel.wav");
            closeDialog();
            break;

        // ---- Load Saved Game ----
        case ACT_LOAD_SELECT:
            playSfx(L"menus\\sounds\\Ok.wav");
            gApp.selectedSaveIdx = std::clamp(param, 0, std::max(0, static_cast<int>(gApp.cachedSaves.size()) - 1));
            gApp.dialogDirty = true;
            break;
        case ACT_LOAD_DELETE:
            if (gApp.selectedSaveIdx >= 0 && gApp.selectedSaveIdx < static_cast<int>(gApp.cachedSaves.size())) {
                playSfx(L"menus\\sounds\\Cancel.wav");
                gApp.profiles.deleteSave(gApp.cachedSaves[gApp.selectedSaveIdx].filePath);
                gApp.cachedSaves = gApp.profiles.listSaves();
                gApp.selectedSaveIdx = std::clamp(gApp.selectedSaveIdx, 0, std::max(0, static_cast<int>(gApp.cachedSaves.size()) - 1));
                gApp.dialogDirty = true;
            }
            break;
        case ACT_LOAD_CONFIRM:
            if (gApp.selectedSaveIdx >= 0 && gApp.selectedSaveIdx < static_cast<int>(gApp.cachedSaves.size())) {
                lc::SaveGameMeta meta;
                if (gApp.profiles.loadGame(gApp.cachedSaves[gApp.selectedSaveIdx].filePath, gApp.engine, meta)) {
                    playSfx(L"menus\\sounds\\Ok.wav");
                    gApp.tutorial.active = false;
                    gApp.activeTheme = std::clamp(meta.theme, 0, THEME_COUNT - 1);
                    gApp.themes[gApp.activeTheme].activeScene = std::clamp(meta.scene, 0, std::max(0, gApp.themes[gApp.activeTheme].sceneCount - 1));
                    gApp.vsAI = (meta.vsAI != 0);
                    gApp.aiDifficulty = std::clamp(meta.difficulty, 1, 4);
                    gApp.campaignMode = (meta.campaignMode != 0);
                    gApp.campaignTheme = meta.campaignTheme;
                    gApp.campaignStage = meta.campaignStage;
                    gApp.selectedSq = gApp.suggestedFrom = gApp.suggestedTo = -1;
                    gApp.legalForSelected.clear();
                    gApp.anim.active = false;
                    gApp.aiThinking = (gApp.vsAI && gApp.engine.turn != gApp.humanColor);
                    gApp.aiDelayTimer = 0.45f;
                    closeDialog();
                    enterScreen(SCREEN_GAME, false);
                    if (gApp.musicEnabled) updateMusic();
                    showToast(L"Saved game loaded!");
                }
            }
            break;
        case ACT_LOAD_CANCEL:
            playSfx(L"menus\\sounds\\Cancel.wav");
            closeDialog();
            break;

        // ---- Game Over ----
        case ACT_GO_NEXT:
            playSfx(L"menus\\sounds\\Ok.wav");
            closeDialog();
            startCampaignStage(gApp.campaignStage + 1);
            break;
        case ACT_GO_REPLAY:
            playSfx(L"menus\\sounds\\Ok.wav");
            closeDialog();
            resetGame();
            break;
        case ACT_GO_ROOM:
            playSfx(L"menus\\sounds\\Ok.wav");
            closeDialog();
            enterScreen(SCREEN_KINGS_ROOM, false);
            break;
    }
}
