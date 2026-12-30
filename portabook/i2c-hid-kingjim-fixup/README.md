# PortaBook XMC10 内蔵キーボード HID 記述子 fixup（¥／ろ キー）

## 症状
内蔵キーボードで ¥（INTL3, usage 0x89）と ろ（INTL1, usage 0x87）が
打てない。USB の日本語キーボードでは打てるため、システム／キーマップ
側は正常。Linux でも同じ2キーが効かない現象が知られている。

## 原因
内蔵キーボード（I2C-HID, VID 0x8566 KINGJIM / PID 0x0101）の
レポート記述子（実機で採取、192バイト）のオフセット 54–55 にある
Logical Maximum 項目が 0x25, 0x6a と誤っており、キー配列の論理最大が
106 に制限される。usage 0x87／0x89 は上限を超えるため原理的に
報告できない。Linux では mongonta0716 氏の hid-kingjim ドライバが
同種の fixup で解決している（事実参照のみ、実装は自前）。

## 修正
`src/add-ons/kernel/drivers/input/i2c_hid/HIDDevice.cpp`：記述子の
取得直後、HIDParser に渡す前に、VID/PID とバイトパターン
（length>=56、[54]==0x25、[55]==0x65||0x6a）が全て一致した場合のみ
[55] を 0xDD に書き換える。

## 検証状態（2026-12-30）
ソースビルドして実機の non-packaged に投入済み。診断ブートで実機
記述子が既知パターンと一致することと fixup の発動をログで確認。
input デバイスの publish も確認済み。最終確認として、ユーザー実機で
¥ と _（ろ）が入力できることを確認済み。これで本 fixup は完了。

## 備考：ポインタ
同じ複合デバイスのポインタコレクション（Report ID 2）の記述子は
相対マウス（X/Y/Wheel 各8bit、論理範囲 −127..127）の正常な宣言で、
同種の誤りは無かった。張り付きの真因は別途特定済み（EC が最後の
サンプルを返し続けるための暴走）で、対処は
`portabook/i2c-hid-pointer-repeat-fix/` を参照。
