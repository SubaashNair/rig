// node tests/report.test.js
const fs = require("fs"), path = require("path"), assert = require("assert")
const src = fs.readFileSync(path.join(__dirname, "..", "Report.js"), "utf8").replace(".pragma library", "")
const R = new Function(src + "; return { parse, shortGpuName }")()

const sample = JSON.stringify({ sensors: [
  { key: "cpu/usage", section: "Processor", unit: "%", value: 11.4 },
  { key: "cpu/clock", section: "Processor", unit: "MHz", value: 3475 },
  { key: "hwmon:hwmon6/temp1", section: "Processor", unit: "°C", value: 84 },
  { key: "hwmon:hwmon6/temp2", section: "Processor", unit: "°C", value: 69 },
  { key: "mem/load", section: "Memory", unit: "%", value: 27.9 },
  { key: "mem/used", section: "Memory", unit: "GiB", value: 8.7 },
  { key: "mem/available", section: "Memory", unit: "GiB", value: 22.5 },
  { key: "mem/swap", section: "Memory", unit: "GiB", value: 0 },
  { key: "gpu:0000:00:02.0/clock", section: "Intel HD Graphics 630", unit: "MHz", value: 1100 },
  { key: "gpu:0000:01:00.0/temp", section: "NVIDIA GeForce GTX 1050 Ti Mobile", unit: "°C", value: 35 },
  { key: "gpu:0000:01:00.0/load", section: "NVIDIA GeForce GTX 1050 Ti Mobile", unit: "%", value: 21 },
  { key: "gpu:0000:01:00.0/vram", section: "NVIDIA GeForce GTX 1050 Ti Mobile", unit: "MiB", value: 3000 },
  { key: "hwmon:hwmon3/temp1", section: "CT500P2SSD8", unit: "°C", value: 99 }
]})

let r = R.parse(sample)
assert.strictEqual(r.cpu.usage, 11.4)
assert.strictEqual(r.cpu.temp, 84, "hottest processor sensor, not a drive's")
assert.strictEqual(r.mem.used, 8.7)
assert.strictEqual(r.gpu.load, 21, "the GPU with a load reading wins")
assert.strictEqual(r.gpu.vram, 3000)
assert.strictEqual(R.shortGpuName(r.gpu.name), "GTX 1050 Ti")

// An NVIDIA GPU asleep: no load, a state tile.
r = R.parse(JSON.stringify({ sensors: [
  { key: "gpu:0000:00:02.0/clock", section: "Intel HD Graphics 630", value: 300 },
  { key: "gpu:0000:01:00.0/state", section: "NVIDIA GeForce GTX 1050 Ti Mobile", text: "Asleep" }
]}))
assert.strictEqual(r.gpu.asleep, true)
assert.strictEqual(r.gpu.load, null)

// Junk in, nothing out.
assert.strictEqual(R.parse(""), null)
assert.strictEqual(R.parse("not json"), null)
assert.strictEqual(R.parse("{\"sensors\": 5}"), null)
r = R.parse(JSON.stringify({ sensors: [{ key: "cpu/usage", value: "<img src=x>" }, null, 7] }))
assert.strictEqual(r.cpu.usage, null)

// Labels with markup stay text and are bounded.
r = R.parse(JSON.stringify({ sensors: [{ key: "gpu:x/load", section: "<b>" + "a".repeat(500), value: 5 }] }))
assert.ok(r.gpu.name.length <= 80)

console.log("report tests passed")
