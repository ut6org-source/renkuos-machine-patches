# PortaBook XMC10 内蔵オーディオ (Cherry Trail SST + RT5672)

## 概要
PortaBook (Atom x7-Z8700 / Cherry Trail) では内蔵オーディオが
全く認識されず音が出なかった。原因は2段:

1. intel_lpe は Bay Trail 前提で、Cherry Trail の SST
   (ACPI HID 808622A8) を探さず、DSP ファームウェアも
   Bay Trail 用 (sof-byt.ri) しか想定していなかった。
2. コーデック RT5672 のサポート自体が無かった
   (在来は RT5640 のみ)。

## 修正 (0001-intel_lpe-cherry-trail-rt5672-audio.patch)
対象: src/add-ons/kernel/drivers/audio/intel_lpe/
{intel_lpe.cpp, sof_dsp.cpp, sof_dsp.h}

- SST の HID を 808622A8 → 80860F28 の順に探索。電源投入は
  PLPE._ON 失敗時に _PS0 へフォールバック。
- CHT モードでは DSP ファームウェアに sof-cht.ri を使用。
  **sof-cht.ri は別途ビルドが必要**: SOF stable-v2.4
  (commit 190a0ab) を cherrytrail defconfig でビルドする。
  ツリー同梱の build/scripts/build_sof_baytrail_firmware と
  同じ手順で、xtensa-build-all.sh の対象を cht に変えるだけ
  (ツールチェーンは BYT と共通)。配置先は
  non-packaged/data/firmware/intel/sof/sof-cht.ri。
- DAI を機種で切替 (CHT は SSP2)。
- RT5672 probe / クロック (PLL1 で 19.2MHz → 24.576MHz) /
  再生経路 (IF1 DAC → DAC1 MIX → Stereo DAC MIX →
  ヘッドホン HPO および PDM1 クラスD スピーカー)。
  スピーカーアンプの有効化はコーデック GPIO1 出力
  (いわゆる Ext Spk Switch の実体)。
- CHT では 48 kHz のみを広告 (パイプラインと整合)。

詳細な設計根拠と検証エビデンスは作業記録参照。
録音経路 (ADC) とジャック検出は未実装。

## 検証状態 (2026-12-30)
実機検証済み: DSP が sof-cht.ri をブートし FW_READY 応答。
コーデック device id 0x6271 を確認、レジスタ読み戻し一致。
**本体スピーカーからテストトーンおよび YouTube 音声の再生を
本人が耳で確認**。ヘッドホン経路も給電・経路設定済み。

## 症状
Stage B スパイクで DSP (SOF) はブートし /dev/audio/hmulti/intel_lpe は
現れるが、コーデック (Realtek RT5672) の probe をスキップしていたため
音は出ない。パイプラインのレートも 96000 Hz で、ノードが広告する
48 kHz と食い違っていた。

## 修正
`上記統合パッチの後半部`
（Stage B 変更済みツリーに対する差分。対象:
src/add-ons/kernel/drivers/audio/intel_lpe/{intel_lpe.cpp, sof_dsp.cpp,
sof_dsp.h}）

- **DSP の DAI を機種で切替**: sof_dsp に daiIndex を追加。
  Cherry Trail (chtMode) では SSP2、それ以外は従来通り SSP0。
  Linux 事実: CHT は SSP2 → コーデック AIF1（SSP0 は Bay Trail-CR）。
- **RT5672 probe**: ACPI _PS0 で給電（在来の rt5640_power_on を流用）→
  I2C で VENDOR_ID2 (0xff) == 0x6271 を確認 → RESET と初期レジスタ列。
  Linux rt5670 の i2c_probe の「事実」（レジスタ番号・値・順序）のみ参照し、
  コードは在来の RT5640 実装パターンに沿って新規に書いた。
  probe 失敗でもドライバ初期化は失敗させない（DSP ノードを残す）。
- **クロック**: MCLK 19.2 MHz 入力、PLL1 で 24.576 MHz sysclk 生成。
  PLL_CTRL1 (0x81) = 0x0F03、PLL_CTRL2 (0x82) = 0x3000
  （rl6231 のプリセット表の事実値: K=3, N=30, M=3）。
  GLB_CLK (0x80) で SCLK = PLL1、PLL ソース = MCLK を選択。
  ADDA_CLK1 (0x73) に PD1 = ÷2（48 kHz 用）、GEN_CTRL3 (0xfc) bit11 で
  50FS モード（set_bclk_ratio 相当）。
- **I2S**: I2S1_SDP (0x70) = 0x8008（スレーブ、24bit、I2S フォーマット）。
  SSP 側はマスター。
- **再生経路**（UCM cht-bsw-rt5672 の事実から導出）:
  IF1 DAC → DAC1 MIX → Stereo DAC MIX → 分岐して
  (a) DAC L1/R1 PGA → HPOVOL MIX → HPO MIX → HP アンプ（ヘッドホン）、
  (b) PDM1 ミックス → クラスD → スピーカー。
  ミキサーのミュート解除と電源ビット（PWR_DIG1/2、PWR_ANLG1/2、
  PWR_VOL、CHARGE_PUMP）を DAPM 相当の順序で設定。
  ヘッドホンの電源投入は Linux の hp_power_event / hp_event 相当の
  depop シーケンスを含む。
- **スピーカーアンプ (Ext Spk Switch) の正体**: コーデックの **GPIO1**。
  Linux の rt5670_spk_event が、DMI クォーク対象外の機種では
  POST_PMU で GPIO_CTRL2 (0xc1) の GP1_OUT を HI にする。PortaBook は
  クォーク表に無いのでこの経路。speaker_on で GPIO1 を出力+HI、
  speaker_off で LO にする。
- **出力制御**: 再生中（無音でないバッファが流れている間）はヘッドホンと
  スピーカーの両方を給電（ジャック検出は未実装）。無音が約5秒続くと
  従来の idle 機構で両方とも電源を落とす。
- **レート整合**: CHT では 48 kHz のみ広告し、それ以外は
  set_global_format で B_BAD_VALUE を返す（96 kHz の食い違いを解消）。
- **録音側**: CHT では未実装（microphone_on/off は何もしない）。
  録音パイプライン自体は DSP 側で走るが、コーデック ADC 経路は
  プログラムしていない。

## 検証状態（2026-12-30 時点）
- ビルド成功、実機 non-packaged へ投入済み
  （最終バイナリ md5 fe5e0b2465e6064a37dc14fbc86f2571。
  Stage B バイナリは実機 ~/intel_lpe-stageb-20261230.bak に退避）。
- probe 成功: syslog「RT5672 codec, device id 0x6271」。
- セットアップ時のレジスタ dump で設定値を全て読み戻し確認
  （MX-70=8008, MX-80=4000, MX-81=0f03, MX-82=3000, MX-29=8080,
  MX-2A=1616, MX-31=af00, MX-45=a00a, MX-61=9800, MX-FC=0900 等）。
- トーンテスト（BSoundPlayer で 440 Hz / 48 kHz / 16bit ステレオを
  25 秒・30 秒再生）: 再生中は出力が給電され、レジスタ読み戻しで
  MX-63=e8fd（HP アンプ電源）、MX-66=0c00（HP ボリューム PGA 電源）、
  MX-C1=0006（GPIO1 = 出力+HI = スピーカーアンプ ON）を確認。
  DSP の position メッセージは継続し、underrun/エラーなし。
  無音後は idle で自動的に電源断。
- 回帰: キーボード (/dev/input/keyboard/i2c)、ポインタ
  (/dev/input/mouse/i2c)、内蔵 Wi-Fi (realtekwifi)、バッテリー
  (ACPI) 全て正常。
- **未確認: 実際に音が聞こえるかどうかは実機での耳確認待ち。**
  リモートで検証できる範囲（コーデック生存・経路設定・再生の健全性）
  は全て green。

## 既知の癖・未解決
- MX-73 (ADDA_CLK1) の bit15 (BCLK_MS1) が読み戻すと 0 になる
  （書いた値は 0x9000 系、読み戻し 0x1770。PD1 フィールドは正しく
  入っている）。Linux も同じ update_bits 書き込みを行うため、
  このシリコンの実効状態は Linux と同一のはず。音が出ない/化ける
  場合の第一容疑者として記録する。
- コーデックの _PS0 評価が「General system error」を返すが、直後に
  I2C 応答する（DSP 側 PLPE._ON と同種の癖）。動作に影響なし。
- ユーザーランドからの I2C ioctl (I2CEXEC) はこの機種では全て失敗する
  （codec_probe / regdump とも）。レジスタ確認はドライバ側 dump が
  唯一の経路。
