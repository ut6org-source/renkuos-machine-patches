# ARROWS Tab Q508/SE: PMIC バックライト有効化 (intel_extreme)

Q508/SE のパネルも PortaBook と同じ **Crystal Cove PMIC
(INT33FD、\_SB_.PCI0.I2C7.PMIC、スレーブ 0x6E)** 駆動で、
レジスタ実測も同一 (0x4B=0xDC / 0x4E=レベル / 0x51=有効)。
パッチ自体は `portabook/intel-extreme-pmic-backlight/0003` を
そのまま共有する（コード変更なし）。

## 症状と原因

- 症状: Screen 設定に輝度調整が出ない。BScreen GetBrightness が
  B_UNSUPPORTED を返す。
- 原因: 本機への投入時、0003 の**カーネルドライバ側だけ**が入り、
  accelerant 側が入っていなかった。純正 (+5490) accelerant は
  INTEL_GET/SET_BRIGHTNESS_PMIC ioctl を発行しないため、
  カーネル側の PMIC プローブは一度も実行されず、
  フォールバックの GPU PWM も period=0 で B_UNSUPPORTED に落ちた。
- 特定方法: プローブの全失敗点に dprintf を入れた診断ビルド
  （本線とは分離、作業フォルダ renkuos-arrows-q508/diagnostics/ に保管）
  を入れても PMICDIAG が一行も出なかったことで、
  「ioctl 自体が来ていない」と確定した。

## 修正（投入物）

ツリーでビルドした accelerant を non-packaged に追加するだけ:

- `/boot/system/non-packaged/add-ons/accelerants/intel_extreme.accelerant`
  md5 `f17e0ba0223a4166ed848db2e131f5b7`
- カーネルドライバは従来のまま（変更なし）:
  `non-packaged/.../drivers/bin/intel_extreme`
  md5 `f796cd3046b85dbffc586c773242d75d`
- 純正 accelerant (md5 `4f51b5736936f6ea2a0ff02f63720672`) は無傷。

## 検証 (2027-01-02)

- syslog: `PMIC backlight: INT33FD at I2C 0x6e, level 80, enable 0x01`
  （プローブ成功、カーネル側のノード探索は本機でも正常だった）
- BSet get → B_OK。起動時に app_server が既定値 1.0 を復元セット
  するため、レジスタ実測は 80 → 255 に変わっている（raw 読みで確認）。
- その後、キーボードの輝度キーで調整できることを本人が確認した
  （2027-01-02）。輝度は app_server が保存・復元する仕様で、
  再起動しても最大に戻らないのは正常な挙動。

## ロールバック

non-packaged の accelerant を消して再起動すれば投入前に戻る。
