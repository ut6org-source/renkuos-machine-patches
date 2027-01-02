# renkuos-machine-patches

RenkuOS を特定のマシンで正常に動かすための、機種固有パッチ集。

主に自分の再インストール用備忘録として公開している。他の人が使うのは
自由だが、無保証・サポートなし（as-is）。

アプリのインストール手順は扱わない。対象は「そのマシン自体が通常通り
動く」ために必要なドライバ等の修正だけ。

## 適用は2通り

どちらの方法でも、正本はソースパッチ（`*.patch`）。

### 方法A: インストール後に当てる

1. RenkuOS を普通にインストールする
2. パッチを当てたソースツリーで、対象モジュールだけをビルドする
   （例: `jam -q ps2`、`jam -q nvmm`）
3. 出来たバイナリを設置先の `non-packaged` 側に置く
   （各パッチの README に設置パスを記載）
4. 再起動して有効化

ビルド環境が無い場合の応急用として、パターン方式のバイナリパッチ
（固定オフセットではなく、バイト列パターン／シンボルで位置を特定する）
を併記しているものもある。各パッチの README を参照。

### 方法B: パッチ込み ISO をビルドする

1. RenkuOS のソースツリーに全パッチを当てる
2. 通常の手順でリリースビルドし、ISO を作る
3. その ISO からインストールすれば、最初から修正済みの状態になる

## 機種判別（SMBIOS ゲーティング）― 完了

BM10 の2本（ps2 / nvmm）は、初期化時に SMBIOS のメーカー名／製品名で
判定できた時だけ quirk を有効化し、他機種では従来動作のままにしてある。
そのためパッチ込み ISO（方法B）は全マシン共用で安全
（他機種ではパッチが「居るけど発動しない」）。
PortaBook の ACPI ID 追加は、該当コントローラが無いマシンでは
何も起きないので判別不要。

判定文字列は BM10 実機で確認した実物（2026-12-29、syslog の
`smbios_scan found vendor ... product ...` 行より）:

- メーカー名: `SHARP Corporation`
- 製品名: `PC-BM Series`（機種名ではなくシリーズ名である点に注意）

判定には Haiku 標準の `generic/smbios` モジュール
（`match_vendor_product()`）を使う。ACPI バスマネージャの Apple quirk
と同じ流儀。

## 収録パッチ

| マシン | パッチ | 状態 |
|---|---|---|
| Sharp PC-BM10 | [ps2-hotremoval](bm10/ps2-hotremoval/) ― タッチパッド hot-removal 誤判定の無効化 | 実機検証済み（2026-12-26） |
| Sharp PC-BM10 | [nvmm-vmx-guard](bm10/nvmm-vmx-guard/) ― nvmm 初期化を即失敗させ VMX 命令パニックを回避 | 実機検証済み（2026-12-27）。PortaBook でも同一事象を確認し同一バイナリへ対処済み（2026-12-30） |
| KING JIM PortaBook XMC10 | [pch-i2c-808622c1](portabook/pch-i2c-808622c1/) ― Cherry Trail I2C ACPI ID 追加 808622C1–C7（内蔵キーボード／バッテリー用） | 実機検証済み（2026-12-30、ソースビルド版に移行） |
| KING JIM PortaBook XMC10 | [i2c-hid-kingjim-fixup](portabook/i2c-hid-kingjim-fixup/) ― HID 記述子の Logical Maximum 誤りを fixup（¥／ろ キー） | 実機検証済み（2026-12-30） |
| KING JIM PortaBook XMC10 | [i2c-hid-pointer-repeat-fix](portabook/i2c-hid-pointer-repeat-fix/) ― ポインタの同一レポート繰り返しを抑制（カーソル暴走対策） | 実機検証済み（2026-12-30） |
| KING JIM PortaBook XMC10 | [rtwn-sdio-8723bs-ids](portabook/rtwn-sdio-8723bs-ids/) ― RTL8723BS の SDIO デバイス ID 追加（内蔵 Wi-Fi） | 実機検証済み（2026-12-30） |
| KING JIM PortaBook XMC10 | [intel-lpe-rt5672-audio](portabook/intel-lpe-rt5672-audio/) ― Cherry Trail SST の SOF ブート対応＋RT5672 コーデック（内蔵オーディオ） | 実機検証済み（2026-12-30、本体スピーカー再生を耳で確認） |
| KING JIM PortaBook XMC10 | [intel-extreme-cherryview-ids](portabook/intel-extreme-cherryview-ids/) ― intel_extreme / intel_gart の Cherryview ID 有効化（ネイティブ表示） | 実機検証済み（2026-12-30、1280×768 表示を目視確認。加速の実効は未監査） |
| `portabook/intel-extreme-pmic-backlight/` | Crystal Cove PMIC (INT33FD) 経由の輝度制御。ユーザー立会いで目視確認済み | 検証済み |
| `portabook/cherryview-gpio-gmmr/` | Cherry Trail GPIO の GMMR リージョンハンドラ（INT33FF）。\_PTS が完走し電源断が効くようになった | 検証済み |
| 富士通 ARROWS Tab Q508/SE (FARQ18011) | [intel-lpe-rt5672-audio](arrows-q508/intel-lpe-rt5672-audio/) ― PortaBook のパッチを共有し内蔵オーディオ (RT5672) を有効化。前提として pch-i2c-808622c1 も必要 | 実機検証済み（2027-01-02、テスト音を耳で確認） |
| 富士通 ARROWS Tab Q508/SE (FARQ18011) | [intel-extreme-cherryview-ids](arrows-q508/intel-extreme-cherryview-ids/) ― PortaBook のパッチを共有しネイティブ表示を有効化 | 実機検証済み（2027-01-02） |
| 富士通 ARROWS Tab Q508/SE (FARQ18011) | [intel-extreme-pmic-backlight](arrows-q508/intel-extreme-pmic-backlight/) ― PortaBook 0003 を共有。accelerant 側も含めて入れるのが要点 | 実機検証済み（2027-01-02、キーボードの輝度キーで確認） |

## 補助ツール

パッチではないが、関連する小さなアプリも置いておく。

| ツール | 内容 |
|---|---|
| [tools/deskbar-brightness-applet](tools/deskbar-brightness-applet/) ― BrightnessApplet | Deskbar トレイ常駐の輝度調整アプレット。クリックでスライダ、ホイールで段階変更。`BScreen` の輝度 API を使う汎用アプリで、機種固有パッチではない（PortaBook では PMIC 輝度パッチ 0003 の経路に乗る）。ビルド済み・実機表示確認はこれから |
| [tools/screensaver-inhibit-applet](tools/screensaver-inhibit-applet/) ― SaverInhibit | スクリーンセーバの起動を抑止する Deskbar アプレット。Haiku に抑止 API が無いため `ScreenSaver_settings` の timefade をインプレースで書き換える方式。時間指定の抑止（30分／1時間／カスタム、残り時間表示、今すぐ解除）、音声再生中の自動抑止トグル、v1.1 で自動解除時の遅延（即時／30秒／1分／3分／5分／カスタム）を追加（抑止中に溜まった無操作時間で解除直後にセーバが即発動する問題への対策）。VersaPro 実機で検証済み |
| [tools/brightness-screensaver](tools/brightness-screensaver/) ― BrightnessSaver | バックライトを落とすスクリーンセーバモジュール。Haiku のブランカは輝度に触らないため黒画面でもバックライトが点いたままになる穴を、`BScreen` だけで塞ぐ。v3: カウントダウン表示（キャプチャした画面の上に大きな数字）・輝度フェード（専用スレッドで8ms刻み、実測249段/2秒）・ブラウン管風オフエフェクト（なし／消える時だけ、速度調整可、実測約22–28fps）、解除時は即時復元。CRT のつく側エフェクトは標準ブランカの制約で実装不可と実機検証で確定し、v3 で選択肢を削除。VersaPro 実機で読み戻し検証済み、目視確認はこれから |

## 動作確認ビルド

- RenkuOS nightly 2026-12-22 build（hrev60072+3596 系、R1/beta6+ ベース）

ビルドが変わっても追従できるよう、バイナリパッチは固定オフセットに
頼らない形にしてある。ソースパッチが当たらなくなった場合は、周辺
コードの変更に合わせて文脈を付け直すこと。

## ライセンス

パッチ自体は RenkuOS / Haiku のライセンス（MIT）に従う。
各パッチは既存ドライバへの差分であり、他実装のコードの流用はしていない
（他OSのドライバはレジスタ値や初期化手順などの事実情報の参照のみ）。
