// Native favourite readings. The phone owns provider selection and refresh.
// No Web requests, storage or provider action calls here.
var FIRST = 16, COUNT = 5;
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
function create(pebble, send) {
  var generation = 0, sub = null, children = [], active = [], signature = null, revision = 0;
  function close(handle) { try { if (handle && typeof handle.unsubscribe === 'function') handle.unsubscribe(); } catch(e) {} }
  function shutChildren() {
    revision++;
    var old = children; children = [];
    old.forEach(close);
  }
  function stop() {
    generation++;
    var old = sub; sub = null;
    close(old); shutChildren(); active = []; signature = null;
  }
  function publish(i, title, value, until) {
    // Strings contain only glyphs the watch can draw. No sensitive data is logged.
    send({FavIndex:i, FavLabel:display(title,8) || 'FAV '+(i+1),
          FavValue:display(value,22) || '--', FavUntil:until || 0});
  }
  function start(prefs) {
    stop();
    active = selected(prefs);
    if (!active.length) return;
    var epoch = generation;
    function clear() { active.forEach(function(i) { publish(i,'FAV '+(i+1),'',0); }); }
    clear();
    if (typeof pebble.subscribeToSource !== 'function') return;
    function failed() {
      if (generation !== epoch) return;
      shutChildren(); signature = null; clear();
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
      clear();
      var groups = [];
      choices.forEach(function(c) {
        if (!c.d) return;
        var g = groups.find(function(g) { return g.category === c.d.category && g.item === c.d.item; });
        if (!g) {
          g = {category:c.d.category, item:c.d.item, choices:[], properties:[]};
          groups.push(g);
        }
        g.choices.push(c);
        if (g.properties.indexOf(c.d.property) < 0) g.properties.push(c.d.property);
        if (c.d.category === 'finance' && c.d.item === 'stock' && g.properties.indexOf('ticker') < 0)
          g.properties.push('ticker');
      });
      groups.forEach(function(g) {
        function live() { return generation === epoch && revision === rev; }
        function error() {
          if (!live()) return;
          g.choices.forEach(function(c) { publish(c.i, c.lastLabel || label(c.d), '', 0); });
        }
        function update(data) {
          if (!live()) return;
          var instances = data && Array.isArray(data.instances) ? data.instances : [];
          var n = Math.floor(Date.now()/1000), valid = data && data.validUntilMs;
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
            publish(c.i, name, until > n ? value : '', until > n && value ? until : 0);
          });
        }
        try {
          var handle = pebble.subscribeToSource({category:g.category,item:g.item,properties:g.properties,
                                                   onData:update,onError:error});
          if (live()) children.push(handle); else close(handle);
        } catch(e) { error(); }
      });
    }
    try {
      var handle = pebble.subscribeToSource({category:'preferences',item:'complications',
                                              onData:preferences,onError:failed});
      if (generation === epoch) sub = handle; else close(handle);
    } catch(e) { failed(); }
  }
  return {start:start,stop:stop};
}
module.exports = {create:create,display:display,reading:reading,selected:selected};
