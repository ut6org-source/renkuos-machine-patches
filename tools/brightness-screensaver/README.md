# BrightnessSaver — バックライトを落とすスクリーンセーバ（補助ツール）

これはパッチではなく **スクリーンセーバモジュール** です。RenkuOS/Haiku
のスクリーンセーバとして選ぶと、セーバ動作中だけ画面の輝度を 0 にし、
解除時に元の輝度へ戻します。

## なぜ要るか

Haiku のブランカは画面を黒く描くだけで、**バックライトには一切触り
ません**。そのため、ブランク時にパネルを落とす経路が無いマシンでは、
黒い画面の裏でバックライトが点いたままになります（PortaBook /
VersaPro / BM10 の RenkuOS 機で同じ挙動を確認）。このモジュールは
その穴を `BScreen` の輝度 API だけで塞ぎます。

## 動作

- `StartSaver`（プレビュー以外）: `BScreen::GetBrightness()` で現在値
  を覚えてから、`SetBrightness(0)` します。
- `StopSaver`: 覚えておいた値を復元します。
- 描画は真っ黒を塗るだけです。
- 輝度が未対応の表示系（`GetBrightness()` が `B_UNSUPPORTED`）では
  何もせず、ただの黒いスクリーンセーバとして振る舞います。
- ScreenSaver 設定のプレビューでは輝度を触りません（副作用なし）。

機種依存のコードはありません。PortaBook では PMIC 輝度パッチ
（`portabook/intel-extreme-pmic-backlight/`）の経路に、VersaPro や
BM10 では標準の輝度経路に、そのまま乗ります。

注意: PortaBook の PMIC 経路は完全な真っ暗を避けるため最小値
1/255 にクランプされるので、そちらでは「0」は実質ほぼ消灯止まり
です。VersaPro では読み戻しで 0.0 そのものになることを確認済み
です（下記）。

## インストール（実機）

```
BrightnessSaver を
  /boot/system/non-packaged/add-ons/Screen Savers/
にコピーし、ScreenSaver 設定でモジュールとして選ぶ
```

（モジュール名＝ファイル名 `BrightnessSaver` です。）

削除は、別のモジュールを選んでからファイルを消すだけです。

## ビルド

RenkuOS ツリーのスクリーンセーバモジュールとしてビルドします
（cfy7 の `~/renku-build`）。ツリー同梱モジュール（Message や
DebugNow）と同じ `ScreenSaver` Jam ルールを使います。

- ツリー側のローカル配線（ツリーへのコミットはしていません）:
  - `src/add-ons/screen_savers/brightnesssaver/` に本フォルダの
    `Jamfile` と `src/` の中身を配置
  - `src/add-ons/screen_savers/Jamfile` に
    `SubInclude HAIKU_TOP src add-ons screen_savers brightnesssaver ;`
    を1行追加
- ビルド: `jam -q BrightnessSaver`
  → `generated/objects/haiku/x86_64/release/add-ons/screen_savers/brightnesssaver/BrightnessSaver`

## 検証状態

- 2027-01-02: cfy7 で x86_64 ビルド成功
  （md5 `af18acaf2b3ee5fc18a1fdb6f7ead0e5`）。
- 2027-01-02: **VersaPro 実機で読み戻しによる検証済み**。
  モジュールを non-packaged の `Screen Savers` に設置し、アクティブな
  セーバとして blank 時間 20 秒に設定して発動させたところ、
  プローブ（`tools/` の BrightnessProbe）の読み戻しが
  **1.0 →（発動中）0.0 →（解除後）1.0** と推移し、保存→0→復元の
  一巡を確認しました。解除は実入力による通常の解除経路です。
  テスト後は設定ファイルを元の値（モジュール Nebula、180 秒）に
  戻してあります。モジュール自体は実機にインストール済みです。
- ユーザーによる最終的な目視確認はこれからです。
- PortaBook / BM10 への投入確認は未実施（`BScreen` 経由なので
  そのまま効く見込み）。

## テスト用ツール（`tools/`、成果物ではありません）

- `BrightnessProbe`: 引数なしで現在の輝度を読み戻し表示、
  引数に値を渡すと設定して読み戻す。小さな検証用 CLI。
- `SaverSettings`: `~/config/settings/ScreenSaver_settings`
  （フラット化された BMessage）を公開 API だけで読み書きする
  CLI。`show` と `set <モジュール名> <blank秒>`。
  input_server のセーバフィルタはこのファイルを監視して自動で
  再読み込みします。`set` の前には設定ファイルのバックアップを
  取ってください。

ツリーでのビルド配線は `src/apps/brightnesssavertools/` に
2つまとめて置く形にしました（`jam -q BrightnessProbe SaverSettings`）。
