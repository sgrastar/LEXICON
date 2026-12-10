#pragma once
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <Preferences.h>
#include <cstring>
#include <vector>

struct UnifiedInput {
    char ch = 0;
    bool enter = false;
    bool del = false;
    bool tab = false;
    bool esc = false;
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool star = false;
    bool pass = false;
    bool volUp = false;
    bool volDown = false;
    bool mute = false;

    bool any() const {
        return ch != 0 || enter || del || tab || esc ||
               up || down || left || right ||
               star || pass || volUp || volDown || mute;
    }
};

struct BtDeviceInfo {
    String name;
    String addr;
    uint8_t addrType;
    int rssi;
    bool isHid;
};

class BtKeyboardManager {
public:
    void begin() {
        prefs_.begin("vocab_bt", false);
        savedAddr_ = prefs_.getString("addr", "");
        savedName_ = prefs_.getString("name", "");
        savedAddrType_ = static_cast<uint8_t>(prefs_.getUChar("atype", 0));

        NimBLEDevice::init("LEXICON");
        NimBLEDevice::setPower(ESP_PWR_LVL_P6);
        NimBLEDevice::setSecurityAuth(true, false, true); // Bonding + SC (Just Works)
        NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);

        instance_ = this;
        initialized_ = true;
    }

    bool isConnected() const {
        return connected_ && client_ && client_->isConnected();
    }

    bool hasSavedDevice() const {
        return savedAddr_.length() > 0;
    }

    String getConnectedName() const {
        if (connectedName_.length() > 0) return connectedName_;
        if (savedName_.length() > 0) return savedName_;
        return savedAddr_;
    }

    String getSavedName() const {
        return savedName_.length() > 0 ? savedName_ : savedAddr_;
    }

    // 周辺 BLE デバイスをスキャン（HID サービスを持つものを優先）
    std::vector<BtDeviceInfo> scanDevices(uint32_t durationSec = 4) {
        std::vector<BtDeviceInfo> results;
        if (!initialized_) return results;

        NimBLEScan* scan = NimBLEDevice::getScan();
        scan->setActiveScan(true);
        scan->setInterval(45);
        scan->setWindow(30);
        scan->clearResults();

        NimBLEScanResults found = scan->start(durationSec, false);
        NimBLEUUID hidUuid(static_cast<uint16_t>(0x1812));

        for (int i = 0; i < found.getCount(); ++i) {
            NimBLEAdvertisedDevice dev = found.getDevice(i);
            bool isHid = dev.isAdvertisingService(hidUuid) || (dev.getAppearance() == 0x03C1);
            String name = dev.haveName() ? String(dev.getName().c_str()) : "";
            // 名前も無く HID でもない無関係なビーコンは除外
            if (!isHid && name.length() == 0) continue;

            BtDeviceInfo info;
            info.name = name.length() > 0 ? name : String(dev.getAddress().toString().c_str());
            info.addr = String(dev.getAddress().toString().c_str());
            info.addrType = dev.getAddressType();
            info.rssi = dev.getRSSI();
            info.isHid = isHid;
            results.push_back(info);
        }
        scan->clearResults();

        // HID デバイス優先、次に電波強度順
        std::sort(results.begin(), results.end(), [](const BtDeviceInfo& a, const BtDeviceInfo& b) {
            if (a.isHid != b.isHid) return a.isHid > b.isHid;
            return a.rssi > b.rssi;
        });
        return results;
    }

    bool connectTo(const String& addrStr, uint8_t addrType, const String& name) {
        if (!initialized_ || addrStr.length() == 0) return false;
        disconnect(false);

        NimBLEAddress targetAddr(addrStr.c_str(), addrType);
        client_ = NimBLEDevice::getClientByPeerAddress(targetAddr);
        if (!client_) {
            client_ = NimBLEDevice::createClient(targetAddr);
        }
        if (!client_) return false;

        client_->setClientCallbacks(&clientCallbacks_, false);
        client_->setConnectionParams(12, 24, 0, 100);
        client_->setConnectTimeout(6);

        if (!client_->connect()) {
            return false;
        }

        // セキュリティ確立（ペアリング・ボンディング）
        client_->secureConnection();

        NimBLERemoteService* hidSvc = client_->getService(NimBLEUUID(static_cast<uint16_t>(0x1812)));
        if (!hidSvc) {
            client_->disconnect();
            return false;
        }

        // Protocol Mode を Report Mode (1) に設定を試みる（存在すれば）
        NimBLERemoteCharacteristic* protoChr = hidSvc->getCharacteristic(NimBLEUUID(static_cast<uint16_t>(0x2A4E)));
        if (protoChr && protoChr->canWriteNoResponse()) {
            uint8_t reportMode = 1;
            protoChr->writeValue(&reportMode, 1, false);
        }

        int subscribed = 0;
        auto* chars = hidSvc->getCharacteristics(true);
        if (chars) {
            for (auto* chr : *chars) {
                uint16_t u16 = chr->getUUID().getNative()->u16.value;
                if ((u16 == 0x2A4D || u16 == 0x2A22) && chr->canNotify()) {
                    if (chr->subscribe(true, notifyCallback)) {
                        subscribed++;
                    }
                }
            }
        }

        if (subscribed == 0) {
            client_->disconnect();
            return false;
        }

        connected_ = true;
        connectedName_ = name;
        savedAddr_ = addrStr;
        savedAddrType_ = addrType;
        savedName_ = name;
        prefs_.putString("addr", savedAddr_);
        prefs_.putString("name", savedName_);
        prefs_.putUChar("atype", savedAddrType_);
        memset(prevKeys_, 0, sizeof(prevKeys_));
        return true;
    }

    bool reconnectSaved() {
        if (!hasSavedDevice()) return false;
        return connectTo(savedAddr_, savedAddrType_, savedName_);
    }

    void disconnect(bool forgetSaved) {
        if (client_ && client_->isConnected()) {
            client_->disconnect();
        }
        connected_ = false;
        connectedName_ = "";
        memset(prevKeys_, 0, sizeof(prevKeys_));
        if (forgetSaved) {
            savedAddr_ = "";
            savedName_ = "";
            savedAddrType_ = 0;
            prefs_.remove("addr");
            prefs_.remove("name");
            prefs_.remove("atype");
        }
    }

    void resetAllBonds() {
        disconnect(true);
        if (initialized_) {
            NimBLEDevice::deleteAllBonds();
        }
    }

    // メインループから1イベント取り出す
    bool popInput(UnifiedInput& out) {
        if (queueHead_ == queueTail_) return false;
        out = queue_[queueTail_];
        queueTail_ = (queueTail_ + 1) % QUEUE_SIZE;
        return true;
    }

private:
    class ClientCallbacks : public NimBLEClientCallbacks {
        void onDisconnect(NimBLEClient* pClient) override {
            if (instance_) {
                instance_->connected_ = false;
                memset(instance_->prevKeys_, 0, sizeof(instance_->prevKeys_));
            }
        }
    };

    static constexpr size_t QUEUE_SIZE = 32;
    UnifiedInput queue_[QUEUE_SIZE];
    volatile size_t queueHead_ = 0;
    volatile size_t queueTail_ = 0;

    Preferences prefs_;
    NimBLEClient* client_ = nullptr;
    ClientCallbacks clientCallbacks_;
    bool initialized_ = false;
    volatile bool connected_ = false;
    String connectedName_ = "";
    String savedAddr_ = "";
    String savedName_ = "";
    uint8_t savedAddrType_ = 0;
    uint8_t prevKeys_[6] = {0};

    static BtKeyboardManager* instance_;

    void pushInput(const UnifiedInput& ev) {
        if (!ev.any()) return;
        size_t nextHead = (queueHead_ + 1) % QUEUE_SIZE;
        if (nextHead == queueTail_) return; // キュー満杯
        queue_[queueHead_] = ev;
        queueHead_ = nextHead;
    }

    static bool isKeyInArray(uint8_t code, const uint8_t arr[6]) {
        for (int i = 0; i < 6; ++i) {
            if (arr[i] == code) return true;
        }
        return false;
    }

    static void notifyCallback(NimBLERemoteCharacteristic* chr, uint8_t* data, size_t len, bool isNotify) {
        if (!instance_ || len < 8) return;
        // 8バイト標準レポート [mod, res, k0..k5] または 9バイト (ReportID先頭) に対応
        const uint8_t* rep = data;
        if (len >= 9 && data[0] != 0 && data[2] == 0) {
            rep = data + 1;
        }

        uint8_t mod = rep[0];
        const uint8_t* keys = rep + 2;
        bool shift = (mod & 0x22) != 0; // Left/Right Shift
        bool ctrl  = (mod & 0x11) != 0; // Left/Right Ctrl

        for (int i = 0; i < 6; ++i) {
            uint8_t kc = keys[i];
            if (kc == 0 || kc == 1) continue;
            if (isKeyInArray(kc, instance_->prevKeys_)) continue; // 押しっぱなしは無視

            UnifiedInput ev;
            if (ctrl) {
                if (kc == 0x16)      ev.star = true;    // Ctrl + S
                else if (kc == 0x2A) ev.pass = true;    // Ctrl + Backspace
                else if (kc == 0x10) ev.mute = true;    // Ctrl + M
                else if (kc == 0x2E) ev.volUp = true;   // Ctrl + =
                else if (kc == 0x2D) ev.volDown = true; // Ctrl + -
            } else if (kc >= 0x04 && kc <= 0x1D) {
                ev.ch = static_cast<char>((shift ? 'A' : 'a') + (kc - 0x04));
            } else if (kc >= 0x1E && kc <= 0x26) {
                ev.ch = static_cast<char>('1' + (kc - 0x1E));
            } else if (kc == 0x27) {
                ev.ch = '0';
            } else if (kc == 0x28 || kc == 0x58) {
                ev.enter = true;
            } else if (kc == 0x29) {
                ev.esc = true;
            } else if (kc == 0x2A) {
                ev.del = true;
            } else if (kc == 0x2B) {
                ev.tab = true;
            } else if (kc == 0x2C) {
                ev.ch = ' ';
            } else if (kc == 0x2D) {
                ev.ch = '-';
            } else if (kc == 0x34) {
                ev.ch = '\'';
            } else if (kc == 0x4C) {
                ev.pass = true; // Delete key
            } else if (kc == 0x52) {
                ev.up = true;
            } else if (kc == 0x51) {
                ev.down = true;
            } else if (kc == 0x50) {
                ev.left = true;
            } else if (kc == 0x4F) {
                ev.right = true;
            } else if (kc == 0x3B) { // F2: 苦手登録
                ev.star = true;
            } else if (kc == 0x43) { // F10: ミュート
                ev.mute = true;
            } else if (kc == 0x44) { // F11: 音量ダウン
                ev.volDown = true;
            } else if (kc == 0x45) { // F12: 音量アップ
                ev.volUp = true;
            }

            instance_->pushInput(ev);
        }

        memcpy(instance_->prevKeys_, keys, 6);
    }
};

BtKeyboardManager* BtKeyboardManager::instance_ = nullptr;
