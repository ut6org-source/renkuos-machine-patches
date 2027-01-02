# 富士通 ARROWS Tab Q508/SE (FARQ18011)

SMBIOS: メーカー `FUJITSU` / 製品 `FARQ18011`
（syslog の `smbios_scan found vendor FUJITSU product FARQ18011` 行より）。
本機は Atom x7-Z8700 / 128GB の SKU。検証ビルドは RenkuOS
hrev60072+5490（2027-01-01 build）。

Cherry Trail 機であり、PortaBook (XMC10) 用に作った平台パッチが
そのまま効いた。パッチ本体は `portabook/` 側が正本で、ここには
本機固有の事実と適用結果だけを置く。

| 対象 | 適用 | 状態 |
|---|---|---|
| I2C バス | [portabook/pch-i2c-808622c1](../portabook/pch-i2c-808622c1/) を共有（808622C1–C7） | 検証済み（2027-01-02）。stock では ID が無くバス自体が立たず、以下の全ての前提になっていた |
| 内蔵オーディオ (RT5672) | [intel-lpe-rt5672-audio](intel-lpe-rt5672-audio/)（パッチは PortaBook と共有） | 検証済み（2027-01-02、テスト音を耳で確認） |
| ネイティブ表示 | [intel-extreme-cherryview-ids](intel-extreme-cherryview-ids/)（パッチは PortaBook と共有） | 検証済み（2027-01-02、intel_extreme_000200 がバインド） |
| 輝度調整 (PMIC) | [intel-extreme-pmic-backlight](intel-extreme-pmic-backlight/)（パッチは PortaBook 0003 を共有） | 検証済み（2027-01-02、キーボードの輝度キーで調整可能を本人が確認） |
| タッチパッド (USB PTP) | [usb-hid-touchpad-handler](usb-hid-touchpad-handler/)（機種固有ではなく汎用的な PTP 有効化） | 設置済み・再起動後の確認待ち（2027-01-02） |

キーボードについてはドライバの問題ではなく OS のキーマップ設定の
問題だったため、パッチは無い。
