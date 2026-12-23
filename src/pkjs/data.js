// 13 columns by 7 rows over 2400 x 1200 m, north up.
var base = 'https://api.open-meteo.com/v1/';
function finite(x) {
  return typeof x === 'number' && isFinite(x);
}
exports.urls = function(lat, lon) {
  if (!finite(lat) || !finite(lon) || Math.abs(lat) > 90 || Math.abs(lon) > 180)
    throw Error('Location');
  var wx = base + 'forecast?latitude=' + lat.toFixed(3) + '&longitude=' + lon.toFixed(3) +
      '&current=temperature_2m,weather_code,is_day&hourly=precipitation_probability&daily=sunrise,sunset&timezone=auto&timeformat=unixtime&forecast_days=2';
  var ys = [], xs = [], scale = Math.cos(lat * Math.PI / 180);
  if (Math.abs(lat) > 89.9) return [wx, null];
  for (var y = 3; y >= -3; y--)
    for (var x = -6; x <= 6; x++) {
      ys.push((lat + y * 200 / 111320).toFixed(4));
      xs.push(((lon + x * 200 / (111320 * scale) + 540) % 360 - 180).toFixed(4));
    }
  return [wx, base + 'elevation?latitude=' + ys.join(',') + '&longitude=' + xs.join(',')];
};
exports.grid = function(data) {
  var heights = data.elevation, out = [];
  if (!Array.isArray(heights) || heights.length !== 91) throw Error('Incomplete terrain');
  heights.forEach(function(n) {
    if (!finite(n) || n < -500 || n > 9000) throw Error('Bad elevation');
    var v = Math.round(n);
    out.push(v & 255, (v >> 8) & 255);
  });
  return out;
};
exports.weather = function(data, now) {
  var c = data.current, d = data.daily || {}, rise = d.sunrise || [], set = d.sunset || [];
  if (!c || !finite(c.temperature_2m) || Math.abs(c.temperature_2m) > 100 ||
      !finite(c.weather_code) || c.weather_code < 0 || c.weather_code > 99)
    throw Error('Bad weather');
  // Use the provider timestamp so a stale response cannot look fresh.
  var stamp = finite(c.time) ? c.time : now;
  var rain = -1, hour = data.hourly || {}, times = hour.time || [],
      pop = hour.precipitation_probability || [];
  for (var i = 0; i < times.length; i++) {
    if (times[i] > now && times[i] <= now + 10800 && finite(pop[i]) && pop[i] >= 0 && pop[i] <= 100)
      rain = Math.max(rain, Math.round(pop[i]));
  }
  return {
    Rain: rain,
    At: stamp,
    Temp: Math.round(c.temperature_2m * 10),
    Weather: 1 + c.weather_code,
    Rise: rise[0] || 0,
    Set: set[0] || 0,
    NextRise: rise[1] || 0
  };
};

// Equator-facing panorama. The bearing runs east-to-west across the scene.
// Sample north of the observer in the southern hemisphere.
function skyUrl(lat, lon, distances) {
  if (!finite(lat) || !finite(lon) || Math.abs(lat) > 89.7 || Math.abs(lon) > 180) return null;
  var ys = [], xs = [], r = 6371000, deg = Math.PI / 180, phi = lat * deg;
  distances.forEach(function(m) {
    var arc = m / r;
    for (var i = 0; i < 33; i++) {
      var a = (lat < 0 ? 90 - i * 180 / 32 : 90 + i * 180 / 32) * deg;
      var b =
          Math.asin(Math.sin(phi) * Math.cos(arc) + Math.cos(phi) * Math.sin(arc) * Math.cos(a));
      var l = Math.atan2(
          Math.sin(a) * Math.sin(arc) * Math.cos(phi), Math.cos(arc) - Math.sin(phi) * Math.sin(b));
      ys.push((b / deg).toFixed(4));
      xs.push(((lon + l / deg + 540) % 360 - 180).toFixed(4));
    }
  });
  return base + 'elevation?latitude=' + ys.join(',') + '&longitude=' + xs.join(',');
}
exports.skyUrl = function(lat, lon) {
  return skyUrl(lat, lon, [1500, 6000, 18000]);
};
exports.skyExtraUrl = function(lat, lon) {
  return skyUrl(lat, lon, [3000, 9000, 12000]);
};
exports.sky = function(data, center) {
  var h = data && data.elevation;
  if (!Array.isArray(h) || h.length !== 99 || !finite(center)) throw Error('Missing panorama');
  h.forEach(function(z) {
    if (!finite(z) || z < -500 || z > 9000) throw Error('Bad panorama');
  });
  function projection(k, dist) {
    return Math.atan((h[k] - center - dist * dist / 12742000) / dist);
  }
  var far = [], near = [];
  for (var i = 0; i < 33; i++) {
    far.push(Math.max(projection(33 + i, 6000), projection(66 + i, 18000)));
    near.push(projection(i, 1500));
  }
  // Use the same angular scale for both layers. Independent normalization
  // used to inflate gentle hills and hide the relationship between the layers.
  // A minimum angular span keeps genuinely flat land nearly flat.
  var values = far.concat(near);
  var lo = Math.min.apply(null, values), hi = Math.max.apply(null, values);
  var mid = (lo + hi) / 2, span = Math.max(0.04, hi - lo);
  function scale(values, y) {
    return values.map(function(v) {
      return Math.max(108, Math.min(200, Math.round(y - 68 * (v - mid) / span)));
    });
  }
  return scale(far, 140).concat(scale(near, 171));
};

// Three distance bands of two samples per bearing. The original sample rings
// are retained, so both classic and layered projections can share the data.
// A single monotone angular transform and scale apply to all three bands.
exports.layeredSky = function(base, extra, center) {
  function valid(d) {
    var h = d && d.elevation;
    if (!Array.isArray(h) || h.length !== 99) throw Error('Missing panorama band');
    h.forEach(function(z) {
      if (!finite(z) || z < -500 || z > 9000) throw Error('Bad panorama elevation');
    });
    return h;
  }
  if (!finite(center) || center < -500 || center > 9000) throw Error('Missing observer elevation');
  var core = valid(base), added = valid(extra);
  // Model a modest virtual overlook instead of forcing the foreground down
  // by a large arbitrary pixel offset. The elevation is adapted to nearby
  // relief, and then applied equally to every sample.
  var nearestMax = Math.max.apply(null, core.slice(0, 33).concat(added.slice(0, 33)));
  var eyeHeight = Math.min(300, Math.max(25, 15 + 0.4 * (nearestMax - center)));
  function angle(values, index, distance) {
    return Math.atan(
        (values[index] - center - eyeHeight - distance * distance / 12742000) / distance);
  }
  // The topmost angular sample in each distance band represents that part of
  // the horizon. Nearby bands can genuinely occlude distant ones.
  var far = [], mid = [], near = [];
  for (var i = 0; i < 33; i++) {
    far.push(Math.max(angle(added, 66 + i, 12000), angle(core, 66 + i, 18000)));
    mid.push(Math.max(angle(core, 33 + i, 6000), angle(added, 33 + i, 9000)));
    near.push(Math.max(angle(core, i, 1500), angle(added, i, 3000)));
  }
  // Compress extreme slope angles with the same curve for every distance.
  // This keeps a steep foreground from flattening the other two layers.
  // The floor on span avoids turning truly flat terrain into mountains.
  function compress(v) {
    return Math.atan(v / 0.12);
  }
  far = far.map(compress);
  mid = mid.map(compress);
  near = near.map(compress);
  var all = far.concat(mid, near);
  var lo = Math.min.apply(null, all), hi = Math.max.apply(null, all);
  var centerAngle = (lo + hi) / 2, span = Math.max(0.33, hi - lo);
  function scale(values, offset) {
    return values.map(function(v) {
      return Math.max(108, Math.min(200, Math.round(151 + offset - 72 * (v - centerAngle) / span)));
    });
  }
  // Only 12 pixels of artistic depth separation versus the classic 31.
  return scale(far, -6).concat(scale(mid, 0), scale(near, 6));
};
