# 洛见瑶 · 伪全息桌宠

项目以 DFRobot 行空板 K10 为硬件目标。K10 使用板载 ILI9341 屏幕、麦克风、扬声器和 A/B 按键。设备完成录音、显示、配网与播放。云端负责 ASR、对话、TTS、设备密钥与套餐权益。日常可接 USB 电源独立运行。

默认角色洛见瑶（LY-001）是 20 岁的在读大学生兼自由创作者，喜欢摄影、设计、数码、乐器和烘焙。具体学校、专业、年级和生日留白。角色提示词与状态在 [cloud/persona.mjs](cloud/persona.mjs)。

## 设备操作

| 操作 | 结果 |
| --- | --- |
| 按住 A 说话，松开 | 发送一轮语音，最多录制 12 秒 |
| 思考或播报时再按 A | 丢弃当前回复或停止播报 |
| 短按 B | 循环切换陪伴、学习、朗读 |
| 长按 B 约两秒 | 重启进入设备设置 |

陪伴模式可多轮延续话题。学习模式会询问学习目标、先给提示，再逐步解释或提问。朗读模式用云端 ASR 转写所说内容，直接交给 TTS 朗读。设备底部两行显示本轮转写和回复摘要，完整回复通过扬声器播报。

## 启动云端

使用 Node.js 24 或以上。依赖 Node 自带的 SQLite 和 HTTP 模块，无需安装 npm 依赖。

```sh
cd cloud
cp .env.example .env
chmod 600 .env
npm run admin -- issue pet-001
npm start
```

`issue` 输出单台设备的密钥。将它填入 K10 设置页。轮换密钥使用 `npm run admin -- rotate pet-001`。真实云端需要将 `DEEPSEEK_API_KEY` 和 `SILICONFLOW_API_KEY` 填入 `.env`，并通过 HTTPS 反向代理对外提供接口。默认固件信任 Let's Encrypt ISRG Root X1，需要选择由该根信任链签发的站点证书，或在编译前更换固件中的根证书。

本地演示可在 `.env` 设置 `DEMO_MODE=1`、`BIND=0.0.0.0`，并使用下方的 `k10_demo` 固件。演示只使用预录制的三段普通话和固定文本，用来检查基础设备链路。配置地址形如 `http://192.168.1.10:8080`，电脑与 K10 需在同一局域网。日常部署请使用生产固件及 HTTPS。

## 编译与烧录

使用 PlatformIO Core 6。USB 线需要支持数据传输。如果已有环境提示缺少 esptool 的 Python 依赖，可用 `uv tool install platformio==6.1.19 --with esptool==4.9.0 --with intelhex==2.3.0` 建立隔离环境。

```sh
pio run -d firmware -e k10
pio run -d firmware -e k10 -t upload --upload-port /dev/cu.usbmodemXXXX
```

Windows 将串口改为实际的 `COMx`。局域网演示将两处 `k10` 改为 `k10_demo`。如果自动下载失败，可参考 DFRobot K10 资料进入下载模式。烧录会替换板上现有程序，先确保已有固件有备份。

首次开机用手机连接屏幕上显示的 `Jianyao-XXXXXX` 热点，输入屏幕上显示的一次性热点密码，在浏览器打开 `http://192.168.4.1`。填写 2.4 GHz Wi-Fi、云服务地址和设备密钥。该页可以调整 0°/180°、角色镜像、垂直偏移与音量。镜像取决于棱镜摆放，调节时以角色在棱镜中的方向为准。

## 套餐

采用硬件一次性销售加云服务订阅。三个档位的额度目前是内测配置，按设备的 UTC 自然月计算。一次成功的语音收发或朗读包含 ASR 和 TTS，并消耗一轮。

| 档位 | 每月轮数 | 权益 |
| --- | ---: | --- |
| 体验 | 30 | 陪伴、学习、朗读 |
| 陪伴 | 500 | 基础功能和更高额度 |
| Personal Agent | 1500 | 更长的近期上下文、用户明确要求保存的长期笔记 |

```sh
npm run admin -- plan pet-001 agent 30
npm run admin -- status pet-001
```

Agent 档可说「记住我的学习目标，我要练习英语口语」或「记住我的偏好，我喜欢先听例子」。说「清除长期记忆」清除显式保存的笔记。短期对话自动清理，设备用量不因清理而重置。价格和商户收款由业务确认，服务端已有接收验签后的套餐事件的接口。

- [云端 API 和订阅对接](docs/api.md)
- [硬件与真机验收](docs/k10.md)
- [洛见瑶立绘来源与生成规格](artwork/README.md)
