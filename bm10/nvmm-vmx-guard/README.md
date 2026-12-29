# nvmm 初期化の無効化（Sharp PC-BM10）

## 症状
Wine（RustDesk 等）がデバイスを開くとカーネルパニック（KDL）。
PANIC は VMX 命令実行時の Invalid Opcode 例外。

## 原因
nvmm ドライバが自動ロードされ、VMX バックエンドの初期化で VMX 命令を
実行して例外になる。BIOS の VT-x は有効でも発生する（Core i5 M 520）。

## 修正
Haiku 側グルー `nvmm_haiku.cpp` の `init_hardware()` で SMBIOS 判定
（`SHARP Corporation` / `PC-BM Series`）を行い、該当機種ではドライバ
自体をロードしない（`0001-nvmm-disable-init.patch`）。
他機種では nvmm は通常通り動く。該当機種では nvmm による仮想化は
使えなくなるが、Wine / RustDesk は nvmm 無しで動く。

## 方法A: インストール後に当てる
- ビルド: パッチ済みツリーで `jam -q nvmm`
- 設置: **bin 側と dev 側の両方**を差し替えること。
  bin 側だけだと `drivers/dev/misc/nvmm` のシンボリックリンクが
  パッケージ側バイナリを直接指していて差し替えを迂回し、再発する
  （2026-12-26 に実際に踏んだ）。
- 原版バックアップ推奨（例: `/boot/home/nvmm-driver-original.bak`）
- 再起動後、Wine / RustDesk を起動してパニックしないことを確認。

### 応急: バイナリパッチ（シンボル方式）
- 対象: nvmm ドライババイナリ
- 位置: ELF シンボル表から対象 init 関数の入口を引き、その先頭6バイトを
  `b8 ff ff ff ff c3`（mov eax, -1; ret）に書き換える
- 確認済みビルドでの位置: ファイルオフセット 0xd860（参考値）
- 原版 SHA-256（確認済みビルド）:
  a1ee62ae20ee5ea75fd0bd893e4f2a7a214418d48f7dcae4fa43270890e8a31f

## 方法B: ISO ビルド
ソースツリーにパッチを当ててから通常ビルドするだけ（特別な手順なし）。
ISO から入れた場合は dev 側リンクも最初からパッチ済みバイナリを指すため、
方法Aの「両方差し替え」問題は起きない。

## 状態
実機検証済み（2026-12-27、RenkuOS 2026-12-22 build）。
RustDesk が起動・動作するところまで確認（画面上の ID 表示確認は未達）。
