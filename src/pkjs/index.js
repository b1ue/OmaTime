var data = require('./data');
var favorites = require('./favorites');
var helper = require('./helper');
var catalog = require('./catalog');
var key = 'omatime-settings-v1';
var defaults = {
  Theme: 0,
  Home: 0,
  Colon: 1,
  Shake: 1,
  Delay: 15,
  Units: 0,
  Live: 0,
  Animate: 1,
  Local: 1,
  AutoTheme: 0,
  ShareHealth: 0,
  RidgeStyle: 0,
  Comp1: 0,
  Comp2: 1,
  Comp3: 2
};
function settings(input) {
  var s = {};
  Object.keys(defaults).forEach(function(k) {
    var v = input && input[k],
        max = k === 'Theme' ? 15 :
        k === 'Home'        ? 6 :
        /^Comp[123]$/.test(k) ? catalog.LAST :
        k === 'Delay'       ? 120 :
                              1;
    s[k] = typeof v === 'number' && v >= 0 && v <= max && v === Math.floor(v) ? v : defaults[k];
  });
  if (!s.AutoTheme) s.ShareHealth = 0;
  // Accept only an ordered subset of the seven pages. Home must be enabled.
  var order = String(input && input.Order || 12345);
  if (!/^[1-7]{1,7}$/.test(order) || /(.).*\1/.test(order)) order = '12345';
  s.Order = Number(order);
  if (order.indexOf(String(s.Home + 1)) < 0) s.Home = Number(order.charAt(0)) - 1;
  s.Note = String(input && input.Note || '')
               .toUpperCase()
               .replace(/[^A-Z0-9 :%@>*.\/-]/g, ' ')
               .trim()
               .slice(0, 32);
  return s;
}
function pairingToken(value) {
  if (typeof value !== 'string') return null;
  var token = value.trim();
  return token === '' || /^[A-Za-z0-9_-]{32}$/.test(token) ? token : null;
}
var prefs = settings(null), serial = 0, busy = false, last = 0, sending = false, queue = [];
var bridgeToken = '';
try {
  var saved = JSON.parse(localStorage.getItem(key));
  prefs = settings(saved);
  bridgeToken = pairingToken(saved && saved.bridgeToken) || '';
} catch (e) {
}
function pump() {
  if (sending || !queue.length) return;
  sending = true;
  var job = queue.shift();
  function done() {
    sending = false;
    pump();
  }
  function fail() {
    if (job.id !== serial || ++job.tries > 3) return done();
    queue.unshift(job);
    setTimeout(done, job.tries * 1200);
  }
  try {
    Pebble.sendAppMessage(job.msg, done, fail);
  } catch (e) {
    fail();
  }
}
function send(msg) {
  queue.push({id: serial, msg: msg, tries: 0});
  pump();
}
function get(url, callback, limit, token, ids) {
  var ended = false;
  function finish(value) {
    if (ended) return;
    ended = true;
    clearTimeout(timer);
    callback(value);
  }
  var timer = setTimeout(function() {
    finish(null);
  }, limit || 25000);
  try {
    var req = new XMLHttpRequest();
    req.onload = function() {
      var obj;
      try {
        if (req.status === 200) obj = JSON.parse(req.responseText);
        else if (req.status === 401 && token) obj = {pairingRejected: true};
      } catch (e) {
      }
      finish(obj || null);
    };
    req.onerror = req.ontimeout = req.onabort = function() {
      finish(null);
    };
    req.open('GET', url, true);
    if (token) req.setRequestHeader('Authorization', 'Bearer ' + token);
    if (ids && ids.length) req.setRequestHeader('X-OmaTime-Catalog', ids.join(','));
    req.timeout = limit || 20000;
    req.send();
  } catch (e) {
    finish(null);
  }
}
function postBridge(url, body, limit, done) {
  if (!bridgeToken) return done();
  var ended = false;
  function finish() {
    if (ended) return;
    ended = true;
    clearTimeout(timer);
    done();
  }
  var timer = setTimeout(finish, limit);
  try {
    var req = new XMLHttpRequest();
    req.onload = req.onerror = req.ontimeout = req.onabort = finish;
    req.open('POST', url, true);
    req.setRequestHeader('Content-Type', 'application/json');
    req.setRequestHeader('Authorization', 'Bearer ' + bridgeToken);
    req.timeout = limit;
    req.send(JSON.stringify(body));
  } catch (e) {
    finish();
  }
}
function getBridge(url, callback, limit, ids) {
  if (!bridgeToken) return callback(null);
  get(url, callback, limit, bridgeToken, ids);
}
function now() {
  return Math.floor(Date.now() / 1000);
}
function update(force) {
  if (!prefs.Live || busy || (!force && now() - last < 120)) return;
  busy = true;
  last = now();
  var id = serial, located = false, waitingFallback = false;
  function current() {
    return id === serial && prefs.Live;
  }
  function finish(status) {
    if (!current()) return;
    busy = false;
    send({Status: status});
  }
  function failed() {
    if (!current() || located || waitingFallback) return;
    clearTimeout(timer);
    waitingFallback = true;
    helperLink.findLocation(function(fallback) {
      if (!current() || located) return;
      if (fallback) {
        location({coords: {latitude: fallback.lat, longitude: fallback.lon}});
      } else {
        located = true;
        finish(2);
      }
    });
  }
  var timer = setTimeout(failed, 30000);
  function location(pos) {
    if (located || !current()) return;
    clearTimeout(timer);
    located = true;
    var urls;
    try {
      urls = data.urls(pos.coords.latitude, pos.coords.longitude);
    } catch (e) {
      return finish(2);
    }
    get(urls[0], function(w) {
      if (!current()) return;
      var valid = false;
      try {
        send(data.weather(w, now()));
        valid = true;
      } catch (e) {
      }
      if (!urls[1]) return finish(valid ? 4 : 3);
      get(urls[1], function(elev) {
        if (!current()) return;
        try {
          send({Grid: data.grid(elev), GridAt: now()});
        } catch (e) {
          return finish(valid ? 4 : 3);
        }
        var sky = prefs.Local && data.skyUrl(pos.coords.latitude, pos.coords.longitude);
        if (!sky) return finish(valid ? 1 : 3);
        get(sky, function(skydata) {
          if (!current()) return;
          var classic;
          try {
            classic = data.sky(skydata, elev.elevation[45]);
          } catch (err) {
            return finish(valid ? 5 : 3);
          }
          // Classic mode requires only the original request. The layered mode
          // adds one batch of 99 points, within the API's per-request limit.
          function publish(layered) {
            var packet = {Ridge: classic, RidgeAt: now()};
            if (layered) packet.RidgeLayers = layered;
            send(packet);
            finish(valid ? (prefs.RidgeStyle === 1 || layered ? 1 : 5) : 3);
          }
          if (prefs.RidgeStyle === 1) return publish(null);
          var extra = data.skyExtraUrl(pos.coords.latitude, pos.coords.longitude);
          if (!extra) return publish(null);
          get(extra, function(more) {
            if (!current()) return;
            var layered = null;
            try {
              layered = data.layeredSky(skydata, more, elev.elevation[45]);
            } catch (err) {
              // A failed second batch leaves a verified classic profile usable.
            }
            publish(layered);
          });
        });
      });
    });
  }
  try {
    navigator.geolocation.getCurrentPosition(
        location, failed, {maximumAge: 300000, timeout: 20000, enableHighAccuracy: false});
  } catch (e) {
    failed();
  }
}
// Bridge requests stay on the phone's loopback interface.
var helperLink = helper.create(getBridge, send, setTimeout, clearTimeout, now, postBridge);
var nativeFavorites = favorites.create(Pebble, send);
Pebble.addEventListener('ready', function() {
  send(prefs);
  nativeFavorites.start(prefs);
  helperLink.reset(prefs, !!bridgeToken);
  update(false);
});
function pickKey(payload, name, num) {
  return payload[name] !== undefined ? payload[name] : payload[num];
}
Pebble.addEventListener('appmessage', function(e) {
  if (!e.payload) return;
  if (e.payload.Refresh || e.payload[10007]) update(false);
  // New keys are appended after the four native-favourite message keys.
  var favorite = pickKey(e.payload, 'FavRefresh', 10060);
  if (favorite === 1 || favorite === 2) nativeFavorites.wake(favorite === 2);
  var view = pickKey(e.payload, 'BridgeView', 10040);
  if (view === 0 || view === 1) helperLink.view(view);
  var power = pickKey(e.payload, 'WatchPower', 10053);
  if (typeof power === 'number') {
    var report = {battery: power, connected: true};
    var chg = pickKey(e.payload, 'WatchCharging', 10054);
    if (chg === 0 || chg === 1) report.charging = chg === 1;
    var steps = pickKey(e.payload, 'WatchSteps', 10055);
    if (typeof steps === 'number' && steps >= 0) report.steps = steps;
    var bpm = pickKey(e.payload, 'WatchBpm', 10056);
    if (typeof bpm === 'number' && bpm > 0) report.bpm = bpm;
    var page = pickKey(e.payload, 'WatchPage', 10057);
    if (typeof page === 'number' && page >= 0) report.page = page;
    helperLink.reportWatch(report);
  }
});
Pebble.addEventListener('configmessage', function(e) {
  var msg = e.data || {};
  if (msg.type === 'save' && msg.settings) {
    var next = settings(msg.settings);
    var nextToken = msg.bridgeToken === undefined ? bridgeToken : pairingToken(msg.bridgeToken);
    if (nextToken === null) {
      e.respond({error: 'Enter the 32-character pairing token shown by OmaTime Companion.'});
      return;
    }
    try {
      localStorage.setItem(key, JSON.stringify(Object.assign({bridgeToken: nextToken}, next)));
    } catch (err) {
      e.respond({error: 'Could not store settings'});
      return;
    }
    prefs = next;
    bridgeToken = nextToken;
    serial++;
    queue = [];
    busy = false;
    send(prefs);
    nativeFavorites.start(prefs);
    helperLink.reset(prefs, !!bridgeToken);
    update(true);
  }
  e.respond({settings: prefs, helper: helperLink.state(), bridgeTokenSaved: !!bridgeToken});
});
