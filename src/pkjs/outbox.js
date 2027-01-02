// One AppMessage at a time. Only acknowledged data can suppress a later update.
// Keep catalog records independent until transmission so partial updates merge.
var RECORD = 35, BATCH = 16;
var metrics = [['PhoneAt',155], ['CpuAt',35], ['RamAt',95], ['StorageAt',185]];

function topic(m) {
  if (m.OmaCatalog) return 'catalog' + m.OmaCatalog[0];
  if (m.OmaIndex !== undefined) return 'slot' + m.OmaIndex;
  if (m.FavIndex !== undefined) return 'favorite' + m.FavIndex;
  if (m.SyncAt !== undefined) return 'sync';
  if (m.BridgePulse) return 'pulse';
  if (m.Order !== undefined) return 'settings';
  if (m.Weather !== undefined) return 'weather';
  if (m.Grid) return 'grid';
  if (m.Ridge) return 'ridge';
  return 'status';
}

function expiry(m) {
  var b = m.OmaCatalog;
  return b ? b[1] | b[2] << 8 | b[3] << 16 | b[4] << 24 : m.OmaUntil || m.FavUntil || 0;
}

function unchanged(m, old, now, lead) {
  if (!old) return false;
  if (m.SyncAt !== undefined) {
    // Keep the bridge alive on quiet pages. Refresh an unchanged sample before
    // its watch TTL runs out, but never manufacture a newer sample timestamp.
    if (now < old.SyncAt || now - old.SyncAt >= 60) return false;
    if (metrics.some(function(pair) {
      var at = pair[0];
      return m[at] > old[at] && old[at] + pair[1] <= now + 15;
    })) return false;
    return m.PhonePower === old.PhonePower && m.PhoneCharging === old.PhoneCharging &&
      m.Cpu === old.Cpu && m.Ram === old.Ram && m.Storage === old.Storage &&
      m.SyncTheme === old.SyncTheme && m.SyncNote === old.SyncNote &&
      String(m.SyncPalette) === String(old.SyncPalette);
  }
  var until = expiry(m), prior = expiry(old);
  // Shorter lifetimes and explicit clears must always reach the watch.
  if (until !== prior && (until < prior || m.FavIndex !== undefined || prior <= now + lead)) return false;
  if (m.OmaCatalog) return m.OmaCatalog.slice(5).join() === old.OmaCatalog.slice(5).join();
  if (m.OmaIndex !== undefined) return m.OmaLabel === old.OmaLabel && m.OmaValue === old.OmaValue;
  if (m.FavIndex !== undefined)
    return m.FavLabel === old.FavLabel && m.FavValue === old.FavValue && m.FavState === old.FavState;
  return false;
}

function create(pebble, timer, cancel, now) {
  var queue = [], delivered = {}, active = null, retry = null, failures = 0;
  function enqueue(msg, lead) {
    var key = topic(msg);
    if (key === 'sync') queue = queue.filter(function(item) { return item.key !== 'pulse'; });
    var job = {key:key, msg:msg, at:now(), lead:lead || 20};
    var index = queue.findIndex(function(item) { return item.key === key; });
    if (index < 0) queue.push(job);
    else queue[index] = job;
  }
  function send(msg, lead) {
    if (msg.OmaCatalog) {
      for (var i = 0; i < msg.OmaCatalog.length; i += RECORD)
        enqueue({OmaCatalog:msg.OmaCatalog.slice(i, i + RECORD)}, lead);
    } else {
      enqueue(msg, lead);
    }
    pump();
  }
  function pump() {
    if (active || retry !== null) return;
    var t = now(), jobs = [];
    while (queue.length && jobs.length < BATCH) {
      if (jobs.length && !queue[0].msg.OmaCatalog) break;
      var job = queue.shift(), m = job.msg, until = expiry(m);
      if (until && until <= t) continue;
      if (job.key !== 'settings' && (t < job.at || t - job.at >= 120)) continue;
      if (unchanged(m, delivered[job.key], t, job.lead)) continue;
      jobs.push(job);
      if (!m.OmaCatalog) break;
    }
    if (!jobs.length) return;
    var packet = jobs[0].msg;
    if (packet.OmaCatalog) {
      var bytes = [];
      jobs.forEach(function(j) { bytes = bytes.concat(j.msg.OmaCatalog); });
      packet = {OmaCatalog:bytes};
    }
    active = jobs;
    function done() {
      if (active !== jobs) return;
      active = null;
      failures = 0;
      jobs.forEach(function(j) { delivered[j.key] = j.msg; });
      pump();
    }
    function fail() {
      if (active !== jobs) return;
      active = null;
      // Failure can mean the acknowledgement was lost. Do not suppress a
      // change back to the previous value, or retry over a newer pending one.
      jobs.forEach(function(j) { delete delivered[j.key]; });
      var missing = jobs.filter(function(j) {
        return !queue.some(function(next) { return next.key === j.key; });
      });
      failures++;
      if (failures <= 3 || jobs[0].key === 'settings') queue = missing.concat(queue);
      else queue = queue.concat(missing);
      var delay = failures <= 3 ? failures * 1200 :
          Math.min(300000, 30000 * Math.pow(2, Math.min(failures - 4, 4)));
      retry = timer(function() {
        retry = null;
        pump();
      }, delay);
    }
    try {
      pebble.sendAppMessage(packet, done, fail);
    } catch (e) {
      fail();
    }
  }
  function reset() {
    var pending = {};
    queue.concat(active || []).forEach(function(j) { pending[j.key] = true; });
    if (retry !== null) cancel(retry);
    retry = active = null;
    failures = 0;
    queue = [];
    delivered = {};
    return pending;
  }
  return {send:send, reset:reset};
}

module.exports = {create:create};
