import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import test from "node:test";
import { normalizeSpeechWav, wavFromPcm } from "../providers.mjs";

test("accepts demo WAV metadata and emits canonical K10 WAV", async () => {
  for (const name of ["companion", "read", "study"]) {
    const original = await readFile(new URL("../demo/" + name + ".wav", import.meta.url));
    const output = normalizeSpeechWav(original);
    assert.equal(output.toString("ascii", 36, 40), "data");
    assert.equal(output.readUInt32LE(24), 16000);
    assert.equal(output.readUInt16LE(22), 1);
    assert.equal(output.readUInt32LE(40), output.length - 44);
  }
});

test("downmixes valid stereo PCM and rejects bad headers", () => {
  const stereo = Buffer.alloc(8);
  [30000, 20000, -30000, -10000].forEach((n, i) => stereo.writeInt16LE(n, i * 2));
  const source = wavFromPcm(stereo);
  source.writeUInt16LE(2, 22);
  source.writeUInt32LE(64000, 28);
  source.writeUInt16LE(4, 32);
  const normalized = normalizeSpeechWav(source);
  assert.equal(normalized.readInt16LE(44), 25000);
  assert.equal(normalized.readInt16LE(46), -20000);
  assert.throws(() => normalizeSpeechWav(source.subarray(0, 48)), /Invalid speech WAV/);
  source.writeUInt32LE(44100, 24);
  assert.throws(() => normalizeSpeechWav(source), /Invalid speech WAV \(len=52, riff=44, sr=44100, ch=2, bits=16\)/);
});

test("accepts streaming placeholder WAV lengths and rejects trailing garbage", () => {
  const pcm = Buffer.from([10, 0, -10, 0, 20, 0, -20, 0]);
  for (const placeholder of [0xffffffff, 0]) {
    const streamed = wavFromPcm(pcm);
    streamed.writeUInt32LE(placeholder, 4);
    streamed.writeUInt32LE(placeholder, 40);
    const normalized = normalizeSpeechWav(streamed);
    assert.equal(normalized.readUInt32LE(4), 36 + pcm.length);
    assert.equal(normalized.readUInt32LE(40), pcm.length);
    assert.deepEqual(normalized.subarray(44), pcm);
  }
  const trailing = Buffer.concat([wavFromPcm(pcm), Buffer.from([0, 0])]);
  assert.throws(() => normalizeSpeechWav(trailing), /Invalid speech WAV/);
});

test("rejects JSON or malformed samples represented as a successful audio response", () => {
  assert.throws(() => normalizeSpeechWav(Buffer.from('{"error":"mock"}')), /Invalid speech WAV/);
  const partialSample = wavFromPcm(Buffer.from([1, 2, 3]));
  assert.throws(() => normalizeSpeechWav(partialSample), /Invalid speech WAV/);
});
