import { readFile } from "node:fs/promises";
import { systemMessages } from "./persona.mjs";

export const demo = process.env.DEMO_MODE === "1";
const model = process.env.TTS_MODEL || "FunAudioLLM/CosyVoice2-0.5B";
const voice = process.env.TTS_VOICE || model + ":anna";
const demoReplies = {
  companion: "嗨，我是洛见瑶。是呀，今天也有好多事情值得好奇。你想聊点什么？",
  study: "我们先定个小目标吧。你能先说说，哪一步最让你卡住吗？",
  read: "不必完美，但要一直保持对世界的好奇。",
};
export const demoText = demoReplies.read;

async function api(url, key, init, signal) {
  if (!key) throw new Error("Provider key is missing");
  const response = await fetch(url, {
    ...init,
    signal: AbortSignal.any([signal, AbortSignal.timeout(22000)]),
    headers: { ...init.headers, Authorization: "Bearer " + key },
  });
  if (!response.ok) {
    await response.body?.cancel();
    throw new Error("Provider " + new URL(url).hostname + " returned " + response.status);
  }
  return response;
}

export async function transcribe(wav, signal) {
  if (demo) return "你好，洛见瑶。";
  const body = new FormData();
  body.set("model", process.env.ASR_MODEL || "FunAudioLLM/SenseVoiceSmall");
  body.set("file", new Blob([wav], { type: "audio/wav" }), "utterance.wav");
  const res = await api("https://api.siliconflow.cn/v1/audio/transcriptions",
    process.env.SILICONFLOW_API_KEY, { method: "POST", body }, signal);
  const result = await res.json();
  if (typeof result.text !== "string") throw new Error("Invalid ASR response");
  return result.text.trim();
}

export async function chat(mode, text, history, notes, signal) {
  if (demo) return { reply: demoReplies[mode], mood: "bright" };
  const res = await api("https://api.deepseek.com/chat/completions", process.env.DEEPSEEK_API_KEY, {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({
      model: process.env.DEEPSEEK_MODEL || "deepseek-flash",
      thinking: { type: "disabled" },
      messages: [...systemMessages(mode, notes), ...history, { role: "user", content: text }],
      response_format: { type: "json_object" },
      max_tokens: 320,
    }),
  }, signal);
  const data = await res.json();
  const answer = JSON.parse(data.choices?.[0]?.message?.content || "{}");
  const reply = typeof answer.reply === "string" ? Array.from(answer.reply.trim()).slice(0, 260).join("") : "";
  if (!reply) throw new Error("Empty model reply");
  const mood = ["calm", "curious", "bright", "warm"].includes(answer.mood) ? answer.mood : "calm";
  return { reply, mood };
}

export async function speech(text, mode, signal) {
  if (demo) {
    const item = text === demoReplies[mode] ? mode : "read";
    return readFile(new URL("./demo/" + item + ".wav", import.meta.url));
  }
  const res = await api("https://api.siliconflow.cn/v1/audio/speech", process.env.SILICONFLOW_API_KEY, {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({
      model, voice, input: text, response_format: "pcm", sample_rate: 16000, stream: false, speed: 1,
    }),
  }, signal);
  const reader = res.body.getReader();
  const chunks = [];
  let size = 0;
  try {
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      size += value.length;
      if (size > 1_920_000) throw new Error("Speech exceeds 60 seconds");
      chunks.push(value);
    }
  } finally {
    await reader.cancel().catch(() => {});
  }
  if (!size || size % 2) throw new Error("Invalid PCM response");
  return wavFromPcm(Buffer.concat(chunks, size));
}

export function wavFromPcm(pcm) {
  const header = Buffer.alloc(44);
  header.write("RIFF");
  header.writeUInt32LE(36 + pcm.length, 4);
  header.write("WAVEfmt ", 8);
  header.writeUInt32LE(16, 16);
  header.writeUInt16LE(1, 20);
  header.writeUInt16LE(1, 22);
  header.writeUInt32LE(16000, 24);
  header.writeUInt32LE(32000, 28);
  header.writeUInt16LE(2, 32);
  header.writeUInt16LE(16, 34);
  header.write("data", 36);
  header.writeUInt32LE(pcm.length, 40);
  return Buffer.concat([header, pcm]);
}
