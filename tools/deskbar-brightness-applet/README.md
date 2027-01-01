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
  （初版 md5 `0359d45028c41de1747b19cb4b5b7661`）。
- 2027-01-01: **VersaPro 実機で動作確認済み**。Deskbar に登録され、
  アイコンのクリックでスライダのポップアップが表示され機能することを
  ユーザーが目視確認（「機能した」）。GetBrightness も正常
  （当時の現在値 約 0.059 を表示）。
- トレース除去後の最終ビルド: md5 `588ad8d9f9f39e68eeac6ddae72e05d4`、
  VersaPro に投入・再登録済み。
- PortaBook へのインストール確認は次回起動時。なお Set 経路は実機の
  `bright_set` ツールで実証済みの `BScreen` 呼び出しと同一です。

## 既知のバグと修正（2027-01-01、VersaPro で診断）

初版は VersaPro に入れると「アイコンをクリックしても何も反応しない」
状態でした。切り分けの結果、ポップアップウィンドウは生成されており
（Deskbar のウィンドウ一覧に正しいフレーム・Hidden=FALSE で実在）、
クリックも GetBrightness 呼び出しまで届いていました。表示されなかった
原因はウィンドウの feel です:

- `B_FLOATING_APP_WINDOW_FEEL` のウィンドウは、所有アプリがアクティブ
  な間しか画面に合成されません。Deskbar はトレイクリックでは通常の
  アプリのようにアクティブにならないため、ウィンドウは存在しても
  永遠に表示されませんでした。
- 修正: feel を `B_FLOATING_ALL_WINDOW_FEEL` に変更（Deskbar 自身の
  トレイポップアップ CalendarMenuWindow が使うのと同じパターン）。
- 副次修正: 非アクティブ化で即終了する処理に、開いたクリック自体が
  生む初回の spurious な非アクティブ化を1回だけ無視する抑制を追加
  （CalendarMenuWindow の fSuppressFirstClose 相当）。
- VersaPro (HD 515) では GetBrightness は B_OK（プローブで実測、
  当時の現在値 0.0587）— 輝度未対応が原因ではありませんでした。

修正版は VersaPro に投入・再登録済み。2027-01-01、ユーザーが
クリックでポップアップが表示され機能することを目視確認
（syslog トレースでも `popup shown at (1727, 1015), supported=1,
value=0.059` を確認）。確認用に入れていた一時的な syslog トレース
（TEMP-TRACE）は同日中に全て除去し、クリーンなビルドを再投入済み。
- ソース: `src/BrightnessApplet.cpp`（ランチャ）、
  `src/BrightnessView.cpp/.h`（レプリカント本体＋ポップアップ）、
  `src/BrightnessApplet.rdef`、`Jamfile`。
