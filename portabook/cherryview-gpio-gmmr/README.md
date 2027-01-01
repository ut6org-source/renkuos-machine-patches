# PortaBook: Cherry Trail GPIO GMMR ハンドラ（電源断の修正）

症状: シャットダウンが「切断しても安全です」画面で止まり、
電源が切れない。

原因（実機 syslog で確定）: \_PTS が Cherry Trail GPIO の
MMIO リージョン GMMR（UserDefinedRegion、ID はコミュニティ
毎に 0x91-0x94）を触るが、RenkuOS には GPIO コントローラ
INT33FF 用ドライバが無く、リージョンハンドラ不在で
\_PTS が AE_NOT_EXIST で abort → 電源断に進めなかった。

修正: 新規ドライバ cherryview_gpio。INT33FF に bind し、
_UID 1-4 について _CRS のレジスタブロックを map して
GMMR ハンドラを登録する（UID 5 は GMMR を持たないため対象外）。

検証: 2026-12-30 の BM10/PortaBook 作業とは別に 2027-01-01、
\_PTS(5) の acpi_call 評価が Status 0 で完走することを確認後、
実機シャットダウンで電源が完全に切れることをユーザー目視＋
ネットワーク側の不達で確認済み。
