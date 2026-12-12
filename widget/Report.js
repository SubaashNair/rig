.pragma library

// Picks the bar's readings out of `rig report --json`. Sensors are matched by
// key, never by label, since Rig translates its labels.

function num(v) { return typeof v === "number" && isFinite(v) ? v : null }
function str(v) { return String(v === undefined || v === null ? "" : v).slice(0, 80) }

function parse(text) {
  if (typeof text !== "string" || text.length === 0 || text.length > 4000000) return null
  var data
  try { data = JSON.parse(text) } catch (e) { return null }
  var sensors = data && Array.isArray(data.sensors) ? data.sensors.slice(0, 5000) : null
  if (!sensors) return null

  var out = {
    cpu: { usage: null, clock: null, temp: null },
    mem: { load: null, used: null, available: null, swap: null },
    gpu: null
  }
  var gpus = {}, order = []
  var cpuSection = null

  for (var i = 0; i < sensors.length; i++) {
    var s = sensors[i]
    if (!s || typeof s.key !== "string") continue
    var key = s.key, value = num(s.value)

    if (key === "cpu/usage") { out.cpu.usage = value; cpuSection = s.section }
    else if (key === "cpu/clock") out.cpu.clock = value
    else if (key === "mem/load") out.mem.load = value
    else if (key === "mem/used") out.mem.used = value
    else if (key === "mem/available") out.mem.available = value
    else if (key === "mem/swap") out.mem.swap = value
    else {
      var m = /^gpu:([^/]{1,64})\/(load|temp|clock|vram|state)$/.exec(key)
      if (m) {
        var id = m[1]
        if (!gpus[id]) { gpus[id] = { name: str(s.section), load: null, temp: null, clock: null, vram: null, asleep: false }; order.push(id) }
        if (m[2] === "state") gpus[id].asleep = true
        else gpus[id][m[2]] = value
      }
    }
  }

  // The processor's temperature is its hottest sensor (the package, on most).
  for (var j = 0; j < sensors.length; j++) {
    var t = sensors[j]
    if (t && cpuSection !== null && t.section === cpuSection && t.unit === "°C" && num(t.value) !== null)
      if (out.cpu.temp === null || t.value > out.cpu.temp) out.cpu.temp = t.value
  }

  // The GPU shown is the first that reports a load (the discrete one, where
  // there is one), else the first asleep, else the first at all.
  var pick = null
  for (var k = 0; k < order.length && !pick; k++) if (gpus[order[k]].load !== null) pick = gpus[order[k]]
  for (k = 0; k < order.length && !pick; k++) if (gpus[order[k]].asleep) pick = gpus[order[k]]
  if (!pick && order.length > 0) pick = gpus[order[0]]
  out.gpu = pick
  return out
}

function shortGpuName(name) {
  return str(name).replace(/^(NVIDIA|AMD|Intel\(R\)|Intel)\s+/i, "").replace(/^GeForce\s+/i, "").replace(/\s+(Mobile|Laptop GPU)$/i, "")
}
