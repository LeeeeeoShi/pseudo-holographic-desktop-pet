# 本仓库网表与计算复核

在本目录的上一级运行：

```sh
python3 tools/verify_input_paths.py
python3 tools/verify_batteryless_startup.py
```

使用Python标准库，读取归档网表，结果写到checks/mainboard/reproduced-*.json。检查包括双输入/磁吸回流/USB桥供电网络、JP1和JP2数据对、限流计算、EN2阈值与背光复位默认状态、已标UNI-ROYAL料号的电阻数值。

它们仅核对网表及明确假设下的直流计算，不模拟启动瞬态，不证明实物无电池烧录、USB电源状态合规、器件全温保证或制造通过。仍须检查真实封装、布线、结构、固件及首板。

source-versions.json记录共享工作脚本来源指纹，本副本仅适配单个仓库的路径和输出位置。
