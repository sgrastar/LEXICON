#pragma once
#include <M5Cardputer.h>
#include <Preferences.h>

class SoundFX {
public:
    static constexpr int MAX_LEVEL = 20; // 0..20 (0%, 5%, 10%, ..., 100%)

    void begin() {
        prefs_.begin("vocab_cfg", false);
        level_ = prefs_.getInt("vol5", 6); // デフォルト 30%
        if (level_ < 0 || level_ > MAX_LEVEL) level_ = 6;
        lastNonZeroLevel_ = (level_ > 0) ? level_ : 6;
        applyVolume();
    }

    int getLevel() const { return level_; }
    int getPercent() const { return level_ * 5; }
    bool isMuted() const { return level_ == 0; }

    void volumeUp() {
        if (level_ < MAX_LEVEL) {
            level_++;
            lastNonZeroLevel_ = level_;
            saveAndApply();
        }
        playVolumePreview();
    }

    void volumeDown() {
        if (level_ > 0) {
            level_--;
            if (level_ > 0) lastNonZeroLevel_ = level_;
            saveAndApply();
        }
        playVolumePreview();
    }

    void toggleMute() {
        if (level_ == 0) {
            level_ = (lastNonZeroLevel_ > 0) ? lastNonZeroLevel_ : 6;
        } else {
            lastNonZeroLevel_ = level_;
            level_ = 0;
        }
        saveAndApply();
        if (level_ > 0) {
            playVolumePreview();
        }
    }

    void playKeyClick() {
        if (level_ == 0) return;
        M5Cardputer.Speaker.tone(1800, 18);
    }

    void playBackspace() {
        if (level_ == 0) return;
        M5Cardputer.Speaker.tone(900, 22);
    }

    void playBack() {
        if (level_ == 0) return;
        M5Cardputer.Speaker.tone(880, 35);
        delay(38);
        M5Cardputer.Speaker.tone(587, 55);
    }

    void playHint() {
        if (level_ == 0) return;
        M5Cardputer.Speaker.tone(1320, 45);
    }

    void playCorrect() {
        if (level_ == 0) return;
        M5Cardputer.Speaker.tone(1046, 70);
        delay(75);
        M5Cardputer.Speaker.tone(1568, 120);
    }

    void playWrong() {
        if (level_ == 0) return;
        M5Cardputer.Speaker.tone(330, 110);
        delay(115);
        M5Cardputer.Speaker.tone(247, 160);
    }

    void playComplete() {
        if (level_ == 0) return;
        M5Cardputer.Speaker.tone(1046, 80);
        delay(90);
        M5Cardputer.Speaker.tone(1318, 80);
        delay(90);
        M5Cardputer.Speaker.tone(1568, 160);
    }

    void playVolumePreview() {
        if (level_ == 0) return;
        M5Cardputer.Speaker.tone(1100 + level_ * 40, 40);
    }

private:
    Preferences prefs_;
    int level_ = 6;
    int lastNonZeroLevel_ = 6;

    void applyVolume() {
        uint8_t v = (level_ == 0) ? 0 : static_cast<uint8_t>((level_ * 255 + MAX_LEVEL / 2) / MAX_LEVEL);
        M5Cardputer.Speaker.setVolume(v);
    }

    void saveAndApply() {
        applyVolume();
        prefs_.putInt("vol5", level_);
    }
};
