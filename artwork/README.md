# 洛见瑶板端动画

默认素材 `luo-jianyao-pet-v2.png` 取自用户此前创建的同名 GPT Pet 原始精灵图集。图集采用 192 × 208 像素格子，原文件 SHA-256 为 `6bb55fd04426ea14f47d40ba573565bf01d3cc12487d07288f67f48bfe7245b8`。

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

## 早期半身图

`luo-jianyao.png` 使用内置 ImageGen 生成，参考用户提供的角色档案第 12 页非 Q 版头像迭代 B。该图作为早期设计留档。用于复现视觉方向的生成规格如下。

> Create a new original standalone character sprite for an actual 240×320 pseudo-hologram desktop device. The reference is for the user's original character's visual identity only; redraw as a clean, mature 20-year-old university student, non-chibi, anime game-style bust. Single centered waist-up portrait (head, shoulders and upper torso), face centered and near frontal, alert mint green eyes with star highlights, small tear mole, plush blue-violet hair with cherry blossom tips, layered mid-length wolf cut with one cowlick, asymmetrical star clips, blue purple bow, pale lavender collegiate bomber over dark shirt, subtle retro camera strap. Soft mischievous closed smile, relaxed pose, hands out of frame. Transparent empty background. No text, no panels, no framing, no particles, no cat ears, no tail, no base, no crop at the head or sides. Clear high-contrast silhouette with lighter blue-violet rim accents on both sides for projection on black, no bloom outside silhouette. Punchy crisp colors, readable fine details at 200px. Portrait format, subject fills almost all height, tidy lower silhouette, loose margin at top.
