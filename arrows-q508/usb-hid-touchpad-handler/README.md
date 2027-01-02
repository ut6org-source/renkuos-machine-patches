# ARROWS Tab Q508/SE: USB PTP タッチパッドの有効化 (usb_hid)

Q508/SE のキーボードドックのタッチパッド (ELAN 04F3:307B
"ITE Device(8910)"、USB コンポジット) は Windows Precision Touchpad
(PTP) で、二本指の生データも Device Mode 切替の Feature も持っている。
しかし stock の usb_hid ではタッチパッドとして扱われず、電源投入時の
マウスモードのまま素のマウスとして動くため、二本指スクロールが
できず、タップもファーム固定で設定手段が無かった。

これは機種固有の quirk ではなく、**汎用的な PTP 有効化**である。
ツリーの hid_shared には完成済みの `TouchpadProtocolHandler` があり、
input_server 側にも二本指スクロール／タップの生成 (movement_maker) と
Input 環境設定のタッチパッドパネルが既にある。塞いでいたのは
usb_hid 側の2点だけ (i2c_hid 側 Jamfile のコメントが両方を明示している):

1. **ハンドラが組み込まれていない**
   `i2c_hid/Jamfile` だけが `-DHID_TOUCHPAD_PROTOCOL_HANDLER` を定義し
   `TouchpadProtocolHandler.cpp` をリンクする。usb_hid は
   ContactTracker だけで本体を外していたため、`ProtocolHandler::
   AddHandlers` のタッチパッド分岐が USB ではコンパイルされず、
   Touch Pad コレクションは TabletProtocolHandler (1点追従) に落ちた。
2. **SendReport が Feature を Feature として送れない**
   `usb_hid/HIDDevice::SendReport()` は SET_REPORT の wValue を
   `0x200 | ID` (Report Type=Output) に固定していた。PTP のモード
   切替 (Device Mode, Dig 0x52) は Feature (`0x300 | ID`) でないと
   デバイスが受理しない。

## 修正 (0001-usb-hid-enable-ptp-touchpad-handler.patch)

- `usb_hid/Jamfile`: `-DHID_TOUCHPAD_PROTOCOL_HANDLER` を定義し
  `TouchpadProtocolHandler.cpp` を KernelAddon に追加
  (i2c_hid の Jamfile と同じ形)
- `usb_hid/HIDDevice.cpp` `SendReport()`: wValue の Report Type を
  レポート実型から組み立てる (i2c_hid の SendReport と同じ対応表:
  Input=1 / Output=2 / Feature=3)。従来の Output レポート
  (キーボード LED 等) は `0x200 | ID` のままで挙動不変

有効化されれば、ハンドラが Device Mode=3 に切り替え →
`input/touchpad/usb/0` が生え → 既存の movement_maker と
`Touchpad_settings` で二本指スクロール／タップが効くようになる。
タップは PTP 規格上ホスト生成であり、デバイス側にタップ設定は
存在しない。副次効果として、マウスモードのファーム製タップは
止まり、OS 側のタップ挙動に置き換わる。

## 続編 (0002): モード切替の実効確認とスイッチ有効化

0001 で有効化はできた (syslog に "touchpad: report 4, ..."、
`input/touchpad/usb/0` 公開、input_server のタッチパッド分類も成立)
が、レポート4が1フレームも届かず、タッチパッド watcher の消費時間は
ゼロのままだった。切り分けの結果、ファーム側でモード切替が実効して
いない (仮説α) が確定したため、次を追加した
(0002-touchpad-switch-on-surface-and-button-and-verify-mode.patch):

- `hid_shared/TouchpadProtocolHandler::_SetDeviceMode`: 対象 Feature
  レポート (Device Mode / Surface Switch / Button Switch を含むもの)
  について、送信前に現在値を読み (変更しない項目を 0 で潰さない)、
  Device Mode と併せて **Surface Switch / Button Switch を 1 に
  設定**し、送信後に **GET_FEATURE で読み戻して実値を syslog に
  残す**。PTP ではスイッチが切れているとコンタクトもボタンも
  報告されない仕様で、i2c_hid のコンストラクタには同種の有効化が
  既にある (Goodix 27c6:01e0 の前例)。usb_hid には無かった
- `usb_hid/HIDDevice::ReceiveReport()` を新設 (GET_REPORT、
  レポート実型で wValue を組む)。i2c_hid には同名メソッドを
  既存の `_FetchFeatureReport()` のラッパとして追加し、共有コードが
  両バスでコンパイルできるようにした

再起動後の syslog で「device mode is 3, set to 3」「surface switch
is 1」「button switch is 1」が出ればファームの受理が確定する。
読み戻しが古い値のままなら、ファームが Feature を黙殺している
ことがログだけで分かる。

## 続編 (0003): ITE ファームの Feature フレーミング

0002 の読み戻しは当初「report 3 / 5 could not be read back」で
全滅し、モードも実効していないように見えた。転送レベルでログを
取ったところ (0003-usb-hid-feature-report-framing.patch):

- SET_REPORT は両レポートとも転送成功 (No error、実長一致)、
  データ内容も仕様通りだった
- GET_REPORT は両レポートとも **Device data overrun** で失敗。
  要求長より1バイト多く返そうとしていた
- 要求長を +1 すると GET が通り、生バイトは両レポートとも
  **[0x03, ペイロード…]**。先頭バイトはレポート ID ではなく
  レポート種別 (Feature=3) で、ID 5 のレポートでも 0x03
- その状態で読むと Device Mode は 0 のまま。SET 値 1 を送る
  診断でも GET の先頭バイトは 0x03 不変で、モードも 0 不変。
  **このファームは制御転送のデータ相を [種別バイト, ペイロード…]
  でフレーミングしており、SET 側も先頭バイトを読み飛ばす**ため、
  ペイロードだけ送る従来形式では値が1バイトずれて届かず、
  ファームは黙って旧値を保っていた、が確定した

修正 (usb_hid/HIDDevice.cpp のみ):

- `SendReport()`: Feature レポート (ID != 0) は先頭にレポート
  種別バイトを付け、ペイロードを後ろに送る (長さは ReportSize+1、
  64バイトに収まる範囲)
- `ReceiveReport()`: 要求長を +1 し、先頭バイト付きで返って
  きたら剥がしてから SetReport する
- 併せて Feature の SET/GET に転送レベルログ (wValue・長さ・
  成否・実長・先頭バイト) を残した

結果 (再起動後の syslog): SET id 3 が長さ3・データ
`03 03 00` で送られ、読み戻しが `03 03 00` となり
**「touchpad: device mode is 3, set to 3」「surface switch
is 1」「button switch is 1」** が出た。ファームの受理が初めて
ログで確定した。残る確認は、パッドに触れたときにレポート4が
流れタッチパッド watcher の時間が増えることと、二本指
スクロール／タップの実ジェスチャ (本人の手) のみ。

### 0003 の投入物 (2027-01-03)

- ビルド: cfy7 ツリーで `jam -q usb_hid i2c_hid` (i2c_hid も
  共有変更なしで通ることを確認。0003 は usb_hid のみ)
- バイナリ md5 `20a7c8f79549488c9f15e99db88b2d30` を
  non-packaged の同パスに rename で設置
- 旧ビルドは実機に世代別バックアップ: 0002 ビルド
  `~/usb_hid-handler-v2.bak`、転送ログ版 (43e9b65f…)
  `~/usb_hid-handler-v3.bak`、GET +1 版 (c1626ee1…)
  `~/usb_hid-handler-v4.bak`、モード診断版 (b5cde9c4…)
  `~/usb_hid-handler-v5.bak`
- 診断の過程で一時的に変えた kTouchpadDeviceMode は 3 に
  戻してあり、最終ツリーの TouchpadProtocolHandler.cpp は
  0002 の状態とバイト単位で同一

## 続編 (0004): ボタン番号をコレクション内の位置で振り直す

0003 でタッチパッド経路が生き、二本指スクロールは動作した
(ユーザー確認)。残った不具合は物理クリックの左右:
左クリックが右クリックになり、右クリックは中クリック相当の
挙動だった。2本指で押し込みながらスクロールしようとすると
右クリックメニューが出るのも同じ原因。

原因は記述子にある: このパッドの Touch Pad コレクションの
入力レポート4が持つボタンは **Button 2 / Button 3 のみ** で、
Button 1 は同じデバイスの Mouse コレクション側にある。
`TouchpadProtocolHandler::AddHandlers` は usage 番号をそのまま
ボタン番号に写していた (`fButtons[usageID - 1]`) ため、
Button 2 → 右ボタン、Button 3 → 中ボタンになっていた。

修正 (0004-touchpad-number-buttons-by-position.patch、
`hid_shared/TouchpadProtocolHandler.cpp` のみ):

- ボタン item を usage の昇順に集め、コレクション内の位置で
  0 始まりに振り直して `fButtons[]` に格納する。`fButtonCount`
  も実個数になる。同 usage の重複は後の item が勝つ (従来通り)
- Button 1 から始まる通常のパッドでは並びも個数も変わらない
  ため無影響

syslog の "touchpad: report 4, ..." 行に出るボタン数が、本機
では 3 → 2 に変わるのが機械確認できる印になる。

### 0004 の投入物 (2027-01-03)

- ビルド: cfy7 ツリーで `jam -q usb_hid i2c_hid` 成功
  (共有コードのため i2c_hid のリンクも確認)
- バイナリ md5 `c713a6eef445210e14711ab8a21f61d3` を
  non-packaged の同パスに rename で設置
- 旧ビルド (0003、md5 `20a7c8f79549488c9f15e99db88b2d30`) は
  実機の `~/usb_hid-handler-v6.bak` にバックアップ
- クリックの左右が正しいかは本人の手で確認

## 続編 (0005): 同時押しは最下位ボタンだけを届ける

0004 で左右は直ったが、2本指で押し込んでスクロールしようと
すると右クリックメニューが出る症状は残った (ユーザー報告:
メニューは「触れた瞬間」に出て、左クリックも同時にされて
いる気がする)。

入力経路を全読みし、保存済み設定 (finger_click=false、
software_button_areas=false) を復号して確認した結果、右
クリックを出し得る経路は物理ボタンの素通しだけだった
(TOUCHPAD-LOG §12)。機構はこうだ: 2本指でパッド全体を
押し込むとクリックバーの左右スイッチ (Button 2 / Button 3)
が**両方**入り、0004 の振り直しで LEFT|RIGHT (0x03) の
1イベントとして届く。右 bit でメニューが出て、左 bit で
左クリックも同時に発生する。ボタンが押されている間は
movement_maker がスクロールを拒否するため、押し込み
スクロールも成立しない。

修正 (0005-touchpad-keep-only-first-button-of-simultaneous-press.patch、
`hid_shared/TouchpadProtocolHandler.{cpp,h}`):

- `_ParseReport` でフレームのボタンマスクを組んだ直後、
  複数 bit が同時に立っていたら最下位 bit だけを残す
  (両押し = パッド全体の押し込み = 左クリック扱い)。
  右側だけの単独押しは高位 bit のみが立つので右クリックの
  まま壊れない。usb_hid / i2c_hid 共有のハンドラ側で直す
  ため両バスに効く
- 併せて、生マスクの変化時に `touchpad: raw buttons 0x…`
  をログに残す (抑制前の値)。1本指押し込みで 0x01、2本指
  押し込みで 0x03 が出れば両 bit 説の裏が取れる

### 0005 の投入物 (2027-01-03)

- ビルド: cfy7 ツリーで `jam -q usb_hid i2c_hid` 成功
- バイナリ md5 `b35b47ae5e7298b8103dd7bfeeaee674` を
  non-packaged の同パスに rename で設置
- 旧ビルド (0004、md5 `c713a6eef445210e14711ab8a21f61d3`) は
  実機の `~/usb_hid-handler-v7.bak` にバックアップ
- 再起動後の syslog で `device mode is 3, set to 3` /
  `surface switch is 1` / `button switch is 1` と
  `input/touchpad/usb/0` の公開を確認
- 2本指押し込みの挙動 (メニューが出ないこと) は本人の手で確認

## 投入物 (2027-01-02、実機 hrev60072+5490)

- ビルド: cfy7 ツリーで `jam -q usb_hid`
- バイナリ md5 `171ad314c0fc2fb335fdd0fb9546ee98` を
  `/boot/system/non-packaged/add-ons/kernel/drivers/bin/usb_hid`
  に rename で設置し、
  `/boot/system/non-packaged/add-ons/kernel/drivers/dev/input/usb_hid`
  から `../../bin/usb_hid` へシンボリックリンク
- stock (packaged) の usb_hid は無傷
  (md5 `d15636bf23d07ce9f17c348d3c38c5da`)。non-packaged 側に
  usb_hid は元々無かったので、戻す場合は non-packaged 側の2点を
  消すだけ

### 0002 の投入物 (2027-01-03)

- ビルド: cfy7 ツリーで `jam -q usb_hid i2c_hid` (i2c_hid も共有変更で
  コンパイルが通ることを確認)
- バイナリ md5 `5b2d9d34877668dce5b7dd51eaf41706` (132563 バイト) を
  non-packaged の同パスに rename で設置
- 旧ビルド (0001、md5 `171ad314c0fc2fb335fdd0fb9546ee98`) は実機の
  `~/usb_hid-handler-v1.bak` にバックアップ
- **再起動は未実施** (ユーザーの go-ahead 待ち)

## 検証 (再起動後に確認する事項)

- syslog に "touchpad: report 4, ..." の行が出る
  (ITE Device(8910) がモード切替を受理した証拠)
- 0002 以降は読み戻し行も出る: "touchpad: device mode is 3, set to 3"、
  "touchpad: surface switch is 1"、"touchpad: button switch is 1"
- パッドに触れたとき「USB Touchpad 1 watcher」の UTime/KTime が
  増えること (0001 では 0/52 で完全凍結していた)
- `/dev/input/touchpad/usb/0` が公開される
- 切替後、パッドの Mouse コレクション (レポート ID 1) が黙ること
  (黙らないと素のマウスと二重に動く)
- 二本指スクロール／タップの実ジェスチャと操作感は本人の手で確認
