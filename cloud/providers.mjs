import { readFile } from "node:fs/promises";
import { systemMessage } from "./persona.mjs";

export const demo = process.env.DEMO_MODE === "1";
const model = process.env.TTS_MODEL || "FunAudioLLM/CosyVoice2-0.5B";
const voice = process.env.TTS_VOICE || model + ":anna";
const demoReplies = {
  companion: "你好，我是洛见瑶。今天想聊什么？",
  study: "你想学习什么？可以先说说卡在哪一步。",
  read: "这是一段语音朗读演示。",
};
export const demoText = demoReplies.read;

async function api(url, key, init, signal) {
  if (!key) throw new Error("Provider key is missing");
  const response = await fetch(url, {
    ...init,
    signal: AbortSignal.any([signal, AbortSignal.timeout(22000)]),
    redirect: "error",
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
      messages: [systemMessage(mode, notes), ...history, { role: "user", content: text }],
      response_format: { type: "json_object" },
      max_tokens: 420,
    }),
  }, signal);
  const data = await res.json();
  const choice = data.choices?.[0];
  if (choice?.finish_reason === "length") throw new Error("Truncated model reply");
  const rawContent = String(choice?.message?.content || "{}").trim();
  const fenced = rawContent.match(/^```(?:json)?\s*([\s\S]*?)\s*```$/i);
  const answer = JSON.parse(fenced ? fenced[1] : rawContent);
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
      model, voice, input: text, response_format: "wav", sample_rate: 16000, stream: false, speed: 1,
    }),
  }, signal);
  const mime = res.headers.get("content-type") || "";
  if (!res.body || (mime && !/^(audio\/|application\/octet-stream(?:;|$))/i.test(mime))) {
    await res.body?.cancel();
    throw new Error("Unexpected speech response type");
  }
  const reader = res.body.getReader();
  const chunks = [];
  let size = 0;
  try {
    for (;;) {
      const { value, done } = await reader.read();
      if (done) break;
      size += value.length;
      if (size > 3_850_000) throw new Error("Speech response exceeds size limit");
      chunks.push(value);
    }
  } finally {
    await reader.cancel().catch(() => {});
  }
  return normalizeSpeechWav(Buffer.concat(chunks, size));
}

// Accept PCM mono or stereo at 16 kHz and strip optional metadata chunks.
export function normalizeSpeechWav(data) {
  let sr = 0;
  let ch = 0;
  let bits = 0;
  const riff = data.length >= 8 ? data.readUInt32LE(4) : 0;
  const invalid = () => new Error(
    `Invalid speech WAV (len=${data.length}, riff=${riff}, sr=${sr}, ch=${ch}, bits=${bits})`,
  );
  if (data.length < 44 || data.toString("ascii", 0, 4) !== "RIFF" ||
      data.toString("ascii", 8, 12) !== "WAVE") {
    throw invalid();
  }
  if (riff !== 0xffffffff && riff !== 0 && riff !== data.length - 8) {
    throw invalid();
  }
  let channels = 0;
  let samples;
  let cursor = 12;
  while (cursor + 8 <= data.length) {
    const kind = data.toString("ascii", cursor, cursor + 4);
    const rawSize = data.readUInt32LE(cursor + 4);
    const start = cursor + 8;
    const streamingData = kind === "data" && (rawSize === 0xffffffff || rawSize === 0);
    const size = streamingData ? data.length - start : rawSize;
    const next = streamingData ? data.length : start + size + (size & 1);
    if (next > data.length) throw invalid();
    if (kind === "fmt ") {
      if (channels || size < 16) throw invalid();
      ch = data.readUInt16LE(start + 2);
      sr = data.readUInt32LE(start + 4);
      bits = data.readUInt16LE(start + 14);
      channels = ch;
      if (data.readUInt16LE(start) !== 1 || ![1, 2].includes(channels) ||
          sr !== 16000 || data.readUInt32LE(start + 8) !== 32000 * channels ||
          data.readUInt16LE(start + 12) !== 2 * channels || bits !== 16) throw invalid();
    }
    if (kind === "data") {
      if (!channels || samples || !size || size % (channels * 2) || size > 1_920_000 * channels) throw invalid();
      samples = data.subarray(start, start + size);
    }
    cursor = next;
  }
  if (!samples || cursor !== data.length) throw invalid();
  if (channels === 1) return wavFromPcm(samples);
  const mono = Buffer.alloc(samples.length / 2);
  for (let i = 0; i < samples.length; i += 4) {
    mono.writeInt16LE(Math.trunc((samples.readInt16LE(i) + samples.readInt16LE(i + 2)) / 2), i / 2);
  }
  return wavFromPcm(mono);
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
