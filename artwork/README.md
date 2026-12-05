# 洛见瑶板端动画

默认素材 `luo-jianyao-pet-v2.png` 为项目采用的同名 Q 版动画图集。图集采用 192 × 208 像素格子，原文件 SHA-256 为 `6bb55fd04426ea14f47d40ba573565bf01d3cc12487d07288f67f48bfe7245b8`。

K10 使用其中 41 帧，绘制区域为 144 × 192，保留每个动作原来的脚底位置、跳跃高度和身体位移。

| 板端动作 | 源动作 |
| --- | --- |
| 待机眨眼 | idle |
| 开机挥手 | waving |
| 跳跃 | jumping |
| 失败低头 | failed |
| 歪头聆听 | waiting |
| 思考 | review |
| 播报回应动作 | running |

更新图集后，用 Python 3.10 以上与 Pillow 执行 `python3 tools/encode_pet.py --preview /tmp/jianyao-preview.gif`，更新固件内嵌的 RGB565 数据和帧时间表。
