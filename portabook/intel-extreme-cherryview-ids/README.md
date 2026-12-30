# PortaBook グラフィックス Stage 0 スパイク — CherryView ID 追加

## 症状
PortaBook (GPU 8086:22b0) で intel_extreme が bind せず、画面は
GOP フレームバッファのみ。/dev/graphics は framebuffer だけだった。

## 原因（2段）
1. intel_extreme の ID 表で CHV エントリ (0x22b1) が `#if 0` で
   無効化されており、実機の 0x22b0 はそもそも無かった。
2. ID を足して bind しても device_open が
   "could not map GART aperture! (No such file or directory)" で失敗。
   agp_gart の intel モジュール (intel_gart.cpp) の対応表でも
   CHV 行 {0x2280, 0x22b1} が `#if 0` で無効化されていたため、
   create_aperture が ENODEV を返していた。

## 修正 (0001-intel_extreme-intel_gart-add-cherryview-ids.patch)
- driver.cpp: CHV 4 ID (0x22b0/0x22b1 GT1、0x22b2 GT2、0x22b3 GT3)
  を INTEL_MODEL_CHVM で有効化（i915 は 22b0–22b3 を同一 CHV 扱い）。
- intel_gart.cpp: ブリッジ 0x2280 × 同 4 ID の行を有効化。
  実機のブリッジは 0x2280 (SoC Transaction Register)、表示は 0x22b0。

## 設置 (non-packaged、パッケージ側は無変更)
- ドライバ: /boot/system/non-packaged/add-ons/kernel/drivers/bin/intel_extreme
  + dev/graphics/intel_extreme へのシンボリックリンク
  (../../bin/intel_extreme)
- GART: /boot/system/non-packaged/add-ons/kernel/busses/agp_gart/intel
- accelerant は在来のパッケージ版をそのまま使用（ソース変更なし。
  自前ビルド品もソース同一）。

## 検証状態 (2026-12-30)
- bind 成功: "Intel gfx deviceID: 0x22b0"、"(0) Braswell GT1"、
  /dev/graphics に intel_extreme_000200 出現。
- GART aperture マップ成功: "Init Intel generation 8 GPU without
  PCH split."
- VBT パース成功: 'VBT signature "$VBT CHERRYVIEW", BDB version 195'。
- 引き継ぎ経路が動作: "vlv_configure_pipe_from_vbt: configuring
  Pipe A from VBT panel_timing 1280x768 (h_total 1664, v_total 798)"
  → intel_set_display_mode(1280x768) "Port configuration completed
  successfully!" → frame buffer config を app_server へ返却。
- 画面の見た目（正常表示か）はユーザーの目視確認待ち。
- DP AUX の IO Error が数回出る（DSI パネル機で DP ポートを探りに
  行った際のノイズとみられる。本命経路には影響なし）。
- 回帰: キーボード／マウス (i2c)、内蔵 Wi-Fi (realtekwifi)、
  オーディオ (intel_lpe)、バッテリー全て正常。

## ビルド時の注意 (cfy7)
- accelerant のビルドで HaikuPorts の zstd-1.5.7-1 / zstd_devel-1.5.7-1
  のダウンロードが CDN から消えていて 404 になった。
  zstd{,_devel}-1.5.6-2 を取得して期待ファイル名で配置し、
  devel の develop/ ツリーを generated/build_packages/zstd-1.5.7-1-x86_64/
  へ手動展開して回避（チェックサム検証は空文字で無効だった）。

## 検証状態（2026-12-30）
Stage 0 スパイクで実機確認済み：intel_extreme が 8086:22b0 に
bind し、VBT パース成功、GOP 点灯済みパネルを
vlv_configure_pipe_from_vbt で引き継いで 1280x768 表示。
画面にデスクトップが正常表示されることを本人が目視確認。
残件：モード変更時の PLL スタブ（TODO: CherryView）、
power の CHV 分岐、backlight、描画加速の実効監査。

## 追加: 輝度制御 (0002-intel_extreme-chv-backlight-pwm-init.patch)
GOP が BLC PWM レジスタを一切プログラムしておらず (全て 0)、
輝度フックが B_UNSUPPORTED を返していた。VBT の pwm_freq_hz
(10000 Hz) から period=120 を計算し、フル duty で初期化して
から有効化する。Screen 設定のスライダが使えるようになった。
レジスタ読み戻しで 0.5/0.25/1.0 の往復を確認済み。
再起動で輝度は 1.0 に戻る (永続性なし)。DPMS 復帰後の保持は未検証。

## 訂正（2026-12-30 夜、診断結果）
0002 の輝度制御は**本機パネルでは物理的に効かない**ことが
確定した。診断ダンプと VBT 実物解析で、候補となり得る
輝度源を全て消去した：表示 BLC PWM（GOP 未使用＋物理無反応）、
LPSS PWM（ACPI に存在しない）、AXP288 PMIC（該当機能なし）、
PP シーケンサ（未使用）、DSI DCS（VBT の MIPI シーケンスに
輝度コマンド 0x51/0x53/0x55 が存在しない）。
本機パネルは電源レールで固定輝度に点灯している可能性が高く、
調光入力が配線されていない。0002 はレジスタ的には正しいが
実効がないため、使う意味はない（害もない）。
残る唯一の可能性は DSI コマンド経路を新規実装してパネル IC に
DCS 輝度コマンドを送ることだが、パネルが応じるかは未検証。

## 追記（同日深夜）
輝度は Crystal Cove PMIC 経由で実現した。
`portabook/intel-extreme-pmic-backlight/` を参照。
