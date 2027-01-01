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
- 2027-01-01 夜: その後「外側クリックでポップアップが閉じない」問題が
  判明し、下記「続報」の通り修正。修正ビルド md5
  `44cb2764ce737fe2ca4fc13b5bb8abba`（59,266 bytes）を VersaPro に
  投入・再登録済み。デスクトップクリックで閉じることは確認されたが、
  **Deskbar 自体へのクリックでは閉じない**ことが分かり、下記「続報2」
  の通り追加修正した。
- 2027-01-02: Deskbar クリック対応ビルド md5
  `e2076bdf9399f40cd76f7659faff0346`（63,122 bytes）を VersaPro に
  投入・再登録済み。**最終確認はユーザーのクリック待ち**:
  開く → Deskbar の何もない所をクリック → 消える／デスクトップ
  クリックでも引き続き消える／アイコンで開閉トグル、が期待動作。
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
  → **この抑制自体が後のエンバグだった。下記「続報」参照。**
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

### 続報: 「外側クリックで閉じない」エンバグ（2027-01-01、VersaPro で確定）

表示修正版で、今度はポップアップが外側クリックで閉じなくなった。
TEMP-TRACE ビルドでユーザーのクリック実地（開く→デスクトップ×2→
アイコン）のイベント列を syslog で確定した:

```
_OpenPopup → popup created → Show()
WindowActivated(1) suppress=1 seenActivation=0   （開いて約5ms後）
   …約16.6秒（ユーザーのデスクトップクリック）…
WindowActivated(0) suppress=1 seenActivation=1 activationAwareWouldClose=1
deactivation EATEN by fSuppressFirstClose         （本物の閉じが食われた）
（以後 WindowActivated は二度と来ない）
```

確定した機構:

- **開いた直後の spurious な非アクティブ化は存在しない。** 最初の
  非アクティブ化が本物の外側クリックだった。無条件の「初回を1回
  無視」ガードはそれを食い、ウィンドウは既に非アクティブなので
  後続クリックでは新たな非アクティブ化イベントが発生せず、
  外側クリックでの閉じが恒常的に壊れた（アイコンのトグルのみ有効）。
- 副次の潜在バグ: ポップアップが自ら `B_QUIT_REQUESTED` を投げて
  終了すると、ビューの `fPopup` が解放済みメモリを指したままになる。

最終修正（md5 `44cb2764ce737fe2ca4fc13b5bb8abba`）:

- ガードを **アクティブ化連動** に変更: `WindowActivated(true)` を
  見た後の非アクティブ化でのみ閉じる。アクティブ化の変化は順序通り
  配送されるため、実アクティブ化後の非アクティブ化は常に本物であり、
  仮にアクティブ化前の非アクティブ化が来ても食わずに済む。
- 終了の所有権をビューに一元化: ポップアップは自己終了せず、
  所有ビューへ閉じ要求メッセージ（`kMsgPopupCloseRequest`）を送り、
  ビュー側の `_ClosePopup()` だけがポップアップを終了させる。
- TEMP-TRACE は全除去（ソース・バイナリとも grep/strings で確認済み）。
- VersaPro に再投入・再登録済み。再投入時の旧レプリカント削除で、
  閉じられず残っていたポップアップも消去された。
- リポジトリ反映はローカルコミットまで（push はユーザーの閉じ動作
  確認と承認の後）。

### 続報2: Deskbar をクリックしても閉じない（2027-01-02、ユーザー承認済みの追加修正）

続報の修正後、デスクトップクリックでは閉じるようになったが、
Deskbar 自体（トレイの余白など）をクリックしても閉じないことが
判明した。機構は単純で、ポップアップは Deskbar にホストされて
いるため、Deskbar 内のクリックでは「別アプリがアクティブに
なった」という非アクティブ化イベントが発生しない。Deskbar 純正の
ポップアップ（CalendarMenuWindow）も非アクティブ化頼みなので
このケースをカバーしておらず、ツリー内に手本はない。

修正: ポップアップ表示中だけ働く **マウス監視スレッド** を追加した。

- 約25ms 間隔で `GetMouse()` により全体のマウス位置・ボタンを
  ポーリングし、ポップアップの外側 かつ トレイアイコンの外側で
  ボタンが押されたら、所有ビューへ閉じ要求を送る（終了の所有権は
  引き続きビュー側に一元化）。
- 開いたクリックで即閉じしないよう、監視は「全ボタンが一度
  離された」時点で初めて有効化される。イベントを食う方式では
  ないので、続報のエンバグ（本物の閉じを食う）の再発はない。
- ポップアップ内で始まったプレス（スライダのドラッグ）は、
  ボタンを押したまま枠外に出ても閉じない。
- アイコン上のプレスは監視対象外とし、ビュー自身のトグルに任せる
  （監視とトグルが同じクリックを取り合わない）。
- 終了時は `Quit()` で監視スレッドを先に止める。監視側は
  `LockWithTimeout` で短時間しかロックを持たないため、
  ロック保持中の `wait_for_thread` でもデッドロックしない。

非アクティブ化での閉じ（別アプリをクリックした場合）は従来通り
併用する。VersaPro に投入・再登録済み、ユーザーの実地確認待ち。
リポジトリ反映は前回のローカルコミットに含めた（push はユーザーの
確認と承認の後）。
