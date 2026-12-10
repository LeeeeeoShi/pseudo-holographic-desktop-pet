# 伪全息桌宠 Rev B P2 独立主板

[KiCad 项目](desk-pet-s31-rev-b.kicad_pro) · [原理图](desk-pet-s31-rev-b.kicad_sch) · [PCB](desk-pet-s31-rev-b.kicad_pcb) · [出板前检查](PREFLIGHT.md) · [物料表](manufacturing/BOM.csv) · [贴片坐标](manufacturing/CPL-SMT.csv) · [Gerber 评审包](manufacturing/DeskPet_RevB_P2_Gerber_DFM.zip)

这是一份工程评审版。PCB、原理图、符号库与封装库在本目录可独立打开。生产文件供报价、DFM 和评审。本版完成充电保护改版和 USB 布线调整，首板及板厂验证条件见随附检查。

- ESP32-S31-WROOM-1-N16R16V 负责原生 USB、Wi-Fi 和经典蓝牙 A2DP Source。耳机直连硬件为标配，固件需要切换到 S31 并在目标耳机上测首配、音频、自动重连和媒体共存。[乐鑫 A2DP API](https://docs.espressif.com/projects/esp-idf/en/latest/esp32s31/api-reference/bluetooth/esp_a2dp.html)
- 机身 USB-C 与磁吸触点均支持 5 V 充电。两个 USB 数据焊桥出厂均开路。烧录前同时短接机内 JP2 和 JP2，按需在复位时拉低 IO61，完成后清除两处焊锡。J4 依次为 GND、TX、RX、BOOT、EN、3.17 V 参考。
- USB-C 与磁吸各自用 TPS259470ARPWR 实现过压关断、软启动和反接／回灌阻断。两板共用 33 种精确订货料号，合并去重共 45 种。重叠率按交集／并集计算，由 69.2% 提至 73.3%。
- J3 为受保护的 1S 4.20 V 电芯连接。1 BAT+，2 GND，3 NTC。采用 GH 键位插座及合适的 10 kΩ NTC 线束。
- J5 接 MSP2807 候选 SPI 屏。3.3 V 输入方式需按该屏模组图短接其自带 J1，当前供电约 3.17 V，须实物确认余量后锁供货版。SPH0655 PDM 底音孔预计使用 0.85 mm 金属化接地孔。MAX98357A 为 8 Ω BTL 输出，喇叭两端均不可接地。

打开本项目请保留本地 `BoardParts.pretty`、`BoardParts.kicad_sym`、`fp-lib-table`、`sym-lib-table`。采用 Espressif 和 KiCad 库几何的部分见 [封装授权](footprint-license.md)。
