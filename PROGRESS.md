# 伪全息桌宠 · 当前进度（2026-12-20）

本文件是仓库级进度快照；软件与硬件分线推进，**硬件仍不是可投产版本**。

## 1. 软件（K10 原型 + 云端）
- K10 原型：陪伴/学习/朗读三模式、按键录音、Wi-Fi 配网、设备密钥、Q 版逐帧动画、套餐额度与时长记忆。
- 云端：设备认证与配额、ASR/LLM/TTS 供应商适配、演示模式、订阅回调验签、失败返还；默认组合 SenseVoiceSmall / DeepSeek Flash / CosyVoice2（密钥由部署方配置）。
- 已复核：K10 正式版与演示版编译通过；云服务 6 项测试、固件音频主机检查通过；演示服务无需供应商密钥。
- 详细记录：[docs/progress.md](docs/progress.md)、[docs/k10.md](docs/k10.md)、[docs/commercial.md](docs/commercial.md)。
- 仍需真机：真实 HTTPS/供应商链路、屏幕棱镜成像、录音/播报延迟、支付与生产部署、大批量制造测试。

## 2. 硬件（R9 候选，禁止投产）
最新硬件提交在 `hardware/v9-cost-review/`，两份独立主板 + 桌宠/吧唧共用底座与拼板。**R9 是“已接通的工程候选”，不是打样放行版。**

| 项目 | 层数/厚度 | ERC | DRC错误 | 未连接 | 图板差异 | 缺courtyard警告 |
|---|---|---|---:|---:|---:|---:|
| 吧唧主板 | 4层 / 1.0 mm | 0/0 | 0 | 0 | 0 | 33 |
| 独立底座（沿用R7） | 4层 / 1.0 mm | 0/0 | 0 | 0 | 0 | 0 |
| 桌宠主板 | 4层 / 1.6 mm | 0/0 | 0 | 0 | 0 | 35 |
| 吧唧折断拼板 | 4层 / 1.0 mm | 不适用 | 0 | 0 | 焊盘网络差异0 | 53（含20工艺孔） |

来源：[hardware/v9-cost-review/PCB-STATUS.md](hardware/v9-cost-review/PCB-STATUS.md)、[README.md](hardware/v9-cost-review/README.md)、[COST.md](hardware/v9-cost-review/COST.md)。

### 硬件已做/关键变化
- R9：U21→CH343P；U25→SN74AXC4T774 电平隔离；U24→LM339LV 四路开漏（成本/供货替换）；桥供电改由 U12 输出经 U23 3.3V，便于无电池先枚举；USB/磁吸双输入保护、Q7 低侧返回保护保留。
- USB：入口 F.Cu 无信号过孔；正反插、DM/DP切换组合与参考铜抽样在R9文档中；USB 90Ω仅为条件试算（假定的介质/铜厚），未实测，不得视为阻抗签核。
- 历史迭代：`hardware/cost-rebuild-v5/`、`v6-routing-review/`、`v7-return-review/`、`v8-host-review/`；逐版保留，便于比较。
- 成本/采购：R9 BOM与费用、板厂/淘宝候选及缺价项在 `hardware/v9-cost-review/reports/`；**库存、实时价、替代料、保护参数仍需采购前复核**。

### 尚未关闭（不得投板）
- 缺courtyard警告（不等于碰撞已排除）；装配干涉、天线净空、屏幕供电/背光、主控启动电流、热与电池夹层高度未实测。
- 电源边界：无电池/USB-A/已枚举/CC高/仅磁吸/双输入并发等六类状态未全实测；无专用充电口识别，ACT#不能证明USB获批500mA。
- Q7返回路径压降/温升、磁吸共地/反接/倒灌、NTC开路/短路、充电保护、USB枚举/挂起/无电池烧录、蓝牙音频/显示/传感器并发。
- 拼板桥宽、邮票孔、板边净空与装配外框需板厂/实物复核。
- 无任何硬件样机测试或制造放行。

## 3. 审计与复核
- `AUDIT_REPORT.md`：Rev A 电源/PCB/K10固件/云端异常复核；复算材料在 `docs/audit/`（`check_power.py`、`observe-cloud.mjs`、`power-path.png`）。
- 吧唧Rev B审计在另一仓库 `intelligent-badge/docs/audit/`。
- 审计是对**旧版/分支版本**的复核，不等于R9已通过；R9剩余项以 `hardware/v9-cost-review/README.md`/`PCB-STATUS.md` 为准。

## 4. 建议下一阶段
1. 硬件：先补采购/样件（屏、电池、接口、磁吸、连接器）和真实板厂叠层/阻抗参数；按R9 README做限流上电与状态机矩阵；关闭天线/装配/courtyard与供电兼容。
2. 软件：真机K10联调，验证真实ASR/LLM/TTS、显示成像、录音/播放耗时、支付与生产部署。
3. 本仓库不包含任何生产放行/下单授权。
