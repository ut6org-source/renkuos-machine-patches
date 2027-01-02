# ARROWS Tab Q508/SE: ネイティブ表示 (intel_extreme)

パッチ本体は [portabook/intel-extreme-cherryview-ids](../../portabook/intel-extreme-cherryview-ids/)
をそのまま共有する（intel_extreme と agp_gart の Cherryview ID
有効化）。GPU は PortaBook と同じ 8086:22b0。

- 当初: `/dev/graphics` は `framebuffer` のみ（汎用フレームバッファ）
- 投入物: ツリービルドの intel_extreme (md5 `f796cd30…`) と
  agp_gart `intel` (md5 `5804d4ad…`) を non-packaged へ。
  accelerant は当初 stock のまま（輝度側の件は
  [intel-extreme-pmic-backlight](../intel-extreme-pmic-backlight/) を参照）
- VBT は本機自身のものをドライバが読む（注入なし）

## 検証 (2027-01-02)

再起動後 `/dev/graphics` に `intel_extreme_000200` が出現し、
モード設定の完了をログで確認した。
