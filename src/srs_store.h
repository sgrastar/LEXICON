#pragma once
#include <Preferences.h>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

struct SrsEntry {
    uint16_t wordIdx; // VOCAB_LIST のインデックス
    uint8_t  stage;   // 0..6 (忘却曲線ステージ)
    uint8_t  streak;  // 連続正解数
    uint16_t dueTick; // 次回復習タイミング
};

class SrsStore {
public:
    static constexpr size_t MAX_ENTRIES = 128; // 128 * 6 = 768 bytes (NVS 1エントリに余裕で収まる)
    static constexpr uint8_t MAX_STAGE  = 6;

    // エビングハウス忘却曲線ベースの段階的間隔（論理ティック単位）
    static uint16_t intervalForStage(uint8_t stage) {
        static constexpr uint16_t INTERVALS[MAX_STAGE + 1] = {0, 1, 3, 7, 15, 30, 60};
        if (stage > MAX_STAGE) stage = MAX_STAGE;
        return INTERVALS[stage];
    }

    void begin() {
        prefs_.begin("vocab_srs", false);
        tick_ = static_cast<uint16_t>(prefs_.getUInt("tick", 1));
        // 電源投入ごとに時間を 1 進めて、忘れかけた単語が自然に復習対象へ上がるようにする
        tick_++;
        count_ = prefs_.getUInt("cnt", 0);
        if (count_ > MAX_ENTRIES) count_ = 0;
        if (count_ > 0 && prefs_.getBytesLength("data") == count_ * sizeof(SrsEntry)) {
            prefs_.getBytes("data", entries_, count_ * sizeof(SrsEntry));
        } else {
            count_ = 0;
        }
        prefs_.putUInt("tick", tick_);
    }

    void advanceTick(uint16_t delta = 1) {
        tick_ += delta;
        prefs_.putUInt("tick", tick_);
    }

    size_t size() const { return count_; }
    uint16_t currentTick() const { return tick_; }

    int findIndex(uint16_t wordIdx) const {
        for (size_t i = 0; i < count_; ++i) {
            if (entries_[i].wordIdx == wordIdx) return static_cast<int>(i);
        }
        return -1;
    }

    bool contains(uint16_t wordIdx) const {
        return findIndex(wordIdx) >= 0;
    }

    uint8_t getStage(uint16_t wordIdx) const {
        int pos = findIndex(wordIdx);
        return (pos >= 0) ? entries_[pos].stage : 0;
    }

    // 登録（既登録なら false、満杯でも false）
    bool add(uint16_t wordIdx) {
        if (contains(wordIdx)) return false;
        if (count_ >= MAX_ENTRIES) return false;
        entries_[count_] = SrsEntry{wordIdx, 0, 0, tick_};
        count_++;
        save();
        return true;
    }

    // 登録解除
    bool remove(uint16_t wordIdx) {
        int pos = findIndex(wordIdx);
        if (pos < 0) return false;
        for (size_t i = static_cast<size_t>(pos); i + 1 < count_; ++i) {
            entries_[i] = entries_[i + 1];
        }
        count_--;
        save();
        return true;
    }

    // 登録/解除トグル（戻り値: true=登録された, false=解除された）
    bool toggle(uint16_t wordIdx, bool* isFullOut = nullptr) {
        if (isFullOut) *isFullOut = false;
        if (contains(wordIdx)) {
            remove(wordIdx);
            return false;
        }
        if (count_ >= MAX_ENTRIES) {
            if (isFullOut) *isFullOut = true;
            return false;
        }
        add(wordIdx);
        return true;
    }

    // 復習期限が来ている単語数
    size_t countDue() const {
        size_t c = 0;
        for (size_t i = 0; i < count_; ++i) {
            if (static_cast<int16_t>(entries_[i].dueTick - tick_) <= 0) {
                c++;
            }
        }
        return c;
    }

    // 忘却曲線に従って出題リストを生成（期限到来を優先、足りなければ期限が近い順に追加）
    std::vector<size_t> buildReviewList(size_t maxCount) const {
        std::vector<const SrsEntry*> due;
        std::vector<const SrsEntry*> upcoming;
        for (size_t i = 0; i < count_; ++i) {
            if (static_cast<int16_t>(entries_[i].dueTick - tick_) <= 0) {
                due.push_back(&entries_[i]);
            } else {
                upcoming.push_back(&entries_[i]);
            }
        }

        // ステージが低い（忘れやすい）順、同じなら期限が古い順
        auto cmpDue = [](const SrsEntry* a, const SrsEntry* b) {
            if (a->stage != b->stage) return a->stage < b->stage;
            return static_cast<int16_t>(a->dueTick - b->dueTick) < 0;
        };
        std::sort(due.begin(), due.end(), cmpDue);

        auto cmpUpcoming = [](const SrsEntry* a, const SrsEntry* b) {
            return static_cast<int16_t>(a->dueTick - b->dueTick) < 0;
        };
        std::sort(upcoming.begin(), upcoming.end(), cmpUpcoming);

        std::vector<size_t> out;
        for (const auto* e : due) {
            out.push_back(e->wordIdx);
            if (maxCount > 0 && out.size() >= maxCount) return out;
        }
        // 要復習が0件、または指定数に満たない場合は、次の復習が近い単語を先取り出題
        for (const auto* e : upcoming) {
            out.push_back(e->wordIdx);
            if (maxCount > 0 && out.size() >= maxCount) return out;
        }
        return out;
    }

    // 回答結果を忘却曲線へ反映
    void recordReview(uint16_t wordIdx, bool correct) {
        int pos = findIndex(wordIdx);
        if (pos < 0) return;
        SrsEntry& e = entries_[pos];
        if (correct) {
            if (e.stage < MAX_STAGE) e.stage++;
            if (e.streak < 255) e.streak++;
            e.dueTick = tick_ + intervalForStage(e.stage);
        } else {
            e.stage = 0;
            e.streak = 0;
            e.dueTick = tick_; // すぐ再出題対象に
        }
        save();
    }

private:
    Preferences prefs_;
    SrsEntry entries_[MAX_ENTRIES];
    size_t count_ = 0;
    uint16_t tick_ = 1;

    void save() {
        prefs_.putUInt("cnt", static_cast<uint32_t>(count_));
        if (count_ > 0) {
            prefs_.putBytes("data", entries_, count_ * sizeof(SrsEntry));
        }
        prefs_.putUInt("tick", tick_);
    }
};
