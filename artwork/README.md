# 洛见瑶板端立绘

`luo-jianyao.png` 使用内置 ImageGen 生成，参考用户提供的角色档案第 12 页非 Q 版头像迭代 B。该图是本项目的设备立绘。用于复现视觉方向的生成规格如下。

> Create a new original standalone character sprite for an actual 240×320 pseudo-hologram desktop device. The reference is for the user's original character's visual identity only; redraw as a clean, mature 20-year-old university student, non-chibi, anime game-style bust. Single centered waist-up portrait (head, shoulders and upper torso), face centered and near frontal, alert mint green eyes with star highlights, small tear mole, plush blue-violet hair with cherry blossom tips, layered mid-length wolf cut with one cowlick, asymmetrical star clips, blue purple bow, pale lavender collegiate bomber over dark shirt, subtle retro camera strap. Soft mischievous closed smile, relaxed pose, hands out of frame. Transparent empty background. No text, no panels, no framing, no particles, no cat ears, no tail, no base, no crop at the head or sides. Clear high-contrast silhouette with lighter blue-violet rim accents on both sides for projection on black, no bloom outside silhouette. Punchy crisp colors, readable fine details at 200px. Portrait format, subject fills almost all height, tidy lower silhouette, loose margin at top.

固件已经附带 188 × 200 的 RGB565 图。换图后使用 Python 和 Pillow 执行 `python3 tools/encode_portrait.py` 重新生成。
