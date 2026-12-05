# 云端 API

除健康检查和支付事件外，均要求 `Authorization: Bearer DEVICE_KEY`。设备密钥只从管理命令发放，数据库保存哈希。不要把云供应商密钥写进固件或配网页。

| 方法和路径 | 内容 |
| --- | --- |
| `GET /health` | 服务启动和演示模式状态 |
| `GET /v1/device` | 角色资料、套餐、当月额度、演示状态 |
| `POST /v1/turns?mode=companion` | 开始一轮语音交互 |
| `GET /v1/turns/{id}/audio` | 下载本轮回复音频，有效期五分钟 |
| `DELETE /v1/data` | 清除本机身份下的近期对话、长期笔记和短时音频缓存 |
| `POST /v1/billing/events` | 接收可信收款后台转发的套餐事件 |

`mode` 可取 `companion`、`study`、`read`。请求体是标准 44 字节头的 16 kHz、16 位、单声道 PCM WAV，时长 0.1–12 秒。也可以用 `application/json` 和 `{"text":"输入文本"}` 直接发送文字。回复含 `id`、`transcript`、`reply`、`mood`、`audio` 和 `usage`。正式模式向合成供应商请求 WAV，校验 16 kHz PCM，根据需要混成单声道，输出标准 WAV 给设备。板端边接收边播放已合成的 WAV。云端等整轮模型合成完成后再返回相应文本和音频地址。

演示模式返回固定文本和预录制语音。真实模式通过 [DeepSeek](https://api-docs.deepseek.com/)、[硅基流动 ASR](https://docs.siliconflow.cn/docs/api/audio-transcriptions-post) 和 [硅基流动 TTS](https://docs.siliconflow.cn/docs/api/audio-speech-post) 提供服务。默认普通话音色为 CosyVoice2 的 Anna，以环境变量切换。音色为服务商的预置音色。

账单系统在调用云服务前预扣一轮，云端识别、生成或合成失败时返还。板端停止等待或停止播放时，若云端已完成回复，本轮仍计入额度。云端每轮的模型调用共享 50 秒时间预算，设备界面会区分语音识别、对话模型和语音合成错误。近期文本作为多轮上下文保存，24 小时后自动清理。音频不写数据库。长期笔记需要 Agent 权益并由用户明确发起。


## 联调返回值

- `GET /health` 不需要设备密钥，返回 `status` 和 `demo`。健康检查表示后端已经启动，不会主动访问语音或模型供应商。
- `GET /v1/device` 返回 `persona` 和 `usage`，可同时确认设备密钥、当前档位及剩余轮数。
- 陪伴和学习模式会调用大模型。朗读模式把转写文本直接交给合成接口。POST 接收文本时跳过语音识别。

| HTTP 状态及错误 | 常见含义 |
| --- | --- |
| `401 invalid_device` | 设备密钥不匹配，或旧密钥已轮换 |
| `422 invalid_wav` / `no_speech` | 录音格式不符合接口要求，或没有识别出文字 |
| `429 quota_exceeded` / `busy` | 本月额度用完，或服务已有交互在处理中 |
| `502 asr_unavailable` / `chat_unavailable` / `tts_unavailable` | 相应供应商调用失败或结果不可用。查看后端日志定位具体环节 |
| `404 audio_missing` | 本轮音频已过期、已清除或不属于该设备 |

## 对接实际收款

面向用户的售价、购买、续期及售后流程见[商业化方案](commercial.md)。当前接口处理团队手动开通和外部套餐事件，商户支付与退款流程仍待实现。

管理命令可用于内测、赠送权益和退款后的人工补正。接入实际支付后，商户后台验证支付服务商回调，并转发标准化事件。仅在已确认收款、续费、退款或取消后发送。

```json
{"id":"evt_123","device":"pet-001","version":123,"plan":"agent","expiresAt":1796400000000}
```

- `id` 使用全局唯一事件 ID。配置 `BILLING_WEBHOOK_SECRET` 后启用接口。
- 每台设备的 `version` 必须严格递增，用于处理补发和乱序事件。旧事件及相同内容的重复事件返回 `applied:false`。
- `expiresAt` 是毫秒 UTC 时间戳。退款、立即取消可发 `plan:free`，此时忽略 `expiresAt`。到期后设备自动回落体验档。
- `X-Billing-Timestamp` 是 Unix 秒时间戳，允许五分钟时差。签名是对「时间戳 + 点 + 原始请求体」计算 HMAC-SHA256，十六进制填写 `X-Billing-Signature`。
- 每设备限一轮并发。SQLite 方式面向单实例，反向代理的请求体上限至少设置为 400 KiB，请求等待上限至少设置为 70 秒。
