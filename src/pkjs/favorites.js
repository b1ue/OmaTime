// Native favourite readings. The phone owns provider selection and refresh.
// No Web requests, storage or provider action calls here.
var FIRST = 16, COUNT = 5;
var WAIT = 0, READY = 1, ALLOW = 2, EMPTY = 3, STALE = 4, UNAVAILABLE = 5, NOT_SET = 6;
var RETRY_SECONDS = 45;
function display(text, max) {
  if (typeof text !== 'string') return '';
  text = text.replace(/\u2212|\u2013|\u2014/g, '-')
             .replace(/\u00b0/g, '*')
             .replace(/\u00a3/g, 'GBP ')
             .replace(/\u20ac/g, 'EUR ')
             .replace(/\u00a5/g, 'JPY ')
             .replace(/\u2026/g, '...')
             .replace(/\u00b5/g, 'U');
  if (typeof text.normalize === 'function') text = text.normalize('NFKD').replace(/[\u0300-\u036f]/g, '');
  text = text.toUpperCase().replace(/\s+/g, ' ').replace(/[^A-Z0-9 :%@>*.\/+$?!^-]/g, '?').trim();
  return text.length > max ? text.slice(0, max-3).trim() + '...' : text;
}
function short(p) {
  return p && p.shortText && typeof p.shortText.text === 'string' ? p.shortText.text : '';
}
function number(p) {
  return p && p.numericValue && typeof p.numericValue.value === 'number' ? p.numericValue.value : NaN;
}
function reading(prop) {
  if (!prop) return '';
  var t = short(prop);
  if (t.trim()) return t;
  if (prop.longText && typeof prop.longText.text === 'string' && prop.longText.text.trim())
    return prop.longText.text;
  var v = number(prop);
  if (isFinite(v)) {
    var s = String(v);
    if (s.length > 15) s = v.toPrecision(7);
    return s + (typeof prop.numericValue.unit === 'string' ? ' ' + prop.numericValue.unit : '');
  }
  if (prop.boolean && typeof prop.boolean.value === 'boolean') return prop.boolean.value ? 'ON' : 'OFF';
  if (prop.timestamp && typeof prop.timestamp.value === 'number' && isFinite(prop.timestamp.value)) {
    var d = new Date(prop.timestamp.value*1000), today = new Date();
    if (!isFinite(d.getTime())) return '';
    function pad(n) { return ('0'+n).slice(-2); }
    var clock = pad(d.getHours())+':'+pad(d.getMinutes());
    return d.toDateString() === today.toDateString() ? clock : pad(d.getMonth()+1)+'/'+pad(d.getDate())+' '+clock;
  }
  return ''; // Image/icon/series alone cannot be represented by terminal text.
}
function descriptor(instance) {
  var p = instance && instance.properties;
  if (!p) return null;
  var category = short(p.category), item = short(p.item), property = short(p.property), index = number(p.index);
  if (!category || !item || !property || !isFinite(index) || index < 0 || index !== Math.floor(index) || index >= 200)
    return null;
  return {category:category, item:item, property:property, index:index};
}
function label(d, instance) {
  var p = instance && instance.properties || {};
  if (d.category === 'finance' && d.item === 'stock') {
    var ticker = short(p.ticker) || (instance && instance.instanceId) || '';
    if (d.property === 'ticker' || d.property === 'name') return d.property;
    if (ticker && d.property === 'price') return ticker;
    if (ticker && d.property === 'day_change') return ticker + ' CHG';
    if (ticker && d.property === 'day_change_percent') return ticker + ' %';
  }
  var known = {battery_level:'BATTERY', temperature:'TEMP', precipitation:'RAIN', condition:'WEATHER',
               day_change_percent:'CHANGE %', day_change:'CHANGE'};
  return known[d.property] || d.property.replace(/[_-]+/g, ' ');
}
function selected(prefs) {
  if (String(prefs.Order).indexOf('7') < 0) return [];
  var ids = [];
  ['Comp1','Comp2','Comp3'].forEach(function(k) {
    var i = prefs[k]-FIRST;
    if (i >= 0 && i < COUNT && ids.indexOf(i) < 0) ids.push(i);
  });
  return ids.sort();
}
function create(pebble, send, clock) {
  var now = clock || function() { return Math.floor(Date.now()/1000); };
  var generation = 0, sub = null, groups = [], active = [], signature = null, revision = 0;
  var wakeCurrent = null, latest = [];
  function close(handle) { try { if (handle && typeof handle.unsubscribe === 'function') handle.unsubscribe(); } catch(e) {} }
  function shutChildren() {
    revision++;
    var old = groups; groups = [];
    old.forEach(function(g) { close(g.handle); });
  }
  function stop() {
    generation++;
    var old = sub; sub = null;
    close(old); shutChildren(); active = []; latest = []; signature = null; wakeCurrent = null;
  }
  function publish(i, title, value, until, state) {
    // Strings contain only glyphs the watch can draw. No sensitive data is logged.
    latest[i] = {FavIndex:i, FavLabel:display(title,8) || 'FAV '+(i+1),
                 FavValue:display(value,22) || '--', FavUntil:until || 0, FavState:state};
    send(latest[i]);
  }
  function start(prefs) {
    stop();
    active = selected(prefs);
    if (!active.length) return;
    var epoch = generation;
    function clear(state) { active.forEach(function(i) { publish(i,'FAV '+(i+1),'',0,state); }); }
    if (typeof pebble.subscribeToSource !== 'function') {
      clear(UNAVAILABLE);
      return;
    }
    clear(WAIT);
    var prefsAttempt = 0, prefsRun = 0, prefsState = WAIT;

    function put(c, value, until, state) {
      c.until = until;
      c.state = state;
      publish(c.i, c.lastLabel || label(c.d), value, until, state);
    }
    function preferences(data) {
      if (generation !== epoch) return;
      var instances = data && Array.isArray(data.instances) ? data.instances : [];
      var choices = active.map(function(i) { return {i:i, d:descriptor(instances[i])}; });
      var next = JSON.stringify(choices);
      if (signature === next) return;
      signature = next;
      shutChildren();
      var rev = revision;
      choices.forEach(function(c) {
        if (!c.d) {
          publish(c.i, 'FAV '+(c.i+1), '', 0, NOT_SET);
          return;
        }
        var g = groups.find(function(g) { return g.category === c.d.category && g.item === c.d.item; });
        if (!g) {
          g = {category:c.d.category, item:c.d.item, choices:[], properties:[], run:0};
          groups.push(g);
        }
        put(c,'',0,WAIT);
        g.choices.push(c);
        if (g.properties.indexOf(c.d.property) < 0) g.properties.push(c.d.property);
        if (c.d.category === 'finance' && c.d.item === 'stock' && g.properties.indexOf('ticker') < 0)
          g.properties.push('ticker');
      });
      groups.forEach(function(g) {
        function subscribe() {
          g.attempt = now();
          var run = ++g.run;
          close(g.handle);
          g.handle = null;
          function live() { return generation === epoch && revision === rev && g.run === run; }
          function error(err) {
            if (!live()) return;
            var code = err && err.code;
            var status = code === 'PLUGIN_UNAVAILABLE' || code === 'INVALID_REQUEST' ? UNAVAILABLE : WAIT;
            var n = now();
            g.choices.forEach(function(c) {
              // A transient provider error leaves a still-valid reading on the watch.
              if (code === 'PERMISSION_DENIED') put(c,'',0,ALLOW);
              else if (c.state !== ALLOW && c.until <= n)
                put(c,'',0,(c.until || c.state === STALE) ? STALE : status);
            });
          }
          function update(data) {
            if (!live()) return;
            var instances = data && Array.isArray(data.instances) ? data.instances : [];
            var n = now(), valid = data && data.validUntilMs;
            var until = typeof valid === 'number' && isFinite(valid) ? Math.floor(valid/1000) : n+300;
            until = Math.min(until, n+86400, 2147483647);
            g.choices.forEach(function(c) {
              var instance = instances[c.d.index];
              var p = instance && instance.properties;
              // Use the instance selected by the preference at first successful read,
              // then keep a stock ticker stable during temporary gaps in quote data.
              // If a provider has no stable ID, follow the documented index.
              if (c.instanceId !== undefined) {
                instance = instances.find(function(x) { return x && x.instanceId === c.instanceId; });
                p = instance && instance.properties;
              } else if (c.d.category === 'finance' && c.d.item === 'stock' && p &&
                         instance.instanceId !== undefined && reading(p[c.d.property])) {
                c.instanceId = instance.instanceId;
              }
              var value = p && reading(p[c.d.property]);
              if (typeof value !== 'string') value = '';
              var name = instance ? label(c.d,instance) : c.lastLabel || label(c.d);
              c.lastLabel = name;
              if (until <= n) {
                if (c.until <= n) put(c,'',0,STALE);
              } else if (value) {
                put(c,value,until,READY);
              } else if (c.until <= n) {
                put(c,'',0,EMPTY);
              }
            });
          }
          try {
            var handle = pebble.subscribeToSource({category:g.category,item:g.item,properties:g.properties,
                                                     onData:update,onError:error});
            if (live()) g.handle = handle; else close(handle);
          } catch(e) { error(e); }
        }
        g.subscribe = subscribe;
        subscribe();
      });
    }
    function subscribePreferences() {
      prefsAttempt = now();
      var run = ++prefsRun;
      close(sub);
      sub = null;
      function live() { return generation === epoch && prefsRun === run; }
      function failed(err) {
        if (!live()) return;
        var code = err && err.code;
        prefsState = code === 'PERMISSION_DENIED' ? ALLOW :
            code === 'PLUGIN_UNAVAILABLE' ? UNAVAILABLE : WAIT;
        if (prefsState === ALLOW) {
          shutChildren();
          signature = null;
          clear(ALLOW);
        } else if (signature === null) {
          clear(prefsState);
        }
      }
      try {
        var handle = pebble.subscribeToSource({category:'preferences',item:'complications',
          onData:function(data) {
            if (!live()) return;
            prefsState = READY;
            preferences(data);
          },
          onError:failed});
        if (live()) sub = handle; else close(handle);
      } catch(e) { failed(); }
    }
    wakeCurrent = function() {
      var n = now();
      if (prefsState !== ALLOW && prefsState !== READY && n - prefsAttempt >= RETRY_SECONDS) {
        subscribePreferences();
      }
      groups.forEach(function(g) {
        if (n - g.attempt < RETRY_SECONDS) return;
        var needsData = g.choices.some(function(c) {
          return c.state !== ALLOW && c.until <= n;
        });
        if (needsData) g.subscribe();
      });
    };
    subscribePreferences();
  }
  function wake(replay) {
    // Restore missing/permission states too, even on hosts without plugins.
    if (replay) latest.forEach(function(m) {
      if (m.FavUntil && m.FavUntil <= now()) publish(m.FavIndex, m.FavLabel, '', 0, STALE);
      else send(m);
    });
    if (wakeCurrent) wakeCurrent();
  }
  return {start:start,stop:stop,wake:wake};
}
module.exports = {create:create,display:display,reading:reading,selected:selected};
