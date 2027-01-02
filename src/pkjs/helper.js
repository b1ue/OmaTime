// Read-only + watch-telemetry OmaTime loopback bridge. Fast only when metrics/slots are visible.
var favorites = require('./favorites');
var catalog = require('./catalog');
var URL = 'http://127.0.0.1:17421/omatime/v1';
var WATCH_URL = 'http://127.0.0.1:17421/omatime/v1/watch';
var OMA_FIRST = 21, OMA_COUNT = 4;
var LOCATION_TTL = 600;
var themes = ['tokyo-night','gruvbox','hackerman','retro-82','catppuccin','vantablack','saule',
              'everforest','dot-matrix','ibm-ansi','nord','kanagawa','rose-pine','ristretto',
              'jade-horse','miasma'];
function themeIndex(value) {
  var name = String(value || '').toLowerCase().replace(/ä/g,'a').replace(/é/g,'e')
      .replace(/[^a-z0-9]+/g,'-').replace(/^omarchy-/,'').replace(/-theme$/,'');
  if (name === 'dot-matrice' || name === 'dotmatrix') name = 'dot-matrix';
  if (name === 'rose-pine-dawn' || name === 'rosepine') name = 'rose-pine';
  if (name === 'catppuccin-mocha') name = 'catppuccin';
  return themes.indexOf(name);
}
function validPalette(pal) {
  if (!Array.isArray(pal) || pal.length !== 10) return false;
  for (var i = 0; i < 10; i++) {
    var b = pal[i];
    if (typeof b !== 'number' || !isFinite(b) || b !== Math.floor(b) || b < 192 || b > 255)
      return false;
  }
  return pal[0] !== pal[8] && pal[0] !== pal[1];
}
function cleanNote(text) {
  return String(text || '')
      .toUpperCase()
      .replace(/[^A-Z0-9 :%@>*.\/-]/g, ' ')
      .replace(/\s+/g, ' ')
      .trim()
      .slice(0, 32);
}
function selectedOma(p) {
  if (!p || String(p.Order || '').indexOf('7') < 0) return [];
  var ids = [p.Comp1,p.Comp2,p.Comp3].some(function(choice) {
    return choice === catalog.ALL || choice === catalog.DAY;
  }) ? [0,1,2] : [];
  ['Comp1','Comp2','Comp3'].forEach(function(k) {
    var idx = p[k] - OMA_FIRST;
    if (idx >= 0 && idx < OMA_COUNT && ids.indexOf(idx) < 0) ids.push(idx);
  });
  return ids.sort();
}
function usesMetrics(p, page) {
  if (page === 4) return true;
  if (page !== 6) return false;
  return [p.Comp1,p.Comp2,p.Comp3].some(function(n){
    return (n >= 12 && n <= 15) || (n >= OMA_FIRST && n <= catalog.LAST);
  });
}
function packet(reply, now) {
  var choice = themeIndex(reply.theme), result = {SyncAt: now, SyncTheme: choice};
  [['battery','PhonePower','PhoneAt',150],['cpu','Cpu','CpuAt',30],
   ['ram','Ram','RamAt',90],['disk','Storage','StorageAt',180]].forEach(function(m){
    var value = reply[m[0]], age = reply[m[0] + '_age_s'];
    // Older helpers do not include ages; treat their response as a new sample.
    if (age === undefined && !reply.helper_version) age = 0;
    var valid = typeof value === 'number' && isFinite(value) && value >= 0 && value <= 100 &&
      typeof age === 'number' && isFinite(age) && age >= 0 && age < m[3];
    result[m[1]] = valid ? Math.round(value) : -1;
    result[m[2]] = valid ? Math.max(0, now - Math.ceil(age)) : 0;
  });
  if (typeof reply.battery_charging === 'boolean')
    result.PhoneCharging = reply.battery_charging ? 1 : 0;
  if (choice < 0 && validPalette(reply.palette))
    result.SyncPalette = reply.palette.slice(0, 10);
  if (typeof reply.note === 'string')
    result.SyncNote = cleanNote(reply.note);
  return result;
}
function slotPackets(reply, now, wanted) {
  if (!wanted || !wanted.length) return [];
  var byIndex = {};
  if (reply && Array.isArray(reply.slots)) {
    reply.slots.forEach(function(s) {
      if (s && typeof s.index === 'number' && s.index >= 0 && s.index < OMA_COUNT)
        byIndex[s.index] = s;
    });
  }
  var defaults = ['NEXT', 'MEDIA', 'ALARM', 'OMA'];
  return wanted.map(function(i) {
    var s = byIndex[i];
    var label = favorites.display(s && s.label, 8) || defaults[i];
    var value = favorites.display(s && s.value, 22);
    var ttl = s && typeof s.ttl === 'number' && isFinite(s.ttl) && s.ttl > 0
        ? Math.min(Math.round(s.ttl), 86400) : 180;
    return {
      OmaIndex: i,
      OmaLabel: label,
      OmaValue: value || '--',
      OmaUntil: value ? now + ttl : 0
    };
  });
}
function create(get, send, timer, cancel, now, post) {
  var generation = 0, pending = null, busy = false, enabled = false, fast = false;
  var wantedCatalog = [];
  var failures = 0, status = 'Off', ready = false, wantedSlots = [];
  var lastLoc = null, lastLocAt = 0, waitingForLocation = null, retriedLocation = false;
  var lastWatchPost = 0, lastWatchPage = -1;
  var shareHealth = false, posting = false, pendingWatch = null;
  function clear(){ if (pending !== null) cancel(pending); pending = null; }
  function schedule(ms) { clear(); if (enabled) pending = timer(poll, ms); }
  function poll() {
    clear();
    if (!enabled || busy) return;
    busy = true;
    var id = generation;
    if (!ready) status = 'Checking Omalauncher';
    get(URL, function(reply) {
      if (id !== generation || !enabled) return;
      busy = false;
      if (reply && reply.version === 1) {
        failures = 0; ready = true;
        var t = now();
        var msg = packet(reply, t);
        send(msg);
        // Renew a still-identical reading before the next expected poll.
        var publish = function(row) { send(row, fast ? 20 : 65); };
        slotPackets(reply, t, wantedSlots).forEach(publish);
        if (wantedCatalog.length && Array.isArray(reply.catalog))
          catalog.publish(publish, reply, wantedCatalog, t);
        var fix = reply.location;
        if (fix && typeof fix.lat === 'number' && Math.abs(fix.lat) <= 90 &&
            typeof fix.lon === 'number' && Math.abs(fix.lon) <= 180 &&
            typeof fix.age_s === 'number' && fix.age_s >= 0 && fix.age_s < LOCATION_TTL) {
          lastLoc = {lat: fix.lat, lon: fix.lon};
          lastLocAt = t - Math.ceil(fix.age_s);
        } else {
          lastLoc = null;
        }
        var themeText = msg.SyncTheme >= 0 ? themes[msg.SyncTheme]
            : msg.SyncPalette ? String(reply.theme || 'custom') + ' (live palette)'
            : 'theme unavailable';
        status = 'Connected • ' + themeText;
        if (reply.helper_version) {
          var source = reply.cpu_source === 'visible-process' ? 'visible-process CPU' : 'proc-stat CPU';
          status += ' • ' + source;
          if (msg.Cpu >= 0 && typeof reply.cpu_window_s === 'number' && reply.cpu_window_s > 0)
            status += ' ' + Math.round(reply.cpu_window_s) + 's window';
          else status += ' (' + String(reply.cpu_status || 'warming') + ')';
        } else status += ' • legacy helper; update omatime.py';
        schedule(fast ? (msg.Cpu < 0 && reply.helper_version && reply.cpu_status === 'warming' ? 4000 : 10000) : 60000);
      } else {
        failures++;
        status = reply && reply.pairingRejected
            ? 'Pairing token rejected. Check Show Pairing Token in the companion.'
            : 'Helper unavailable • retrying; last valid readings expire automatically';
        // Do not wipe all metrics because one request failed. Repaint the active
        // page on failures so sample ages, not the poll outcome, govern expiry.
        if (fast) send({BridgePulse: 1});
        schedule(Math.min(fast ? 30000 : 60000, (fast ? 5000 : 15000) * Math.pow(2, Math.min(failures - 1, 3))));
      }
      var onLocation = waitingForLocation;
      var fixForWeather = location();
      if (onLocation && !fixForWeather && !retriedLocation && reply && reply.version === 1) {
        retriedLocation = true;
        schedule(3000);
        return;
      }
      waitingForLocation = null;
      if (onLocation) onLocation(fixForWeather);
    }, 3500, wantedCatalog);
  }
  function reset(prefs, paired) {
    generation++; clear(); busy = false; failures = 0; ready = false;
    waitingForLocation = null;
    var wasSharing = shareHealth;
    enabled = !!prefs.AutoTheme && paired !== false;
    shareHealth = enabled && !!prefs.ShareHealth;
    if (!enabled) pendingWatch = null;
    if (wasSharing !== shareHealth) lastWatchPage = -1;
    if (wasSharing && !shareHealth) {
      pendingWatch = {health_shared: false};
      postWatch();
    }
    fast = usesMetrics(prefs, prefs.Home);
    wantedSlots = selectedOma(prefs);
    wantedCatalog = catalog.selected(prefs);
    status = enabled ? 'Checking Omalauncher' : prefs.AutoTheme ? 'Enter the pairing token to connect' : 'Off';
    if (enabled) poll();
    else lastLoc = null;
  }
  function reconnect(value) {
    if (!enabled) return;
    // Ignore a pre-disconnect GET even if it completes after this fresh poll.
    generation++;
    busy = false;
    failures = 0;
    lastWatchPage = -1;
    waitingForLocation = null;
    lastLoc = null;
    if (value === 0 || value === 1) fast = value === 1;
    poll();
  }
  function view(value) {
    var next = value === 1;
    if (!enabled || next === fast) return;
    fast = next;
    if (fast) poll();
    else if (!busy) schedule(60000);
  }
  function postWatch() {
    if (posting || !pendingWatch || typeof post !== 'function') return;
    var payload = pendingWatch;
    pendingWatch = null;
    posting = true;
    post(WATCH_URL, payload, 2500, function() {
      posting = false;
      postWatch();
    });
  }
  function reportWatch(payload) {
    if (!enabled || typeof post !== 'function' || !payload) return;
    var t = now();
    var page = typeof payload.page === 'number' ? payload.page : lastWatchPage;
    if (page === lastWatchPage && t - lastWatchPost < 10) return;
    lastWatchPost = t;
    lastWatchPage = page;
    var report = {battery: payload.battery, connected: true, health_shared: shareHealth};
    if (typeof payload.charging === 'boolean') report.charging = payload.charging;
    if (typeof payload.page === 'number') report.page = payload.page;
    if (shareHealth) {
      // Earlier helpers persisted top-level health fields.
      report.health = {};
      if (typeof payload.steps === 'number') report.health.steps = payload.steps;
      if (typeof payload.bpm === 'number') report.health.bpm = payload.bpm;
    }
    pendingWatch = report;
    postWatch();
  }
  function location() {
    if (!enabled || !lastLoc || now() - lastLocAt >= LOCATION_TTL) return null;
    return lastLoc;
  }
  function findLocation(callback) {
    var cached = location();
    if (cached || !enabled) return callback(cached);
    waitingForLocation = callback;
    retriedLocation = false;
    if (!busy) poll();
  }
  return {
    reset: reset,
    view: view,
    reconnect: reconnect,
    reportWatch: reportWatch,
    location: location,
    findLocation: findLocation,
    state: function() { return status; }
  };
}
module.exports = {
  create: create,
  packet: packet,
  slotPackets: slotPackets,
  selectedOma: selectedOma,
  validPalette: validPalette,
  usesMetrics: usesMetrics,
  themeIndex: themeIndex
};
