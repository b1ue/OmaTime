// Complication IDs 25–67 are the individual readings. 68–73 are rotation modes.
var display = require('./favorites').display;
var FIRST = 25, ALL = 68, LAST = 73;
var starts = [FIRST, 32, 42, 50, 62, ALL];
var BATCH = 16;

function selected(prefs) {
  if (String(prefs.Order).indexOf('7') < 0) return [];
  var ids = [];
  for (var id = FIRST; id < ALL; id++) {
    var needed = [prefs.Comp1, prefs.Comp2, prefs.Comp3].some(function(choice) {
      if (choice === id || choice === ALL) return true;
      var group = choice - ALL - 1;
      return id >= starts[group] && id < starts[group + 1];
    });
    if (needed) ids.push(id);
  }
  return ids;
}

function encode(reply, ids, now) {
  var readings = Object.create(null);
  if (Array.isArray(reply.catalog)) reply.catalog.forEach(function(r) {
    if (r && ids.indexOf(r.id) >= 0) readings[r.id] = r;
  });
  return ids.map(function(id) {
    var reading = readings[id];
    var name = display(reading && reading.label, 8);
    var value = display(reading && reading.value, 22);
    var until = reading && reading.until;
    if (!value || !Number.isInteger(until) || until <= now || until > 2147483647 ||
        until - now > 86400) {
      value = '';
      until = 0;
    }
    var bytes = [id, until & 255, (until >>> 8) & 255, (until >>> 16) & 255, until >>> 24];
    function field(text, length) {
      for (var i = 0; i < length; i++) bytes.push(text.charCodeAt(i) || 0);
    }
    field(name, 8);
    field(value, 22);
    return bytes;
  });
}

function publish(send, reply, ids, now, sent) {
  var batch = [];
  encode(reply, ids, now).forEach(function(bytes) {
    var id = bytes[0], key = bytes.slice(5).join(',');
    var until = bytes[1] + (bytes[2] << 8) + (bytes[3] << 16) + (bytes[4] << 24);
    var last = sent[id];
    if (last && key === last.key && until >= last.until && now - last.at < 60 &&
        (!until || last.until - now > 20)) return;
    sent[id] = {key:key, until:until, at:now};
    batch = batch.concat(bytes);
    if (batch.length === BATCH * bytes.length) {
      send({OmaCatalog:batch});
      batch = [];
    }
  });
  if (batch.length) send({OmaCatalog:batch});
}

module.exports = {selected:selected, publish:publish, ALL:ALL, DAY:72, LAST:LAST};
