// Complication IDs 25–67 are the individual readings. 68–73 are rotation modes.
var display = require('./favorites').display;
var FIRST = 25, ALL = 68, LAST = 73;
var starts = [FIRST, 32, 42, 50, 62, ALL];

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

function publish(send, reply, ids, now) {
  var records = encode(reply, ids, now);
  if (records.length) send({OmaCatalog:[].concat.apply([], records)});
}

module.exports = {selected:selected, publish:publish, ALL:ALL, DAY:72, LAST:LAST};
