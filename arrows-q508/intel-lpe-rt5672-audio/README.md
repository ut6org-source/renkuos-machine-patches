# ARROWS Tab Q508/SE: 内蔵オーディオ (intel_lpe / RT5672)

パッチ本体は [portabook/intel-lpe-rt5672-audio](../../portabook/intel-lpe-rt5672-audio/)
をそのまま共有する。本機でビルドした intel_lpe は PortaBook の
最終バイナリとバイト単位で同一 (md5 `fe5e0b24…`) だった。
SOF ファームウェアも同じ sof-cht.ri (md5 `e37878db…`)。

## 本機の事実 (ACPI 実測、2027-01-02)

- コーデック: `\_SB_.PCI0.I2C2.RTEK` (10EC5672)、_STA=15 で実在。
  同バスの他コーデック候補 (10EC5670 / 10EC5645 / 10EC5640 /
  TI3100) は全て _STA=0 で不在。バインドの曖昧さは無い
- I2C アドレス 0x1C、_DSD は無し → SSP2 / PLL1 19.2→24.576MHz /
  スピーカーアンプ=コーデック GPIO1 という平台標準値がそのまま一致
- DSP: `\_SB_.PCI0.LPEA` (808622A8)。PCI デバイスとしては現れず
  ACPI のみの露出（ドライバの get_device("808622A8") で処理）
- 相違点: コーデックに _PS0 が無く電源は _PR0 のみ。ドライバの
  _PS0 評価は失敗するが実害は無く、コーデックは応答した

## 当初不能だった理由

1. stock の pch_i2c に 808622C1 が無く、I2C バス自体が立たない
2. stock の intel_lpe は 10EC5640 + sof-byt.ri (Bay Trail) のみ対応
3. その 10EC5640 は本機では _STA=0 で不在

## 検証 (2027-01-02)

再起動後、`/dev/audio/hmulti/intel_lpe` が出現し、ログで DSP 起動→
コーデック応答→再生パイプライン→出力オンを確認。テスト音
(440Hz、および 880Hz 3連) を本人が耳で確認した。
