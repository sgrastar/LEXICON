# LEXICON — English Spell Trainer for M5Stack Cardputer

<p align="center">
  <img src="docs/images/hero.jpg" alt="LEXICON on M5Stack Cardputer" width="680" />
</p>

M5Stack Cardputer 単体で動作する、スペル入力型の英語単語帳（CEFR A1〜C2 全 8,494 語内蔵・例文穴埋め・忘却曲線 SRS・インクリメンタルサーチ対応）です。

## スクリーンショット

| 起動画面（スプラッシュ） | メインメニュー（レベル・習得率・問題数） |
| :---: | :---: |
| ![Splash Screen](docs/images/splash.jpg) | ![Main Menu](docs/images/screen_menu.jpg) |
| **スペル入力クイズ（例文穴埋め）** | **単語検索（インクリメンタルサーチ）** |
| ![Quiz Screen](docs/images/screen_quiz.jpg) | ![Incremental Search](docs/images/screen_search.jpg) |
| **単語詳細（CEFR・IELTS・英検目安）** | **ライセンス・出典表記** |
| ![Word Detail](docs/images/screen_detail.jpg) | ![License Screen](docs/images/license.jpg) |

## 主な機能
* **CEFR A1〜C2 全 12 段階・8,494 語内蔵**: `A1-1` 〜 `C2-2`（＋ `ALL`）すべてに日本語訳・穴埋め英文・和訳を収録。
* **文部科学省 CEFR 対照表準拠**: 各レベルおよび単語詳細画面に IELTS / 英検（5級〜1級超）の目安を表示。
* **5つの学習・辞書モード**:
  1. **未習得**: まだ正解していない単語から出題（習得率プログレスバー付き）
  2. **ランダム**: 選択レベルの全単語からランダム出題
  3. **苦手復習**: 間違えた・パスした単語を復習
  4. **苦手克服（忘却曲線 SRS）**: 登録した単語（最大 128 語）をステージ `Lv.0 → Lv.6` で反復練習
  5. **単語検索・苦手登録**: インクリメンタルサーチ → 詳細表示 → `Fn + s` で苦手登録／解除
  8. **設定（Bluetooth キーボード）**: BLE HID キーボードのスキャン・ペアリング・再接続（十字キーやショートカット対応）
  9. **ライセンス・出典**: 本体画面内で出典・ライセンス表記を閲覧可能
* **快適な操作性**:
  * **書き取り反復練習モード**: 回答結果画面（`CORRECT!` / `WRONG` / `SKIPPED`）で数字キー `1`〜`9` を押すと、指定回数ぶんゲージ付きの書き取り練習が可能（ラスト 1 回は見本を隠した最終テスト）
  * **Bluetooth キーボード（BLE / HOGP）対応**: REALFORCE R3 等の BLE 4.0/5.0 対応キーボードで高速タイピング＆十字キー操作が可能
  * 5% 刻み音量調整（0%〜100%・本体保存）＋ ワンタッチミュート
  * 1問ごとに学習進捗を本体 NVS へ自動保存（途中終了しても反映）
  * 電池アイコン付きバッテリー残量表示

## 操作方法
| 画面 | Cardputer 本体キー | Bluetooth キーボード（BLE HID） | 動作 |
| :--- | :--- | :--- | :--- |
| **起動画面** | 任意のキー / `BtnA` | 任意のキー | メインメニューへ進む |
| **メニュー** | `;` / `.`（↑ ↓） | 十字キー `↑` / `↓` | 項目移動（レベル行〜1〜5・8・9） |
| **メニュー** | `,` / `/`（← →） | 十字キー `←` / `→` | レベル切替 / 問題数切替（`5〜50 問`） |
| **メニュー** | `Enter` / `1`〜`5`, `8`, `9` | `Enter` / `1`〜`5`, `8`, `9` | 選択したモードを起動 |
| **クイズ中** | `a-z`, `Del`, `Enter` | `a-z`, `Backspace`, `Enter` | スペル入力・削除・回答確定 |
| **クイズ中** | `Tab` | `Tab` | ヒント（先頭から1文字ずつ開示） |
| **クイズ中** | `Fn + Del` | `Delete` / `Ctrl + Backspace` | パス（苦手リストへ登録） |
| **回答結果画面** | `1`〜`9` | `1`〜`9` | 指定回数ぶん書き取り練習（ラスト1回は見本なし） |
| **クイズ / 詳細 / 検索** | `Fn + s` | `Ctrl + s` / `F2` | 苦手克服（忘却曲線）リストへ登録／解除 |
| **いつでも** | 左上 `ESC`（`` ` ``） / `BtnA` | `ESC` | 前の画面 / メニューへ戻る |
| **いつでも** | `Fn + =` / `Fn + -` / `Fn + m` | `Ctrl + =` / `-` / `m`（または `F12` / `F11` / `F10`） | 音量 +5% / -5% / ミュート切替 |

> **Bluetooth キーボードに関する注意**: ESP32-S3 のハードウェア仕様上、**BLE（Bluetooth Low Energy / HOGP）対応キーボード**（Bluetooth 4.0 / 5.0 以降）のみ接続できます（Bluetooth Classic 専用機は非対応）。REALFORCE R3（R3HD21）で動作確認済みです。

## ビルド・書き込み（PlatformIO）
```bash
pio run
pio run -t upload
```
※書き込み時にシリアル応答が止まる場合は、Cardputer の **G0 ボタン（BtnA）を押したまま電源 OFF → ON** にしてダウンロードモードで書き込んでください。

## ライセンス・出典（Licenses & Credits）
本プロジェクトはコードと語彙データで別々のライセンスを適用しています。詳細は [LICENSE](LICENSE) をご覧ください。

* **アプリケーションコード** (`src/main.cpp`, `src/bt_keyboard.h`, `src/sound_fx.h`, `src/srs_store.h`): **MIT License**
* **語彙データ** (`src/vocab_data.h`): **CC BY-SA 4.0**（Creative Commons Attribution-ShareAlike 4.0 International）
  * **A1〜B2 語彙リスト**: *The CEFR-J Wordlist Version 1.5*. Compiled by Yukio Tono, Tokyo University of Foreign Studies (Tono Laboratory at TUFS). http://www.cefr-j.org/
  * **C1〜C2 語彙リスト**: *Octanove Vocabulary Profile C1/C2 Version 1.0*. Created by Octanove Labs, licensed under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). Retrieved via [openlanguageprofiles/olp-en-cefrj](https://github.com/openlanguageprofiles/olp-en-cefrj).
  * **資格対照目安**: 文部科学省「各資格・検定試験と CEFR との対照表（平成30年3月）」
* **使用ライブラリ**: `M5Cardputer`, `M5Unified`, `M5GFX` (MIT License, Copyright M5Stack), `NimBLE-Arduino` (Apache-2.0)
