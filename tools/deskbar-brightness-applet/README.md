# BrightnessApplet — Deskbar 用輝度アプレット（補助ツール）

これはパッチではなく **ユーザーランドのアプリ** です。RenkuOS/Haiku の
Deskbar トレイに常駐する小さな太陽アイコンから、画面の輝度を変えられる
ようにします。

## 動作

- アイコンをクリックするとスライダ（0–100%）のポップアップが開き、
  ドラッグしたその場で `BScreen::SetBrightness()` を呼びます。
  開いた時点の現在値は `BScreen::GetBrightness()` で読み取って表示します。
- アイコン上のマウスホイールでも ±5% ずつ変更できます（下限 5% で
  クランプするので、真っ暗にはしません）。
- 右クリックメニューから Deskbar から削除できます。
- 輝度が未対応の表示系（`GetBrightness()` が `B_UNSUPPORTED`）では、
  スライダの代わりに「Brightness is not supported.」と正直に表示します。
- 輝度の保存・復元は自前では行いません（app_server 側の既存動作に任せます）。

PortaBook (XMC10) では、`portabook/intel-extreme-pmic-backlight/` の
PMIC 輝度パッチ（0003）が入っていれば、その経路にそのまま乗ります。

## インストール（実機）

```
/boot/system/non-packaged/apps/ に BrightnessApplet をコピー
BrightnessApplet            # Deskbar に登録（--deskbar でも同じ）
```

起動時に常駐させたい場合は、シンボリックリンクを
`~/config/settings/boot/launch/` に置いてください
（アプリはレプリカントを登録してすぐ終了します）。

## 削除

```
BrightnessApplet --remove
```

またはアイコンを右クリック →「Remove from Deskbar」。
その後バイナリを消せば完了です。

## ビルド

RenkuOS ツリーのアプリとしてビルドします（cfy7 の `~/renku-build`）。

- ツリー側のローカル配線（ツリーへのコミットはしていません）:
  - `src/apps/brightnessapplet/` に本フォルダの `Jamfile` と
    `src/` の中身を配置
  - `src/apps/Jamfile` に `HaikuSubInclude brightnessapplet ;` を1行追加
- ビルド: `jam -q BrightnessApplet`
  → `generated/objects/haiku/x86_64/release/apps/brightnessapplet/BrightnessApplet`

## 検証状態

- 2027-01-01: cfy7 で x86_64 バイナリのビルド成功
  （md5 `0359d45028c41de1747b19cb4b5b7661`）。
- 実機（PortaBook）は電源オフのため、Deskbar への表示確認と
  GetBrightness の読み戻し確認は未実施です。次回起動時に
  インストールして確認します。なお Set 経路は実機の `bright_set`
  ツールで実証済みの `BScreen` 呼び出しと同一です。
- ソース: `src/BrightnessApplet.cpp`（ランチャ）、
  `src/BrightnessView.cpp/.h`（レプリカント本体＋ポップアップ）、
  `src/BrightnessApplet.rdef`、`Jamfile`。
