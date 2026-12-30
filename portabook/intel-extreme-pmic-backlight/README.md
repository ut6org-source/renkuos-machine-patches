# PortaBook: Crystal Cove PMIC バックライト (intel_extreme)

XMC10 のパネル輝度は GPU 側 PWM ではなく **Crystal Cove PMIC
(INT33FD、I2C7 スレーブ 0x6E) の PWM** で駆動されている。
レジスタ事実は Linux の portabook_ext モジュールから得た
（コード流用なし）: 0x4E=レベル(0-255)、0x4B=分周、
0x51=有効化。有効化列は 0x4B=0xFF → 0x4E=レベル → 0x51=0x01。

カーネルドライバに INTEL_GET/SET_BRIGHTNESS_PMIC ioctl を追加し、
accelerant の Get/SetBrightness が DDC/CI の次に PMIC を試す。
PMIC プローブ（ACPI INT33FD/INT33F5 → _CRS → i2c ノード →
レジスタ応答）が通った場合のみ有効。

検証: 2026-12-30、ユーザー立会いの可視テストで輝度変化を
目視確認済み。Screen 設定のスライダから変更できる。

注意: 同じフォルダの 0002 (GPU BLC PWM 初期化) は本機では
物理的に効かない（診断で確定）。輝度は本パッチが正解。
