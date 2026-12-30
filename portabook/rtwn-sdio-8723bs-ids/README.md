# PortaBook XMC10 内蔵 Wi-Fi (RTL8723BS) が掴まれない問題

## 症状
内蔵 Wi-Fi が使えない。/dev/net には USB ドングル (ralinkwifi) しか
現れず、内蔵デバイス用のインターフェースが作られない。

## 証拠
- 実機では SDIO カードが `sdio: function 1 of 024c:0626`, class 07
  (WLAN) として列挙される。024c:0626 は RTL8723BS の正規の SDIO
  デバイス ID のひとつ（Linux の rtl8723bs の SDIO ID 表には
  0523, 0525, 0623, 0626, 0627, b723 が載る。事実参照のみ）。
- Haiku の realtekwifi (FreeBSD rtwn 移植) の SDIO probe
  (`dev/rtwn/sdio/rtwn_sdio_attach.c` の `rtwn_sdio_probe`) は
  vendor 0x024c / device **0xb723** / function 1 の組み合わせしか
  受理しないため、このカードはどのドライバにも claim されない。
- ファームウェア `rtw8723b_fw.bin` は実機の
  `/boot/system/data/firmware/realtekwifi/` に存在する。欠落ではない。

## 修正
`0001-rtwn_sdio-add-rtl8723bs-sdio-device-ids.patch`

- `rtwn_sdio_probe` の受理デバイスをテーブル化し、RTL8723BS の
  SDIO ID 全て（0x0523, 0x0525, 0x0623, 0x0626, 0x0627, 0xb723）を
  受理するようにした。チップは全て同一なので、attach 側は従来通り
  無条件に `r8723bs_attach` が呼ばれ、ファームウェア選択
  (rtw8723b_fw.bin) もそのまま同一に流れる。
- 0626 だけでなく表にある他の ID も同時に追加した（同じチップの
  カード違いを全部カバーする方が表として自然なため）。

## 検証状態（2026-12-30 時点）
ソースビルド成功（md5 cddc0e67…）、実機の non-packaged
（add-ons/kernel/drivers/bin/realtekwifi と dev/net/realtekwifi の
両方）へ投入済み。stock は実機 ~/realtekwifi-stock-20261230.bak に退避。
ただし投入後の再起動から実機が LAN に復帰しておらず（約12分間 SSH
不達、cfy7 neighbor でも FAILED）、/dev/net への出現・rtwn attach・
スキャンの確認は未完。実機の画面確認と LAN 復帰後に検証を持ち越す。
ロールバックは non-packaged の2ファイルを削除するだけ。

## 検証状態（2026-12-30）
実機で確認済み：/dev/net に realtekwifi が出現、AP に association
（state RUN）、DHCP 取得成功。SSH 自体が内蔵 Wi-Fi 経由で成立した。
syslog に `read32 at 0x20 failed` が1件出るが通信は成立しており
実用上の問題は未確認。これで PortaBook の最低限4点
（内蔵キーボード／ポインタ／バッテリー／内蔵 Wi-Fi）は全て達成。
