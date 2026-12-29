# ps2 hot-removal 誤判定の無効化（Sharp PC-BM10）

## 症状
使用中にタッチパッドが突然死ぬ。syslog に `ps2: hot removal of ...`。

## 原因
BM10 の PS/2 コントローラはエラービットが常時ONになる癖があり、
ドライバが「エラービット＋データ 0xfd」を hot-removal（抜去）と解釈する。
通常のパケットに 0xfd が混ざるたびに誤判定してデバイスを切り離していた。

## 修正
`ps2_dev_init()` で SMBIOS 判定（`SHARP Corporation` / `PC-BM Series`）を
行い、該当機種の時だけ `ps2_dev_handle_int()` の hot-removal 判定を
スキップする（`0001-ps2-disable-hot-removal-check.patch`）。
他機種では従来動作のまま。

## 方法A: インストール後に当てる
- ビルド: パッチ済みツリーで `jam -q ps2`
- 設置: `/boot/system/non-packaged/add-ons/kernel/bus_managers/ps2`
- 原版バックアップ推奨（例: `/boot/home/ps2-busmanager-original.bak`）
- 再起動後に有効。syslog に removal が出ないこと、タッチパッドが
  継続動作することを確認。

### 応急: バイナリパッチ（パターン方式）
- 対象: ps2 バスマネージャ バイナリ
- パターン: `80 7b 39 00 74 ?? 41 80 fd fd` が1箇所だけ見つかること
- 変更: パターン中の `74`（je）を `eb`（jmp）に1バイト書き換え
- 確認済みビルドでの位置: ファイルオフセット 0x5adc（参考値）
- 原版 SHA-256（確認済みビルド）:
  c7944d5e6490da2ffe13584b49ae61bf761f7e629d9b9f442817e2e81df9c85d

## 方法B: ISO ビルド
ソースツリーにパッチを当ててから通常ビルドするだけ（特別な手順なし）。

## 状態
実機検証済み（2026-12-26、RenkuOS 2026-12-22 build）。
