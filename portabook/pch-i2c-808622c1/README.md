# Cherry Trail I2C ACPI ID 追加（KING JIM PortaBook XMC10）

## 症状
内蔵キーボードとポインタが両方とも無反応（デスクトップには到達する、
内蔵 eMMC は見える ― 2026-12-28 実機確認）。

## 原因
キーボードユニットは I2C-HID で、Cherry Trail の LPSS I2C コントローラの
ACPI ID は `808622C1`。`pch_i2c_acpi.cpp` の ID 表に `808662C1` と
Bay Trail の `80860F41` はあるが `808622C1` が無いため、コントローラが
掴まれず、配下の I2C-HID デバイスまで辿り着けない。

## 修正
ID 表に `808622C1` を追加する
（`0001-pch_i2c-add-cherry-trail-acpi-id.patch`、ソースパッチのみ）。
`i2c_hid` は `PNP0C50` を拾うので、コントローラさえ掴めれば繋がるはず。
次の未知数は GPIO 割り込み。

## 方法A: インストール後に当てる
- ビルド: パッチ済みツリーで対象モジュールをビルドし non-packaged へ
  （詳細は実機検証時に確定させる）
- 当面の実機作業は USB キーボード＋マウスで行う

## 方法B: ISO ビルド
ソースツリーにパッチを当ててから通常ビルド。

## 状態
**実機適用済み・部分的効果あり**（2026-12-29 夜〜12-30 朝）。
ソースビルドではなくバイナリ同長置換で適用：インストール済み
pch_i2c 内の ID 文字列 `808662C1`（出現1回）を `808622C1` に
1バイト置換し、non-packaged に配置（packaged 原本は無変更、
削除で復旧可）。詳細は ~/workspace/renkuos-portabook/OVERNIGHT-LOG.md。

効果（2026-12-30 実機確認）:
- 内蔵キーボード: 入力可（i2c_hid が keyboard/mouse を publish、
  GPIO 割り込みなしで 8ms ポーリング動作）
- ただし ¥ / _（INTL1/INTL3）が無反応。USB の日本語キーボードでは
  打てるためシステム/キーマップ側は正常で、内蔵 EC の HID
  レポート側の問題と切り分け済み。この現象は Linux 側でも発生する
  （ユーザーの XMC10Linux 実体験、2026-12-30）が、「癖」で片付ける
  のではなく、EC が実際に何を送っているかを記述子と実レポートで
  特定して対処するのが筋（ユーザー指摘）。調査継続中
- 内蔵ポインタ: 反応するがカーソルが画面上端に張り付く（Y 座標が
  化けている。同じく i2c_hid のレポート解釈側の疑い）
- バッテリー: acpi_battery ノードは publish されるが中身が取れない。
  808622C7 の追加（80865AAC と置換、2026-12-30 実施）でも BATC は
  改善せず。真因は syslog で確定：`No handler for Region [ECRG]
  [GenericSerialBus]` ― バッテリー／充電器の ACPI メソッド
  （BAT0._BIF、ADP1._PSR、BATC）は I2C 経由の GenericSerialBus
  オペレーション領域越しに燃料計を読む設計で、Haiku の ACPI
  バスマネージャに GenericSerialBus ハンドラ自体が無い。ID パッチの
  問題ではなく、ACPI 層へのハンドラ新規実装が必要（別課題）

その他の実機状況: 本体内蔵 Wi-Fi（RTL8723BS）は mmc_bus が SDIO
カードとして認識するがドライバが無くインターフェースにならない
（ただしツリーの realtekwifi/rtwn に RTL8723B の SDIO フロント
エンドとファームウェア定義あり、実現ルート調査中）。通信は
BUFFALO WLI-UC-GNM2（Ralink RT3070）USB ドングル経由。有線
（AX88179）は xHCI 転送エラーで通信不可（別件）。SSH 接続可
（192.168.11.20、鍵は ~/config/settings/ssh/authorized_keys）。
