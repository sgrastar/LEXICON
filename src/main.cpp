#include <M5Cardputer.h>
#include <Preferences.h>
#include <algorithm>
#include <cstring>
#include <random>
#include <vector>

#include "bt_keyboard.h"
#include "sound_fx.h"
#include "srs_store.h"
#include "vocab_data.h"

namespace {

constexpr int SCREEN_W = 240;
constexpr int SCREEN_H = 135;

constexpr uint16_t COL_BG         = 0x0841; // 深いネイビー
constexpr uint16_t COL_SPLASH_BG  = 0x0042; // 漆黒に近いミッドナイトブルー
constexpr uint16_t COL_GOLD       = 0xD566; // 品のあるシャンパンゴールド
constexpr uint16_t COL_GOLD_DIM   = 0x6AA2; // 控えめなゴールド
constexpr uint16_t COL_HEADER     = 0x1926; // ヘッダー帯
constexpr uint16_t COL_FOOTER     = 0x10A3; // フッター帯
constexpr uint16_t COL_LEVEL_BG   = 0x1A68; // レベル選択バー背景
constexpr uint16_t COL_LEVEL_SEL  = 0x234D; // レベル選択時背景
constexpr uint16_t COL_BAR_BG     = 0x2145; // プログレスバー背景
constexpr uint16_t COL_MEANING    = 0xFFE0; // 黄色（日本語の意味）
constexpr uint16_t COL_EX_EN      = 0xFFFF; // 白（英文）
constexpr uint16_t COL_EX_JA      = 0xBDF7; // ライトグレー（日本語訳）
constexpr uint16_t COL_INPUT_BG   = 0x0000; // 入力枠背景
constexpr uint16_t COL_INPUT_BD   = 0x3C7F; // 入力枠ボーダー（青）
constexpr uint16_t COL_INPUT_TXT  = 0x07FF; // シアン（入力文字）
constexpr uint16_t COL_UNDERSCORE = 0x6B4D; // 控えめなグレー（残りの文字数枠）
constexpr uint16_t COL_CORRECT    = 0x2689; // 緑
constexpr uint16_t COL_WRONG      = 0xF9A6; // 赤
constexpr uint16_t COL_ACCENT     = 0xFD20; // オレンジ
constexpr uint16_t COL_MUTED      = 0x8410; // グレー

constexpr int LEVEL_OPTION_COUNT = static_cast<int>(CefrLevel::COUNT) + 1; // 0..11: A1-1..C2-2, 12: ALL
constexpr int LEVEL_ALL_INDEX    = static_cast<int>(CefrLevel::COUNT);

constexpr size_t QUESTION_COUNTS[] = {5, 10, 20, 25, 30, 50};
constexpr int QUESTION_COUNT_OPTIONS = sizeof(QUESTION_COUNTS) / sizeof(QUESTION_COUNTS[0]);

constexpr int MENU_ITEM_COUNT    = 7; // 1..5, 8.設定, 9.ライセンス
constexpr int MENU_TOTAL_ROWS    = MENU_ITEM_COUNT + 1; // 0: レベル, 1..7: リスト項目
constexpr int MENU_VISIBLE_ITEMS = 3;

// 最大 9,600 語までビット配列で管理（1,200 bytes × 2 = 2.4KB、NVS に保存可能）
constexpr size_t MAX_TRACKED_WORDS = 9600;
constexpr size_t BITSET_BYTES      = MAX_TRACKED_WORDS / 8;

enum class AppState {
    MENU,
    QUIZ,
    FEEDBACK,
    PRACTICE,
    RESULT,
    SEARCH,
    WORD_DETAIL,
    SETTINGS,
    LICENSE
};

M5Canvas canvas(&M5Cardputer.Display);
SoundFX soundFx;
SrsStore srsStore;
BtKeyboardManager btKb;
Preferences progressPrefs;

AppState appState = AppState::MENU;
int menuCursor = 1;       // 0: レベル, 1..5: モード1..5, 6: 8.設定, 7: 9.ライセンス
int menuScroll = 0;
int selectedLevel = 0;
int questionCountIdx = 1; // デフォルト 10 問

// 学習データ・状態
uint8_t masteredBits[BITSET_BYTES] = {0};
uint8_t weakBits[BITSET_BYTES]     = {0};

std::vector<size_t> quizOrder;
std::vector<size_t> sessionWrong;
size_t quizPos = 0;
int correctCount = 0;
int hintUsedCount = 0;
bool isSrsMode = false;

// 現在の問題入力状態
String userInput = "";
bool currentUsedHint = false;
bool lastWasCorrect = false;
bool lastWasSkipped = false;
String lastSubmitted = "";
uint8_t lastSrsStageBefore = 0;
uint8_t lastSrsStageAfter  = 0;

// 書き取り練習状態（WRONG 画面から 1..9 で起動）
int practiceTarget = 0;
int practiceDone   = 0;
String practiceInput = "";

// インクリメンタルサーチ状態（5. 単語検索・苦手登録）
String searchQuery = "";
std::vector<size_t> searchMatches;
size_t searchTotalHits = 0;
int searchCursor = 0;
int searchScroll = 0;
size_t detailWordIdx = 0;

// 設定画面（8. BTキーボード）状態
int settingsCursor = 0; // 0: スキャン, 1: 再接続/切断, 2: ペアリング情報リセット
bool inBtDeviceList = false;
std::vector<BtDeviceInfo> scannedDevices;
int btListCursor = 0;
int btListScroll = 0;

// ライセンス画面スクロール状態
int licenseScroll = 0;

static const char* const LICENSE_LINES[] = {
    "LEXICON - English Spell Trainer",
    "CEFR A1 - C2 (8,494 語収録)",
    "",
    "[アプリ本体ライセンス]",
    "MIT License",
    "Copyright (c) 2026 Yuta Hoshina",
    "",
    "[語彙データライセンス]",
    "vocab_data.h: CC BY-SA 4.0",
    "creativecommons.org/licenses/",
    "  by-sa/4.0/",
    "",
    "[出典: A1 - B2 語彙リスト]",
    "The CEFR-J Wordlist Ver. 1.5",
    "Compiled by Yukio Tono,",
    "Tokyo Univ. of Foreign Studies",
    "(Tono Laboratory at TUFS)",
    "http://www.cefr-j.org/",
    "",
    "[出典: C1 - C2 語彙リスト]",
    "Octanove Vocabulary Profile",
    "C1/C2 (Ver. 1.0) by Octanove Labs",
    "License: CC BY-SA 4.0",
    "github.com/openlanguageprofiles/",
    "  olp-en-cefrj",
    "",
    "[資格対照目安]",
    "文部科学省 CEFR 対照表 (H30.3)",
    "",
    "[使用ライブラリ・フォント]",
    "M5Cardputer / M5Unified / M5GFX",
    "  MIT License (c) M5Stack",
    "NimBLE-Arduino (Apache-2.0)",
    "efont Japanese Bitmap Font",
    "  Modified BSD License",
};
constexpr int LICENSE_LINE_COUNT = sizeof(LICENSE_LINES) / sizeof(LICENSE_LINES[0]);
constexpr int LICENSE_VISIBLE_LINES = 6;

// トースト表示
String toastText = "";
unsigned long toastUntilMs = 0;

void loadProgress() {
    progressPrefs.begin("vocab_v2", false);
    selectedLevel = progressPrefs.getInt("lvl", 0);
    if (selectedLevel < 0 || selectedLevel >= LEVEL_OPTION_COUNT) {
        selectedLevel = 0;
    }
    questionCountIdx = progressPrefs.getInt("qcnt", 1);
    if (questionCountIdx < 0 || questionCountIdx >= QUESTION_COUNT_OPTIONS) {
        questionCountIdx = 1;
    }
    memset(masteredBits, 0, BITSET_BYTES);
    size_t mLen = progressPrefs.getBytesLength("mast");
    if (mLen > 0 && mLen <= BITSET_BYTES) {
        progressPrefs.getBytes("mast", masteredBits, mLen);
    }
    memset(weakBits, 0, BITSET_BYTES);
    size_t wLen = progressPrefs.getBytesLength("weak");
    if (wLen > 0 && wLen <= BITSET_BYTES) {
        progressPrefs.getBytes("weak", weakBits, wLen);
    }
}

void saveSelectedLevel() {
    progressPrefs.putInt("lvl", selectedLevel);
}

void saveQuestionCount() {
    progressPrefs.putInt("qcnt", questionCountIdx);
}

void saveBitsets() {
    progressPrefs.putBytes("mast", masteredBits, BITSET_BYTES);
    progressPrefs.putBytes("weak", weakBits, BITSET_BYTES);
}

bool getBit(const uint8_t* bits, size_t idx) {
    if (idx >= MAX_TRACKED_WORDS) return false;
    return (bits[idx / 8] & (1U << (idx % 8))) != 0;
}

void setBit(uint8_t* bits, size_t idx, bool val) {
    if (idx >= MAX_TRACKED_WORDS) return;
    if (val) {
        bits[idx / 8] |= (1U << (idx % 8));
    } else {
        bits[idx / 8] &= ~(1U << (idx % 8));
    }
}

bool isMastered(size_t idx) { return getBit(masteredBits, idx); }
bool isWeak(size_t idx)     { return getBit(weakBits, idx); }

void recordResult(size_t idx, bool correct) {
    if (correct) {
        setBit(masteredBits, idx, true);
        setBit(weakBits, idx, false);
    } else {
        setBit(weakBits, idx, true);
    }
    saveBitsets();

    if (srsStore.contains(static_cast<uint16_t>(idx))) {
        lastSrsStageBefore = srsStore.getStage(static_cast<uint16_t>(idx));
        srsStore.recordReview(static_cast<uint16_t>(idx), correct);
        lastSrsStageAfter = srsStore.getStage(static_cast<uint16_t>(idx));
    } else {
        lastSrsStageBefore = 0;
        lastSrsStageAfter = 0;
    }
}

bool matchesSelectedLevel(const VocabItem& item) {
    if (selectedLevel == LEVEL_ALL_INDEX) return true;
    return static_cast<int>(item.level) == selectedLevel;
}

struct LevelStats {
    size_t total = 0;
    size_t mastered = 0;
    size_t weak = 0;
};

LevelStats getSelectedLevelStats() {
    LevelStats s;
    for (size_t i = 0; i < VOCAB_COUNT; ++i) {
        if (!matchesSelectedLevel(VOCAB_LIST[i])) continue;
        s.total++;
        if (isMastered(i)) s.mastered++;
        if (isWeak(i)) s.weak++;
    }
    return s;
}

std::vector<size_t> collectIndices(bool unmasteredOnly, bool weakOnly) {
    std::vector<size_t> result;
    for (size_t i = 0; i < VOCAB_COUNT; ++i) {
        if (!matchesSelectedLevel(VOCAB_LIST[i])) continue;
        if (unmasteredOnly && isMastered(i)) continue;
        if (weakOnly && !isWeak(i)) continue;
        result.push_back(i);
    }
    return result;
}

void showToast(const String& msg, unsigned long durationMs = 1300) {
    toastText = msg;
    toastUntilMs = millis() + durationMs;
}

String toLowerTrimmed(String s) {
    s.trim();
    s.toLowerCase();
    return s;
}

String buildFilledExample(const VocabItem& item) {
    String ex(item.exampleEn);
    int pos = ex.indexOf("___");
    if (pos >= 0) {
        return ex.substring(0, pos) + String(item.word) + ex.substring(pos + 3);
    }
    return ex;
}

bool startsWithIgnoreCase(const char* word, const String& qLower) {
    size_t qLen = qLower.length();
    for (size_t i = 0; i < qLen; ++i) {
        if (word[i] == '\0') return false;
        if (tolower(static_cast<unsigned char>(word[i])) != qLower[i]) return false;
    }
    return true;
}

bool containsIgnoreCase(const char* word, const String& qLower) {
    String w(word);
    w.toLowerCase();
    return w.indexOf(qLower) >= 0;
}

void updateSearchResults() {
    searchMatches.clear();
    searchTotalHits = 0;
    searchCursor = 0;
    searchScroll = 0;

    if (searchQuery.length() == 0) {
        auto registered = srsStore.buildReviewList(0);
        searchTotalHits = registered.size();
        for (size_t idx : registered) {
            searchMatches.push_back(idx);
            if (searchMatches.size() >= 60) break;
        }
        return;
    }

    String qLower = searchQuery;
    qLower.toLowerCase();

    std::vector<size_t> prefixHits;
    std::vector<size_t> subHits;

    for (size_t i = 0; i < VOCAB_COUNT; ++i) {
        if (startsWithIgnoreCase(VOCAB_LIST[i].word, qLower)) {
            prefixHits.push_back(i);
        } else if (qLower.length() >= 2 && containsIgnoreCase(VOCAB_LIST[i].word, qLower)) {
            subHits.push_back(i);
        }
    }

    std::sort(prefixHits.begin(), prefixHits.end(), [](size_t a, size_t b) {
        size_t la = strlen(VOCAB_LIST[a].word);
        size_t lb = strlen(VOCAB_LIST[b].word);
        if (la != lb) return la < lb;
        return strcasecmp(VOCAB_LIST[a].word, VOCAB_LIST[b].word) < 0;
    });

    searchTotalHits = prefixHits.size() + subHits.size();
    for (size_t idx : prefixHits) {
        searchMatches.push_back(idx);
        if (searchMatches.size() >= 40) return;
    }
    for (size_t idx : subHits) {
        searchMatches.push_back(idx);
        if (searchMatches.size() >= 40) return;
    }
}

void drawWrappedEnglish(const String& text, int x, int y, int maxW, int lineH, uint16_t color) {
    canvas.setFont(&fonts::Font2);
    canvas.setTextSize(1);
    canvas.setTextColor(color);

    if (canvas.textWidth(text) <= maxW) {
        canvas.drawString(text, x, y);
        return;
    }

    int splitIdx = -1;
    for (int i = 0; i < (int)text.length(); ++i) {
        if (text[i] == ' ') {
            if (canvas.textWidth(text.substring(0, i)) <= maxW) {
                splitIdx = i;
            } else {
                break;
            }
        }
    }

    if (splitIdx > 0) {
        canvas.drawString(text.substring(0, splitIdx), x, y);
        canvas.drawString(text.substring(splitIdx + 1), x, y + lineH);
    } else {
        canvas.drawString(text, x, y);
    }
}

void drawBatteryIcon(int x, int y, int level) {
    canvas.drawRect(x, y, 12, 7, COL_EX_JA);
    canvas.fillRect(x + 12, y + 2, 1, 3, COL_EX_JA);
    int clamped = std::max(0, std::min(100, level));
    int fillW = (clamped * 8 + 50) / 100;
    if (fillW > 0) {
        uint16_t col = (clamped <= 20) ? COL_WRONG : ((clamped <= 50) ? COL_MEANING : COL_CORRECT);
        canvas.fillRect(x + 2, y + 2, fillW, 3, col);
    }
}

void drawHeader(const String& leftText) {
    canvas.fillRect(0, 0, SCREEN_W, 18, COL_HEADER);
    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextSize(1);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(leftText, 6, 3);

    String volStr = soundFx.isMuted() ? "MUTE" : ("VOL:" + String(soundFx.getPercent()) + "%");
    uint16_t volCol = soundFx.isMuted() ? COL_WRONG : COL_ACCENT;

    int bat = M5Cardputer.Power.getBatteryLevel();
    String batStr = (bat >= 0) ? (String(bat) + "%") : "";

    canvas.setFont(&fonts::Font0);
    int rightX = SCREEN_W - 4;
    if (batStr.length() > 0) {
        int bw = canvas.textWidth(batStr);
        rightX -= bw;
        canvas.setTextColor(COL_EX_JA);
        canvas.drawString(batStr, rightX, 5);
        rightX -= 16;
        drawBatteryIcon(rightX, 5, bat);
        rightX -= 6;
    }

    int vw = canvas.textWidth(volStr);
    rightX -= vw;
    canvas.setTextColor(volCol);
    canvas.drawString(volStr, rightX, 5);

    if (btKb.isConnected()) {
        rightX -= 18;
        canvas.fillRoundRect(rightX, 3, 15, 11, 2, COL_INPUT_BD);
        canvas.setTextColor(COL_INPUT_TXT);
        canvas.drawString("BT", rightX + 2, 5);
    }
}

void drawFooter(const String& guide) {
    canvas.fillRect(0, SCREEN_H - 15, SCREEN_W, 15, COL_FOOTER);
    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextSize(1);
    canvas.setTextColor(COL_EX_JA);
    canvas.drawString(guide, 5, SCREEN_H - 14);
}

void drawToastIfActive() {
    if (millis() < toastUntilMs && toastText.length() > 0) {
        canvas.setFont(&fonts::efontJA_12);
        int tw = canvas.textWidth(toastText) + 14;
        if (tw > SCREEN_W - 12) tw = SCREEN_W - 12;
        int tx = (SCREEN_W - tw) / 2;
        int ty = 20;
        canvas.fillRoundRect(tx, ty, tw, 18, 4, TFT_BLACK);
        canvas.drawRoundRect(tx, ty, tw, 18, 4, COL_ACCENT);
        canvas.setTextColor(COL_ACCENT);
        canvas.drawCenterString(toastText, SCREEN_W / 2, ty + 3);
    }
}

void drawBusyOverlay(const String& msg) {
    int w = 180, h = 34;
    int x = (SCREEN_W - w) / 2;
    int y = (SCREEN_H - h) / 2;
    canvas.fillRoundRect(x, y, w, h, 6, TFT_BLACK);
    canvas.drawRoundRect(x, y, w, h, 6, COL_ACCENT);
    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextColor(COL_MEANING);
    canvas.drawCenterString(msg, SCREEN_W / 2, y + 11);
    canvas.pushSprite(0, 0);
}

void drawSplashFrame(int f, int totalFrames, bool showPrompt, bool promptBright) {
    float t = static_cast<float>(f) / totalFrames;
    float ease = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);

    canvas.fillScreen(COL_SPLASH_BG);

    canvas.drawRect(6, 6, SCREEN_W - 12, SCREEN_H - 12, COL_GOLD_DIM);
    int cLen = 10;
    canvas.drawFastHLine(6, 6, cLen, COL_GOLD);
    canvas.drawFastVLine(6, 6, cLen, COL_GOLD);
    canvas.drawFastHLine(SCREEN_W - 6 - cLen, 6, cLen, COL_GOLD);
    canvas.drawFastVLine(SCREEN_W - 7, 6, cLen, COL_GOLD);
    canvas.drawFastHLine(6, SCREEN_H - 7, cLen, COL_GOLD);
    canvas.drawFastVLine(6, SCREEN_H - 6 - cLen, cLen, COL_GOLD);
    canvas.drawFastHLine(SCREEN_W - 6 - cLen, SCREEN_H - 7, cLen, COL_GOLD);
    canvas.drawFastVLine(SCREEN_W - 7, SCREEN_H - 6 - cLen, cLen, COL_GOLD);

    if (f >= 4) {
        canvas.setFont(&fonts::Font0);
        canvas.setTextColor(COL_GOLD);
        canvas.drawCenterString("M5 CARDPUTER EDITION", SCREEN_W / 2, 17);
    }

    if (f >= 6) {
        canvas.setFont(&fonts::FreeSerifBold18pt7b);
        canvas.setTextColor(TFT_WHITE);
        canvas.drawCenterString("LEXICON", SCREEN_W / 2, 31);
    }

    int halfLine = static_cast<int>(82 * ease);
    if (halfLine > 0) {
        canvas.drawFastHLine(SCREEN_W / 2 - halfLine, 67, halfLine * 2, COL_GOLD);
        canvas.fillRect(SCREEN_W / 2 - 2, 66, 5, 3, COL_GOLD);
    }

    if (f >= 12) {
        canvas.setFont(&fonts::Font2);
        canvas.setTextColor(COL_EX_JA);
        canvas.drawCenterString("English Spell Trainer", SCREEN_W / 2, 74);
    }
    if (f >= 18) {
        canvas.setFont(&fonts::Font0);
        canvas.setTextColor(COL_GOLD);
        String meta = "CEFR A1 - C2  |  " + String(VOCAB_COUNT) + " WORDS";
        canvas.drawCenterString(meta, SCREEN_W / 2, 95);
    }

    if (showPrompt) {
        canvas.setFont(&fonts::Font0);
        canvas.setTextColor(promptBright ? TFT_WHITE : COL_GOLD_DIM);
        canvas.drawCenterString("- PRESS ANY KEY -", SCREEN_W / 2, 113);
    }

    canvas.pushSprite(0, 0);
}

void showSplashScreen() {
    if (!soundFx.isMuted()) {
        M5Cardputer.Speaker.tone(880, 55);
        delay(60);
        M5Cardputer.Speaker.tone(1318, 95);
    }

    constexpr int TOTAL_FRAMES = 28;
    UnifiedInput btEv;
    for (int f = 0; f <= TOTAL_FRAMES; ++f) {
        M5Cardputer.update();
        if (M5Cardputer.BtnA.wasPressed() ||
            (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) ||
            btKb.popInput(btEv)) {
            soundFx.playKeyClick();
            return;
        }
        drawSplashFrame(f, TOTAL_FRAMES, false, false);
        delay(26);
    }

    bool lastBright = true;
    drawSplashFrame(TOTAL_FRAMES, TOTAL_FRAMES, true, lastBright);
    unsigned long lastToggle = millis();

    while (true) {
        M5Cardputer.update();
        if (M5Cardputer.BtnA.wasPressed() ||
            (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) ||
            btKb.popInput(btEv)) {
            soundFx.playKeyClick();
            return;
        }
        if (millis() - lastToggle >= 650) {
            lastToggle = millis();
            lastBright = !lastBright;
            drawSplashFrame(TOTAL_FRAMES, TOTAL_FRAMES, true, lastBright);
        }
        delay(15);
    }
}

void ensureMenuScrollVisible() {
    if (menuCursor == 0) return;
    int itemIdx = menuCursor - 1;
    if (itemIdx < menuScroll) {
        menuScroll = itemIdx;
    } else if (itemIdx >= menuScroll + MENU_VISIBLE_ITEMS) {
        menuScroll = itemIdx - MENU_VISIBLE_ITEMS + 1;
    }
    if (menuScroll < 0) menuScroll = 0;
    if (menuScroll > MENU_ITEM_COUNT - MENU_VISIBLE_ITEMS) {
        menuScroll = MENU_ITEM_COUNT - MENU_VISIBLE_ITEMS;
    }
}

void renderMenu() {
    canvas.fillScreen(COL_BG);
    drawHeader("英語スペル単語帳");

    // 行 0: CEFR レベル切替バー
    bool levelFocused = (menuCursor == 0);
    canvas.fillRoundRect(6, 21, SCREEN_W - 12, 22, 4, levelFocused ? COL_LEVEL_SEL : COL_LEVEL_BG);
    canvas.drawRoundRect(6, 21, SCREEN_W - 12, 22, 4, levelFocused ? COL_ACCENT : COL_GOLD_DIM);
    if (levelFocused) {
        canvas.drawRoundRect(7, 22, SCREEN_W - 14, 20, 3, COL_ACCENT);
    }

    canvas.setFont(&fonts::efontJA_14);
    canvas.setTextColor(levelFocused ? COL_ACCENT : COL_MUTED);
    canvas.drawString("<", 11, 25);
    canvas.drawRightString(">", SCREEN_W - 11, 25);

    String levelTitle;
    if (selectedLevel == LEVEL_ALL_INDEX) {
        levelTitle = "ALL 全レベル (A1 - C2)";
    } else {
        const auto& meta = LEVEL_META[selectedLevel];
        if (strlen(meta.ielts) > 0) {
            levelTitle = String(meta.label) + " (IELTS " + String(meta.ielts) + ")";
        } else {
            levelTitle = String(meta.label) + " (" + String(meta.eiken) + ")";
        }
    }
    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextColor(levelFocused ? TFT_WHITE : COL_MEANING);
    canvas.drawCenterString(levelTitle, SCREEN_W / 2, 26);

    // 習得率バー
    LevelStats stats = getSelectedLevelStats();
    int pct = (stats.total > 0) ? (int)(stats.mastered * 100 / stats.total) : 0;
    String statStr = "習得 " + String(stats.mastered) + " / " + String(stats.total) + " (" + String(pct) + " %)";
    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextColor(COL_EX_JA);
    canvas.drawString(statStr, 8, 46);

    int barX = 160, barY = 49, barW = 72, barH = 7;
    canvas.fillRoundRect(barX, barY, barW, barH, 3, COL_BAR_BG);
    int fillW = (stats.total > 0) ? (int)((size_t)barW * stats.mastered / stats.total) : 0;
    if (fillW > 0) {
        canvas.fillRoundRect(barX, barY, fillW, barH, 3, COL_CORRECT);
    }

    // 行 1〜7: リスト項目（3行表示 + スクロールバー）
    ensureMenuScrollVisible();
    size_t unmastered = stats.total - stats.mastered;
    size_t qCnt = QUESTION_COUNTS[questionCountIdx];
    size_t srsTotal = srsStore.size();
    size_t srsDue   = srsStore.countDue();

    for (int vis = 0; vis < MENU_VISIBLE_ITEMS; ++vis) {
        int itemIdx = menuScroll + vis; // 0..6
        int rowIdx  = itemIdx + 1;      // 1..7
        int y = 62 + vis * 19;
        bool selected = (menuCursor == rowIdx);
        bool disabled = (itemIdx == 2 && stats.weak == 0) || (itemIdx == 3 && srsTotal == 0);

        String qPart = selected ? ("< " + String(qCnt) + " 問 >") : (" " + String(qCnt) + " 問 ");
        String label;
        if (itemIdx == 0) {
            label = "1. 未習得 " + qPart + " (残 " + String(unmastered) + ")";
        } else if (itemIdx == 1) {
            label = "2. ランダム " + qPart;
        } else if (itemIdx == 2) {
            label = "3. 苦手復習 " + qPart + " (" + String(stats.weak) + " 語)";
        } else if (itemIdx == 3) {
            label = "4. 苦手克服 (要 " + String(srsDue) + " / " + String(srsTotal) + ")";
        } else if (itemIdx == 4) {
            label = "5. 単語検索・苦手登録";
        } else if (itemIdx == 5) {
            label = btKb.isConnected() ? "8. 設定 (BT: 接続済)" : "8. 設定 (BTキーボード)";
        } else {
            label = "9. ライセンス・出典";
        }

        if (selected) {
            canvas.fillRoundRect(6, y - 2, SCREEN_W - 18, 17, 4, COL_INPUT_BD);
            canvas.setTextColor(disabled ? COL_EX_JA : TFT_WHITE);
        } else {
            canvas.setTextColor(disabled ? COL_MUTED : COL_EX_EN);
        }
        canvas.setFont(&fonts::efontJA_12);
        canvas.drawString(selected ? ("> " + label) : ("  " + label), 10, y);
    }

    // 右端スクロールバー
    int sbX = SCREEN_W - 8;
    int sbY = 61;
    int sbH = 54;
    canvas.fillRoundRect(sbX, sbY, 3, sbH, 1, COL_BAR_BG);
    int thumbH = sbH * MENU_VISIBLE_ITEMS / MENU_ITEM_COUNT;
    int thumbY = sbY + (sbH - thumbH) * menuScroll / (MENU_ITEM_COUNT - MENU_VISIBLE_ITEMS);
    canvas.fillRoundRect(sbX, thumbY, 3, thumbH, 1, COL_GOLD);

    String footer;
    if (levelFocused) {
        footer = "←→:レベル ↑↓:移動 Fn+-/=:音量";
    } else if (menuCursor >= 1 && menuCursor <= 4) {
        footer = "←→:問題数 ↑↓:移動 Ent:開始";
    } else if (menuCursor == 5) {
        footer = "↑↓:移動 Ent:検索画面へ";
    } else if (menuCursor == 6) {
        footer = "↑↓:移動 Ent:BT設定へ";
    } else {
        footer = "↑↓:移動 Ent:ライセンス表示";
    }
    drawFooter(footer);
    drawToastIfActive();
    canvas.pushSprite(0, 0);
}

void renderSettings() {
    canvas.fillScreen(COL_BG);
    drawHeader("設定 - BTキーボード");

    if (!inBtDeviceList) {
        // ステータス表示帯
        canvas.fillRoundRect(6, 21, SCREEN_W - 12, 22, 4, COL_LEVEL_BG);
        canvas.drawRoundRect(6, 21, SCREEN_W - 12, 22, 4, btKb.isConnected() ? COL_CORRECT : COL_GOLD_DIM);
        canvas.setFont(&fonts::efontJA_12);
        if (btKb.isConnected()) {
            canvas.setTextColor(COL_CORRECT);
            canvas.drawString("接続中: " + btKb.getConnectedName(), 12, 26);
        } else if (btKb.hasSavedDevice()) {
            canvas.setTextColor(COL_MEANING);
            canvas.drawString("未接続 (保存: " + btKb.getSavedName() + ")", 12, 26);
        } else {
            canvas.setTextColor(COL_EX_JA);
            canvas.drawString("状態: 未接続 (ペアリング待機)", 12, 26);
        }

        String items[3] = {
            "1. BTキーボードをスキャン",
            btKb.isConnected()
                ? "2. 接続を切断する"
                : (btKb.hasSavedDevice() ? "2. 保存済みへ再接続" : "2. 再接続 (保存なし)"),
            "3. ペアリング情報をリセット"
        };

        for (int i = 0; i < 3; ++i) {
            int y = 50 + i * 21;
            bool selected = (settingsCursor == i);
            bool disabled = (i == 1 && !btKb.isConnected() && !btKb.hasSavedDevice());
            if (selected) {
                canvas.fillRoundRect(8, y - 2, SCREEN_W - 16, 18, 4, COL_INPUT_BD);
                canvas.setTextColor(disabled ? COL_EX_JA : TFT_WHITE);
            } else {
                canvas.setTextColor(disabled ? COL_MUTED : COL_EX_EN);
            }
            canvas.setFont(&fonts::efontJA_12);
            canvas.drawString(selected ? ("> " + items[i]) : ("  " + items[i]), 12, y);
        }

        drawFooter("↑↓:選択  Ent:実行  ESC:戻る");
    } else {
        // スキャン結果一覧
        canvas.setFont(&fonts::efontJA_12);
        canvas.setTextColor(COL_MEANING);
        canvas.drawString("発見デバイス (" + String(scannedDevices.size()) + " 件)  [KB]=HID", 8, 22);

        constexpr int MAX_VIS = 4;
        if (scannedDevices.empty()) {
            canvas.setTextColor(COL_MUTED);
            canvas.drawCenterString("デバイスが見つかりません", SCREEN_W / 2, 62);
            canvas.drawCenterString("キーボードをペアリングモードに", SCREEN_W / 2, 80);
        } else {
            if (btListCursor < btListScroll) btListScroll = btListCursor;
            if (btListCursor >= btListScroll + MAX_VIS) btListScroll = btListCursor - MAX_VIS + 1;

            for (int vis = 0; vis < MAX_VIS; ++vis) {
                int idx = btListScroll + vis;
                if (idx >= (int)scannedDevices.size()) break;
                const auto& d = scannedDevices[idx];
                bool selected = (idx == btListCursor);
                int y = 40 + vis * 19;

                if (selected) {
                    canvas.fillRoundRect(6, y - 1, SCREEN_W - 12, 17, 3, COL_INPUT_BD);
                }

                String tag = d.isHid ? "[KB] " : "     ";
                String line = tag + d.name;
                if (line.length() > 26) line = line.substring(0, 26);

                canvas.setFont(&fonts::efontJA_12);
                canvas.setTextColor(selected ? TFT_WHITE : (d.isHid ? COL_INPUT_TXT : COL_EX_EN));
                canvas.drawString(line, 10, y + 1);

                canvas.setFont(&fonts::Font0);
                canvas.setTextColor(selected ? COL_MEANING : COL_MUTED);
                canvas.drawRightString(String(d.rssi) + "dB", SCREEN_W - 10, y + 4);
            }
        }

        drawFooter("↑↓:選択  Ent:接続  ESC:設定へ");
    }

    drawToastIfActive();
    canvas.pushSprite(0, 0);
}

void renderSearch() {
    canvas.fillScreen(COL_BG);
    drawHeader("単語検索 (" + String(srsStore.size()) + " / " + String(SrsStore::MAX_ENTRIES) + ")");

    canvas.fillRoundRect(6, 21, SCREEN_W - 12, 20, 4, COL_INPUT_BG);
    canvas.drawRoundRect(6, 21, SCREEN_W - 12, 20, 4, COL_INPUT_BD);

    canvas.setFont(&fonts::Font2);
    canvas.setTextColor(COL_ACCENT);
    canvas.drawString(">", 11, 23);

    if (searchQuery.length() > 0) {
        canvas.setTextColor(COL_INPUT_TXT);
        canvas.drawString(searchQuery + "_", 23, 23);
    } else {
        canvas.setFont(&fonts::efontJA_12);
        canvas.setTextColor(COL_MUTED);
        canvas.drawString("英単語を入力 (空:登録一覧)", 23, 25);
    }

    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextColor(COL_EX_JA);
    String hitStr = String(searchTotalHits) + " 件";
    canvas.drawRightString(hitStr, SCREEN_W - 11, 25);

    constexpr int MAX_VIS = 4;
    if (searchMatches.empty()) {
        canvas.setFont(&fonts::efontJA_12);
        canvas.setTextColor(COL_MUTED);
        String emptyMsg = (searchQuery.length() == 0)
            ? "まだ苦手登録はありません"
            : "該当する単語が見つかりません";
        canvas.drawCenterString(emptyMsg, SCREEN_W / 2, 72);
    } else {
        if (searchCursor < searchScroll) searchScroll = searchCursor;
        if (searchCursor >= searchScroll + MAX_VIS) searchScroll = searchCursor - MAX_VIS + 1;

        for (int vis = 0; vis < MAX_VIS; ++vis) {
            int idxInList = searchScroll + vis;
            if (idxInList >= (int)searchMatches.size()) break;

            size_t wIdx = searchMatches[idxInList];
            const VocabItem& item = VOCAB_LIST[wIdx];
            bool starred = srsStore.contains(static_cast<uint16_t>(wIdx));
            bool selected = (idxInList == searchCursor);

            int y = 45 + vis * 18;
            if (selected) {
                canvas.fillRoundRect(6, y - 1, SCREEN_W - 12, 17, 3, COL_INPUT_BD);
            }

            canvas.setFont(&fonts::efontJA_12);
            canvas.setTextColor(starred ? COL_MEANING : COL_MUTED);
            canvas.drawString(starred ? "★" : "・", 9, y + 1);

            canvas.setFont(&fonts::Font2);
            canvas.setTextColor(selected ? TFT_WHITE : COL_EX_EN);
            canvas.drawString(item.word, 24, y);

            int wordW = canvas.textWidth(item.word);
            int meanX = std::max(106, 24 + wordW + 8);
            if (meanX < SCREEN_W - 24) {
                canvas.setFont(&fonts::efontJA_12);
                canvas.setTextColor(selected ? COL_MEANING : COL_EX_JA);
                canvas.drawString(item.meaning, meanX, y + 1);
            }
        }
    }

    drawFooter("↑↓:選択  Ent:詳細  ESC:戻る");
    drawToastIfActive();
    canvas.pushSprite(0, 0);
}

void renderWordDetail() {
    const VocabItem& item = VOCAB_LIST[detailWordIdx];
    const auto& meta = LEVEL_META[static_cast<size_t>(item.level)];
    bool starred = srsStore.contains(static_cast<uint16_t>(detailWordIdx));

    canvas.fillScreen(COL_BG);
    drawHeader("単語詳細");

    bool longWord = (strlen(item.word) > 12);
    canvas.setFont(longWord ? &fonts::Font2 : &fonts::Font4);
    canvas.setTextColor(TFT_WHITE);
    canvas.drawString(item.word, 8, longWord ? 22 : 19);

    if (starred) {
        String srsTag = "★ Lv." + String(srsStore.getStage(static_cast<uint16_t>(detailWordIdx)));
        canvas.setFont(&fonts::efontJA_12);
        canvas.setTextColor(COL_ACCENT);
        canvas.drawRightString(srsTag, SCREEN_W - 8, 24);
    }

    canvas.fillRoundRect(6, 44, SCREEN_W - 12, 16, 3, COL_LEVEL_BG);
    canvas.drawRoundRect(6, 44, SCREEN_W - 12, 16, 3, COL_GOLD_DIM);
    String lvlLine = String(meta.code);
    if (strlen(meta.ielts) > 0) {
        lvlLine += " | IELTS " + String(meta.ielts);
    }
    lvlLine += " | " + String(meta.eiken);
    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextColor(COL_GOLD);
    canvas.drawCenterString(lvlLine, SCREEN_W / 2, 46);

    canvas.setFont(&fonts::efontJA_14);
    canvas.setTextColor(COL_MEANING);
    canvas.drawString(item.meaning, 8, 63);

    drawWrappedEnglish(buildFilledExample(item), 8, 80, SCREEN_W - 16, 13, COL_EX_EN);

    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextColor(COL_EX_JA);
    canvas.drawString(item.exampleJa, 8, 106);

    drawFooter(starred ? "Fn+s:★解除  Ent/ESC:検索へ" : "Fn+s:★苦手登録  Ent/ESC:検索へ");
    drawToastIfActive();
    canvas.pushSprite(0, 0);
}

void renderQuiz() {
    size_t wIdx = quizOrder[quizPos];
    const VocabItem& item = VOCAB_LIST[wIdx];
    bool starred = srsStore.contains(static_cast<uint16_t>(wIdx));

    canvas.fillScreen(COL_BG);

    const char* code = LEVEL_META[static_cast<size_t>(item.level)].code;
    String prog = String(quizPos + 1) + " / " + String(quizOrder.size());
    if (isSrsMode) {
        prog += " [Lv." + String(srsStore.getStage(static_cast<uint16_t>(wIdx))) + "]";
    } else {
        prog += " [" + String(code) + "]";
    }
    drawHeader(prog);

    canvas.setFont(&fonts::efontJA_16);
    canvas.setTextColor(COL_MEANING);
    canvas.drawString(item.meaning, 8, 21);

    if (starred) {
        canvas.setFont(&fonts::efontJA_14);
        canvas.setTextColor(COL_ACCENT);
        canvas.drawRightString("★", SCREEN_W - 8, 22);
    }

    drawWrappedEnglish(String(item.exampleEn), 8, 41, SCREEN_W - 16, 15, COL_EX_EN);

    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextColor(COL_EX_JA);
    canvas.drawString(item.exampleJa, 8, 72);

    int boxX = 8, boxY = 89, boxW = SCREEN_W - 16, boxH = 26;
    canvas.fillRoundRect(boxX, boxY, boxW, boxH, 4, COL_INPUT_BG);
    canvas.drawRoundRect(boxX, boxY, boxW, boxH, 4, COL_INPUT_BD);

    size_t targetLen = strlen(item.word);
    size_t displayLen = std::max(targetLen, (size_t)userInput.length());

    bool compact = (displayLen > 12);
    canvas.setFont(compact ? &fonts::Font2 : &fonts::Font4);
    int slotW = compact ? 13 : 16;
    if ((int)displayLen * slotW > boxW - 12) {
        slotW = (boxW - 12) / (int)displayLen;
    }
    int totalW = (int)displayLen * slotW;
    int startX = boxX + (boxW - totalW) / 2;
    int charY = compact ? (boxY + 5) : (boxY + 2);

    for (size_t i = 0; i < displayLen; ++i) {
        int cx = startX + (int)i * slotW + slotW / 2;
        if (i < (size_t)userInput.length()) {
            char buf[2] = {userInput[i], '\0'};
            canvas.setTextColor(COL_INPUT_TXT);
            canvas.drawCenterString(buf, cx, charY);
        } else {
            int ux = startX + (int)i * slotW + 2;
            canvas.drawFastHLine(ux, boxY + boxH - 6, slotW - 4, COL_UNDERSCORE);
            canvas.drawFastHLine(ux, boxY + boxH - 5, slotW - 4, COL_UNDERSCORE);
        }
    }

    if ((size_t)userInput.length() < displayLen) {
        int curX = startX + (int)userInput.length() * slotW + 2;
        canvas.drawFastHLine(curX, boxY + boxH - 6, slotW - 4, COL_ACCENT);
        canvas.drawFastHLine(curX, boxY + boxH - 5, slotW - 4, COL_ACCENT);
    }

    drawFooter("Tab:ヒント Fn+s:★登録 ESC:終了");
    drawToastIfActive();
    canvas.pushSprite(0, 0);
}

void renderFeedback() {
    size_t wIdx = quizOrder[quizPos];
    const VocabItem& item = VOCAB_LIST[wIdx];
    bool starred = srsStore.contains(static_cast<uint16_t>(wIdx));

    canvas.fillScreen(COL_BG);

    const char* code = LEVEL_META[static_cast<size_t>(item.level)].code;
    String prog = String(quizPos + 1) + " / " + String(quizOrder.size());
    if (starred) {
        prog += " [Lv." + String(lastSrsStageBefore) + "->" + String(lastSrsStageAfter) + "]";
    } else {
        prog += " [" + String(code) + "]";
    }
    drawHeader(prog);

    if (lastWasCorrect) {
        canvas.fillRoundRect(8, 22, 86, 20, 4, COL_CORRECT);
        canvas.setFont(&fonts::Font2);
        canvas.setTextColor(TFT_BLACK);
        canvas.drawCenterString("CORRECT!", 51, 24);

        bool longWord = (strlen(item.word) > 10);
        canvas.setFont(longWord ? &fonts::Font2 : &fonts::Font4);
        canvas.setTextColor(COL_CORRECT);
        canvas.drawString(item.word, 100, longWord ? 24 : 20);

        canvas.setFont(&fonts::efontJA_14);
        canvas.setTextColor(COL_MEANING);
        canvas.drawString(item.meaning, 8, 48);

        if (starred) {
            canvas.setTextColor(COL_ACCENT);
            canvas.drawRightString("★", SCREEN_W - 8, 48);
        }

        drawWrappedEnglish(buildFilledExample(item), 8, 68, SCREEN_W - 16, 16, COL_EX_EN);

        canvas.setFont(&fonts::efontJA_12);
        canvas.setTextColor(COL_EX_JA);
        canvas.drawString(item.exampleJa, 8, 102);
    } else {
        canvas.fillRoundRect(8, 22, 80, 20, 4, COL_WRONG);
        canvas.setFont(&fonts::Font2);
        canvas.setTextColor(TFT_WHITE);
        canvas.drawCenterString(lastWasSkipped ? "SKIPPED" : "WRONG", 48, 24);

        canvas.setFont(&fonts::efontJA_14);
        canvas.setTextColor(COL_MEANING);
        canvas.drawString(item.meaning, 94, 25);

        if (starred) {
            canvas.setTextColor(COL_ACCENT);
            canvas.drawRightString("★", SCREEN_W - 8, 25);
        }

        canvas.setFont(&fonts::efontJA_12);
        canvas.setTextColor(COL_EX_JA);
        canvas.drawString("入力:", 8, 49);
        canvas.setFont(&fonts::Font2);
        canvas.setTextColor(COL_WRONG);
        canvas.drawString(lastSubmitted.length() > 0 ? lastSubmitted : "(なし)", 46, 47);

        canvas.setFont(&fonts::efontJA_12);
        canvas.setTextColor(COL_EX_JA);
        canvas.drawString("正解:", 8, 69);
        bool longWord = (strlen(item.word) > 12);
        canvas.setFont(longWord ? &fonts::Font2 : &fonts::Font4);
        canvas.setTextColor(COL_CORRECT);
        canvas.drawString(item.word, 46, longWord ? 68 : 64);

        drawWrappedEnglish(buildFilledExample(item), 8, 92, SCREEN_W - 16, 14, COL_EX_EN);
    }

    drawFooter("1-9:練習  Ent:次へ  ESC:終了");
    drawToastIfActive();
    canvas.pushSprite(0, 0);
}

void renderPractice() {
    size_t wIdx = quizOrder[quizPos];
    const VocabItem& item = VOCAB_LIST[wIdx];
    bool isLastRound = (practiceDone == practiceTarget - 1);

    canvas.fillScreen(COL_BG);
    drawHeader("書き取り練習 " + String(practiceDone) + " / " + String(practiceTarget));

    // 1. 進捗ゲージ（回数分のセグメント表示）
    int gx = 8, gy = 22, gw = SCREEN_W - 16, gh = 11;
    canvas.fillRoundRect(gx, gy, gw, gh, 3, COL_BAR_BG);
    canvas.drawRoundRect(gx, gy, gw, gh, 3, COL_GOLD_DIM);
    if (practiceTarget > 0) {
        int innerW = gw - 4;
        int gap = 2;
        int segW = (innerW - gap * (practiceTarget - 1)) / practiceTarget;
        for (int i = 0; i < practiceTarget; ++i) {
            int sx = gx + 2 + i * (segW + gap);
            uint16_t col = (i < practiceDone) ? COL_CORRECT : COL_HEADER;
            canvas.fillRoundRect(sx, gy + 2, segW, gh - 4, 2, col);
        }
    }

    // 2. 見本（ラスト1回は英単語を隠して最終テスト）
    if (isLastRound) {
        canvas.setFont(&fonts::efontJA_14);
        canvas.setTextColor(COL_ACCENT);
        canvas.drawCenterString("最終回：見本なしで入力！", SCREEN_W / 2, 43);
    } else {
        bool longWord = (strlen(item.word) > 12);
        canvas.setFont(longWord ? &fonts::Font2 : &fonts::Font4);
        canvas.setTextColor(COL_CORRECT);
        canvas.drawCenterString(item.word, SCREEN_W / 2, longWord ? 41 : 38);
    }

    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextColor(COL_MEANING);
    canvas.drawCenterString(item.meaning, SCREEN_W / 2, 68);

    // 3. 入力エリア（通常回はタイプミスを赤表示、ラスト1回は自力テスト）
    int boxX = 8, boxY = 86, boxW = SCREEN_W - 16, boxH = 27;
    canvas.fillRoundRect(boxX, boxY, boxW, boxH, 4, COL_INPUT_BG);
    canvas.drawRoundRect(boxX, boxY, boxW, boxH, 4, isLastRound ? COL_ACCENT : COL_INPUT_BD);

    size_t targetLen = strlen(item.word);
    size_t displayLen = std::max(targetLen, (size_t)practiceInput.length());

    bool compact = (displayLen > 12);
    canvas.setFont(compact ? &fonts::Font2 : &fonts::Font4);
    int slotW = compact ? 13 : 16;
    if ((int)displayLen * slotW > boxW - 12) {
        slotW = (boxW - 12) / (int)displayLen;
    }
    int totalW = (int)displayLen * slotW;
    int startX = boxX + (boxW - totalW) / 2;
    int charY = compact ? (boxY + 5) : (boxY + 2);

    for (size_t i = 0; i < displayLen; ++i) {
        int cx = startX + (int)i * slotW + slotW / 2;
        if (i < (size_t)practiceInput.length()) {
            char buf[2] = {practiceInput[i], '\0'};
            bool okChar = isLastRound || ((i < targetLen) &&
                          (tolower(static_cast<unsigned char>(practiceInput[i])) ==
                           tolower(static_cast<unsigned char>(item.word[i]))));
            canvas.setTextColor(okChar ? COL_INPUT_TXT : COL_WRONG);
            canvas.drawCenterString(buf, cx, charY);
        } else {
            int ux = startX + (int)i * slotW + 2;
            canvas.drawFastHLine(ux, boxY + boxH - 6, slotW - 4, COL_UNDERSCORE);
            canvas.drawFastHLine(ux, boxY + boxH - 5, slotW - 4, COL_UNDERSCORE);
        }
    }

    if ((size_t)practiceInput.length() < displayLen) {
        int curX = startX + (int)practiceInput.length() * slotW + 2;
        canvas.drawFastHLine(curX, boxY + boxH - 6, slotW - 4, COL_ACCENT);
        canvas.drawFastHLine(curX, boxY + boxH - 5, slotW - 4, COL_ACCENT);
    }

    drawFooter("スペル入力 + Ent   ESC:戻る");
    drawToastIfActive();
    canvas.pushSprite(0, 0);
}

void renderResult() {
    canvas.fillScreen(COL_BG);
    drawHeader("リザルト");

    int total = (int)quizOrder.size();
    int rate = (total > 0) ? (correctCount * 100 / total) : 0;

    canvas.setFont(&fonts::efontJA_16);
    canvas.setTextColor(COL_MEANING);
    canvas.drawCenterString("おつかれさまでした！", SCREEN_W / 2, 24);

    canvas.setFont(&fonts::Font4);
    canvas.setTextColor(rate >= 80 ? COL_CORRECT : COL_ACCENT);
    String scoreStr = String(correctCount) + " / " + String(total) + " (" + String(rate) + "%)";
    canvas.drawCenterString(scoreStr, SCREEN_W / 2, 50);

    canvas.setFont(&fonts::efontJA_12);
    canvas.setTextColor(COL_EX_JA);
    String sub = "ミス: " + String(sessionWrong.size()) + " 語   ヒント: " + String(hintUsedCount) + " 回";
    canvas.drawCenterString(sub, SCREEN_W / 2, 82);

    if (!sessionWrong.empty()) {
        canvas.setTextColor(COL_INPUT_TXT);
        canvas.drawCenterString("[r] 間違えた単語だけすぐ復習", SCREEN_W / 2, 100);
    }

    drawFooter(sessionWrong.empty() ? "Enter/ESC: メニューへ" : "r:ミス復習  Enter/ESC:メニュー");
    drawToastIfActive();
    canvas.pushSprite(0, 0);
}

void renderLicense() {
    canvas.fillScreen(COL_BG);
    drawHeader("ライセンス・出典");

    int maxScroll = std::max(0, LICENSE_LINE_COUNT - LICENSE_VISIBLE_LINES);
    if (licenseScroll < 0) licenseScroll = 0;
    if (licenseScroll > maxScroll) licenseScroll = maxScroll;

    canvas.setFont(&fonts::efontJA_12);
    for (int i = 0; i < LICENSE_VISIBLE_LINES; ++i) {
        int lineIdx = licenseScroll + i;
        if (lineIdx >= LICENSE_LINE_COUNT) break;
        const char* txt = LICENSE_LINES[lineIdx];
        int y = 22 + i * 16;

        if (txt[0] == '[') {
            canvas.setTextColor(COL_GOLD);
        } else if (lineIdx == 0) {
            canvas.setTextColor(COL_MEANING);
        } else {
            canvas.setTextColor(COL_EX_EN);
        }
        canvas.drawString(txt, 8, y);
    }

    int sbX = SCREEN_W - 7;
    int sbY = 22;
    int sbH = 94;
    canvas.fillRoundRect(sbX, sbY, 3, sbH, 1, COL_BAR_BG);
    int thumbH = std::max(10, sbH * LICENSE_VISIBLE_LINES / LICENSE_LINE_COUNT);
    int thumbY = (maxScroll > 0) ? (sbY + (sbH - thumbH) * licenseScroll / maxScroll) : sbY;
    canvas.fillRoundRect(sbX, thumbY, 3, thumbH, 1, COL_GOLD);

    drawFooter("↑↓:スクロール  ESC/Ent:戻る");
    drawToastIfActive();
    canvas.pushSprite(0, 0);
}

void renderCurrentState() {
    switch (appState) {
        case AppState::MENU:        renderMenu(); break;
        case AppState::QUIZ:        renderQuiz(); break;
        case AppState::FEEDBACK:    renderFeedback(); break;
        case AppState::PRACTICE:    renderPractice(); break;
        case AppState::RESULT:      renderResult(); break;
        case AppState::SEARCH:      renderSearch(); break;
        case AppState::WORD_DETAIL: renderWordDetail(); break;
        case AppState::SETTINGS:    renderSettings(); break;
        case AppState::LICENSE:     renderLicense(); break;
    }
}

void returnToMenu() {
    if (appState != AppState::MENU) {
        inBtDeviceList = false;
        appState = AppState::MENU;
        soundFx.playBack();
        renderCurrentState();
    }
}

void toggleStarForWord(size_t wIdx) {
    bool isFull = false;
    bool added = srsStore.toggle(static_cast<uint16_t>(wIdx), &isFull);
    if (isFull) {
        showToast("登録上限 (" + String(SrsStore::MAX_ENTRIES) + " 語) に達しました");
        soundFx.playWrong();
    } else if (added) {
        showToast("★ " + String(VOCAB_LIST[wIdx].word) + " を苦手登録");
        soundFx.playHint();
    } else {
        showToast(String(VOCAB_LIST[wIdx].word) + " の登録を解除");
        soundFx.playBackspace();
    }
    renderCurrentState();
}

void startQuizWithList(std::vector<size_t> list, bool shuffleList, size_t maxCount, bool srsMode) {
    if (list.empty()) return;
    if (shuffleList) {
        std::mt19937 rng(esp_random());
        std::shuffle(list.begin(), list.end(), rng);
    }
    if (maxCount > 0 && list.size() > maxCount) {
        list.resize(maxCount);
    }
    isSrsMode = srsMode;
    quizOrder = std::move(list);
    sessionWrong.clear();
    quizPos = 0;
    correctCount = 0;
    hintUsedCount = 0;
    userInput = "";
    currentUsedHint = false;
    appState = AppState::QUIZ;
    renderCurrentState();
}

void startMenuMode(int mode) {
    size_t qCnt = QUESTION_COUNTS[questionCountIdx];
    if (mode == 0) {
        auto list = collectIndices(true, false);
        if (list.empty()) {
            showToast("全語習得済み！全体から出題");
            list = collectIndices(false, false);
        }
        startQuizWithList(list, true, qCnt, false);
    } else if (mode == 1) {
        auto list = collectIndices(false, false);
        startQuizWithList(list, true, qCnt, false);
    } else if (mode == 2) {
        auto list = collectIndices(false, true);
        if (list.empty()) {
            showToast("このレベルに苦手はありません");
            soundFx.playBackspace();
            renderCurrentState();
            return;
        }
        startQuizWithList(list, true, qCnt, false);
    } else if (mode == 3) {
        auto list = srsStore.buildReviewList(qCnt);
        if (list.empty()) {
            showToast("まず 5.単語検索 か Fn+s で登録");
            soundFx.playBackspace();
            renderCurrentState();
            return;
        }
        startQuizWithList(list, false, qCnt, true);
    } else if (mode == 4) {
        searchQuery = "";
        updateSearchResults();
        appState = AppState::SEARCH;
        renderCurrentState();
    } else if (mode == 5) {
        // 8. 設定（BTキーボード）
        settingsCursor = 0;
        inBtDeviceList = false;
        appState = AppState::SETTINGS;
        renderCurrentState();
    } else if (mode == 6) {
        // 9. ライセンス・出典
        licenseScroll = 0;
        appState = AppState::LICENSE;
        renderCurrentState();
    }
}

void submitAnswer(bool skipped) {
    size_t idx = quizOrder[quizPos];
    const VocabItem& item = VOCAB_LIST[idx];

    lastWasSkipped = skipped;
    lastSubmitted = userInput;

    String normalizedInput = toLowerTrimmed(userInput);
    String normalizedWord  = toLowerTrimmed(String(item.word));

    lastWasCorrect = (!skipped && normalizedInput == normalizedWord);
    if (lastWasCorrect) {
        correctCount++;
        recordResult(idx, true);
        soundFx.playCorrect();
    } else {
        sessionWrong.push_back(idx);
        recordResult(idx, false);
        soundFx.playWrong();
    }

    appState = AppState::FEEDBACK;
    renderCurrentState();
}

void nextQuestionOrResult() {
    if (quizPos + 1 < quizOrder.size()) {
        quizPos++;
        userInput = "";
        currentUsedHint = false;
        appState = AppState::QUIZ;
    } else {
        srsStore.advanceTick(1);
        appState = AppState::RESULT;
        soundFx.playComplete();
    }
    renderCurrentState();
}

void applyHint() {
    const VocabItem& item = VOCAB_LIST[quizOrder[quizPos]];
    String target(item.word);
    String curLower = userInput;
    curLower.toLowerCase();

    size_t matchLen = 0;
    while (matchLen < curLower.length() && matchLen < target.length() &&
           curLower[matchLen] == tolower(target[matchLen])) {
        matchLen++;
    }

    if (matchLen < target.length()) {
        userInput = target.substring(0, matchLen + 1);
        if (!currentUsedHint) {
            currentUsedHint = true;
            hintUsedCount++;
        }
        soundFx.playHint();
        renderCurrentState();
    }
}

// 本体キーボード状態を共通入力イベントへ変換
std::vector<UnifiedInput> translateCardputerKeys(const Keyboard_Class::KeysState& st) {
    std::vector<UnifiedInput> events;

    if (st.fn) {
        if (st.del) {
            UnifiedInput ev; ev.pass = true; events.push_back(ev);
            return events;
        }
        for (char c : st.word) {
            UnifiedInput ev;
            if (c == '`' || c == '~')      ev.esc = true;
            else if (c == '=' || c == '+') ev.volUp = true;
            else if (c == '-' || c == '_') ev.volDown = true;
            else if (c == 'm' || c == 'M') ev.mute = true;
            else if (c == 's' || c == 'S') ev.star = true;
            else if (c == ';')             ev.up = true;
            else if (c == '.')             ev.down = true;
            else if (c == ',')             ev.left = true;
            else if (c == '/')             ev.right = true;
            if (ev.any()) events.push_back(ev);
        }
        return events;
    }

    if (st.enter) { UnifiedInput ev; ev.enter = true; events.push_back(ev); }
    if (st.del)   { UnifiedInput ev; ev.del = true;   events.push_back(ev); }
    if (st.tab)   { UnifiedInput ev; ev.tab = true;   events.push_back(ev); }
    if (st.space) { UnifiedInput ev; ev.ch = ' ';     events.push_back(ev); }

    for (char c : st.word) {
        UnifiedInput ev;
        if (c == '`' || c == '~') {
            ev.esc = true;
        } else if (appState != AppState::QUIZ && appState != AppState::PRACTICE && c == ';') {
            ev.up = true;
        } else if (appState != AppState::QUIZ && appState != AppState::PRACTICE && c == '.') {
            ev.down = true;
        } else if (appState == AppState::MENU && c == ',') {
            ev.left = true;
        } else if (appState == AppState::MENU && c == '/') {
            ev.right = true;
        } else {
            ev.ch = c;
        }
        if (ev.any()) events.push_back(ev);
    }
    return events;
}

void executeSettingsAction(int idx) {
    if (idx == 0) {
        // BLE スキャン
        drawBusyOverlay("BTスキャン中 (4秒)...");
        scannedDevices = btKb.scanDevices(4);
        btListCursor = 0;
        btListScroll = 0;
        inBtDeviceList = true;
        soundFx.playHint();
        renderCurrentState();
    } else if (idx == 1) {
        if (btKb.isConnected()) {
            btKb.disconnect(false);
            showToast("BTキーボードを切断しました");
            soundFx.playBack();
            renderCurrentState();
        } else if (btKb.hasSavedDevice()) {
            drawBusyOverlay("再接続中...");
            bool ok = btKb.reconnectSaved();
            if (ok) {
                showToast("接続: " + btKb.getConnectedName());
                soundFx.playCorrect();
            } else {
                showToast("再接続できませんでした");
                soundFx.playWrong();
            }
            renderCurrentState();
        }
    } else if (idx == 2) {
        btKb.resetAllBonds();
        showToast("ペアリング情報をリセットしました");
        soundFx.playBack();
        renderCurrentState();
    }
}

void handleUnifiedInput(const UnifiedInput& ev) {
    // 1. 全画面共通の音量・ミュート・苦手登録・ESC
    if (ev.volUp) {
        soundFx.volumeUp();
        showToast("音量: " + String(soundFx.getPercent()) + " %");
        renderCurrentState();
        return;
    }
    if (ev.volDown) {
        soundFx.volumeDown();
        showToast(soundFx.isMuted() ? "ミュート" : ("音量: " + String(soundFx.getPercent()) + " %"));
        renderCurrentState();
        return;
    }
    if (ev.mute) {
        soundFx.toggleMute();
        showToast(soundFx.isMuted() ? "ミュート ON" : ("音量: " + String(soundFx.getPercent()) + " %"));
        renderCurrentState();
        return;
    }
    if (ev.star) {
        if ((appState == AppState::QUIZ || appState == AppState::FEEDBACK) &&
            quizPos < quizOrder.size()) {
            toggleStarForWord(quizOrder[quizPos]);
            return;
        }
        if (appState == AppState::WORD_DETAIL) {
            toggleStarForWord(detailWordIdx);
            return;
        }
        if (appState == AppState::SEARCH &&
            !searchMatches.empty() && searchCursor < (int)searchMatches.size()) {
            toggleStarForWord(searchMatches[searchCursor]);
            if (searchQuery.length() == 0) {
                int prevCursor = searchCursor;
                updateSearchResults();
                if (!searchMatches.empty()) {
                    searchCursor = std::min(prevCursor, (int)searchMatches.size() - 1);
                }
                renderCurrentState();
            }
            return;
        }
    }
    if (ev.esc) {
        if (appState == AppState::PRACTICE) {
            appState = AppState::FEEDBACK;
            soundFx.playBack();
            renderCurrentState();
            return;
        }
        if (appState == AppState::WORD_DETAIL) {
            appState = AppState::SEARCH;
            if (searchQuery.length() == 0) {
                int prevCursor = searchCursor;
                updateSearchResults();
                if (!searchMatches.empty()) {
                    searchCursor = std::min(prevCursor, (int)searchMatches.size() - 1);
                }
            }
            soundFx.playBack();
            renderCurrentState();
            return;
        }
        if (appState == AppState::SETTINGS && inBtDeviceList) {
            inBtDeviceList = false;
            soundFx.playBack();
            renderCurrentState();
            return;
        }
        if (appState != AppState::MENU) {
            returnToMenu();
        }
        return;
    }

    // 2. 各画面の入力処理
    if (appState == AppState::MENU) {
        if (ev.up || ev.ch == 'w' || ev.ch == 'k') {
            menuCursor = (menuCursor + MENU_TOTAL_ROWS - 1) % MENU_TOTAL_ROWS;
            soundFx.playKeyClick();
            renderCurrentState();
            return;
        }
        if (ev.down || ev.ch == 's' || ev.ch == 'j') {
            menuCursor = (menuCursor + 1) % MENU_TOTAL_ROWS;
            soundFx.playKeyClick();
            renderCurrentState();
            return;
        }
        if (ev.left || ev.ch == 'a' || ev.ch == 'h') {
            if (menuCursor == 0) {
                selectedLevel = (selectedLevel + LEVEL_OPTION_COUNT - 1) % LEVEL_OPTION_COUNT;
                saveSelectedLevel();
                soundFx.playKeyClick();
                renderCurrentState();
            } else if (menuCursor >= 1 && menuCursor <= 4) {
                questionCountIdx = (questionCountIdx + QUESTION_COUNT_OPTIONS - 1) % QUESTION_COUNT_OPTIONS;
                saveQuestionCount();
                soundFx.playKeyClick();
                renderCurrentState();
            }
            return;
        }
        if (ev.right || ev.ch == 'd' || ev.ch == 'l') {
            if (menuCursor == 0) {
                selectedLevel = (selectedLevel + 1) % LEVEL_OPTION_COUNT;
                saveSelectedLevel();
                soundFx.playKeyClick();
                renderCurrentState();
            } else if (menuCursor >= 1 && menuCursor <= 4) {
                questionCountIdx = (questionCountIdx + 1) % QUESTION_COUNT_OPTIONS;
                saveQuestionCount();
                soundFx.playKeyClick();
                renderCurrentState();
            }
            return;
        }
        if (ev.ch >= '1' && ev.ch <= '5') {
            int m = ev.ch - '1';
            menuCursor = m + 1;
            soundFx.playKeyClick();
            startMenuMode(m);
            return;
        }
        if (ev.ch == '8') {
            menuCursor = 6;
            soundFx.playKeyClick();
            startMenuMode(5);
            return;
        }
        if (ev.ch == '9') {
            menuCursor = 7;
            soundFx.playKeyClick();
            startMenuMode(6);
            return;
        }
        if (ev.enter) {
            soundFx.playKeyClick();
            if (menuCursor == 0) {
                menuCursor = 1;
                renderCurrentState();
            } else {
                startMenuMode(menuCursor - 1);
            }
        }
        return;
    }

    if (appState == AppState::SETTINGS) {
        if (!inBtDeviceList) {
            if (ev.up || ev.ch == 'w' || ev.ch == 'k') {
                settingsCursor = (settingsCursor + 2) % 3;
                soundFx.playKeyClick();
                renderCurrentState();
                return;
            }
            if (ev.down || ev.ch == 's' || ev.ch == 'j') {
                settingsCursor = (settingsCursor + 1) % 3;
                soundFx.playKeyClick();
                renderCurrentState();
                return;
            }
            if (ev.ch >= '1' && ev.ch <= '3') {
                settingsCursor = ev.ch - '1';
                soundFx.playKeyClick();
                executeSettingsAction(settingsCursor);
                return;
            }
            if (ev.enter) {
                soundFx.playKeyClick();
                executeSettingsAction(settingsCursor);
                return;
            }
            if (ev.del) {
                returnToMenu();
            }
        } else {
            if (ev.up || ev.ch == 'w' || ev.ch == 'k') {
                if (!scannedDevices.empty()) {
                    btListCursor = (btListCursor + (int)scannedDevices.size() - 1) % (int)scannedDevices.size();
                    soundFx.playKeyClick();
                    renderCurrentState();
                }
                return;
            }
            if (ev.down || ev.ch == 's' || ev.ch == 'j') {
                if (!scannedDevices.empty()) {
                    btListCursor = (btListCursor + 1) % (int)scannedDevices.size();
                    soundFx.playKeyClick();
                    renderCurrentState();
                }
                return;
            }
            if (ev.del) {
                inBtDeviceList = false;
                soundFx.playBack();
                renderCurrentState();
                return;
            }
            if (ev.enter && !scannedDevices.empty() && btListCursor < (int)scannedDevices.size()) {
                const auto dev = scannedDevices[btListCursor];
                drawBusyOverlay("接続中: " + dev.name.substring(0, 14));
                bool ok = btKb.connectTo(dev.addr, dev.addrType, dev.name);
                if (ok) {
                    inBtDeviceList = false;
                    showToast("接続しました: " + dev.name);
                    soundFx.playCorrect();
                } else {
                    showToast("接続失敗 (ペアリング確認)");
                    soundFx.playWrong();
                }
                renderCurrentState();
            }
        }
        return;
    }

    if (appState == AppState::SEARCH) {
        if (ev.tab || ev.down) {
            if (!searchMatches.empty()) {
                searchCursor = (searchCursor + 1) % (int)searchMatches.size();
                soundFx.playKeyClick();
                renderCurrentState();
            }
            return;
        }
        if (ev.up) {
            if (!searchMatches.empty()) {
                searchCursor = (searchCursor + (int)searchMatches.size() - 1) % (int)searchMatches.size();
                soundFx.playKeyClick();
                renderCurrentState();
            }
            return;
        }
        if (ev.del) {
            if (searchQuery.length() > 0) {
                searchQuery.remove(searchQuery.length() - 1);
                updateSearchResults();
                soundFx.playBackspace();
                renderCurrentState();
            }
            return;
        }
        if (ev.enter) {
            if (!searchMatches.empty() && searchCursor < (int)searchMatches.size()) {
                detailWordIdx = searchMatches[searchCursor];
                appState = AppState::WORD_DETAIL;
                soundFx.playKeyClick();
                renderCurrentState();
            }
            return;
        }
        if ((ev.ch >= 'a' && ev.ch <= 'z') || (ev.ch >= 'A' && ev.ch <= 'Z') ||
            ev.ch == '-' || ev.ch == '\'') {
            if (searchQuery.length() < 18) {
                searchQuery += ev.ch;
                updateSearchResults();
                soundFx.playKeyClick();
                renderCurrentState();
            }
        }
        return;
    }

    if (appState == AppState::WORD_DETAIL) {
        if (ev.enter || ev.del || ev.ch == ' ') {
            appState = AppState::SEARCH;
            if (searchQuery.length() == 0) {
                int prevCursor = searchCursor;
                updateSearchResults();
                if (!searchMatches.empty()) {
                    searchCursor = std::min(prevCursor, (int)searchMatches.size() - 1);
                }
            }
            soundFx.playBack();
            renderCurrentState();
        }
        return;
    }

    if (appState == AppState::LICENSE) {
        int maxScroll = std::max(0, LICENSE_LINE_COUNT - LICENSE_VISIBLE_LINES);
        if (ev.up || ev.ch == 'w' || ev.ch == 'k') {
            if (licenseScroll > 0) {
                licenseScroll--;
                soundFx.playKeyClick();
                renderCurrentState();
            }
            return;
        }
        if (ev.down || ev.ch == 's' || ev.ch == 'j') {
            if (licenseScroll < maxScroll) {
                licenseScroll++;
                soundFx.playKeyClick();
                renderCurrentState();
            }
            return;
        }
        if (ev.enter || ev.del || ev.ch == ' ') {
            returnToMenu();
        }
        return;
    }

    if (appState == AppState::QUIZ) {
        if (ev.pass) {
            submitAnswer(true);
            return;
        }
        if (ev.tab) {
            applyHint();
            return;
        }
        if (ev.del) {
            if (userInput.length() > 0) {
                userInput.remove(userInput.length() - 1);
                soundFx.playBackspace();
                renderCurrentState();
            }
            return;
        }
        if (ev.enter) {
            if (userInput.length() > 0) {
                submitAnswer(false);
            }
            return;
        }
        if ((ev.ch >= 'a' && ev.ch <= 'z') || (ev.ch >= 'A' && ev.ch <= 'Z') ||
            ev.ch == '-' || ev.ch == '\'' || ev.ch == ' ') {
            if (userInput.length() < 24) {
                userInput += ev.ch;
                soundFx.playKeyClick();
                renderCurrentState();
            }
        }
        return;
    }

    if (appState == AppState::FEEDBACK) {
        if (ev.ch >= '1' && ev.ch <= '9') {
            practiceTarget = ev.ch - '0';
            practiceDone   = 0;
            practiceInput  = "";
            appState = AppState::PRACTICE;
            soundFx.playKeyClick();
            renderCurrentState();
            return;
        }
        if (ev.enter || ev.ch == ' ') {
            soundFx.playKeyClick();
            nextQuestionOrResult();
        }
        return;
    }

    if (appState == AppState::PRACTICE) {
        if (ev.del) {
            if (practiceInput.length() > 0) {
                practiceInput.remove(practiceInput.length() - 1);
                soundFx.playBackspace();
                renderCurrentState();
            }
            return;
        }
        if (ev.enter) {
            if (practiceInput.length() == 0) return;
            const VocabItem& item = VOCAB_LIST[quizOrder[quizPos]];
            bool isLastRound = (practiceDone == practiceTarget - 1);
            if (toLowerTrimmed(practiceInput) == toLowerTrimmed(String(item.word))) {
                practiceDone++;
                practiceInput = "";
                if (practiceDone >= practiceTarget) {
                    renderCurrentState(); // 満タンゲージを一瞬見せる
                    soundFx.playComplete();
                    delay(180);
                    showToast("練習完了 (" + String(practiceTarget) + " 回)！");
                    appState = AppState::FEEDBACK;
                    renderCurrentState();
                } else {
                    soundFx.playCorrect();
                    renderCurrentState();
                }
            } else {
                soundFx.playWrong();
                if (isLastRound) {
                    showToast("正解: " + String(item.word), 1800);
                } else {
                    showToast("スペルを確認してください");
                }
                practiceInput = "";
                renderCurrentState();
            }
            return;
        }
        if ((ev.ch >= 'a' && ev.ch <= 'z') || (ev.ch >= 'A' && ev.ch <= 'Z') ||
            ev.ch == '-' || ev.ch == '\'' || ev.ch == ' ') {
            if (practiceInput.length() < 24) {
                practiceInput += ev.ch;
                soundFx.playKeyClick();
                renderCurrentState();
            }
        }
        return;
    }

    if (appState == AppState::RESULT) {
        if ((ev.ch == 'r' || ev.ch == 'R') && !sessionWrong.empty()) {
            soundFx.playKeyClick();
            std::vector<size_t> retryList = sessionWrong;
            startQuizWithList(retryList, true, 0, isSrsMode);
            return;
        }
        if (ev.enter || ev.ch == ' ') {
            soundFx.playKeyClick();
            appState = AppState::MENU;
            renderCurrentState();
        }
    }
}

} // namespace

void setup() {
    Serial.begin(115200);
    auto cfg = M5.config();
    M5Cardputer.begin(cfg, true);

    if (M5Cardputer.Display.width() < M5Cardputer.Display.height()) {
        M5Cardputer.Display.setRotation(1);
    }
    M5Cardputer.Display.setBrightness(200);
    canvas.setColorDepth(16);
    canvas.createSprite(SCREEN_W, SCREEN_H);

    soundFx.begin();
    srsStore.begin();
    btKb.begin();
    loadProgress();

    showSplashScreen();
    renderCurrentState();
}

void loop() {
    M5Cardputer.update();

    if (M5Cardputer.BtnA.wasPressed()) {
        if (appState == AppState::PRACTICE) {
            appState = AppState::FEEDBACK;
            soundFx.playBack();
            renderCurrentState();
        } else {
            returnToMenu();
        }
    }

    // 本体キーボード入力
    if (M5Cardputer.Keyboard.isChange()) {
        if (M5Cardputer.Keyboard.isPressed()) {
            auto st = M5Cardputer.Keyboard.keysState();
            auto events = translateCardputerKeys(st);
            for (const auto& ev : events) {
                handleUnifiedInput(ev);
            }
        }
    }

    // Bluetooth キーボード入力
    UnifiedInput btEv;
    while (btKb.popInput(btEv)) {
        handleUnifiedInput(btEv);
    }

    // BT接続状態の変化をヘッダーへ即反映
    static bool prevBtConnected = false;
    bool curBtConnected = btKb.isConnected();
    if (curBtConnected != prevBtConnected) {
        prevBtConnected = curBtConnected;
        renderCurrentState();
    }

    // トーストの自動消去
    static bool wasToastVisible = false;
    bool toastVisible = (millis() < toastUntilMs && toastText.length() > 0);
    if (wasToastVisible && !toastVisible) {
        renderCurrentState();
    }
    wasToastVisible = toastVisible;

    delay(10);
}
