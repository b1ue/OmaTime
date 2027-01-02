// Run with Node. No Pebble installation or network required.
const assert = require('assert'), fs = require('fs'), vm = require('vm');
const data = require('../src/pkjs/data');
const [wx, topo] = data.urls(35, -82);
const coords = new URL(topo).searchParams;
assert.equal(coords.get('latitude').split(',').length, 91);
assert.equal(coords.get('longitude').split(',')[45], '-82.0000');
assert.equal(coords.get('latitude').split(',')[45], '35.0000');
assert(data.urls(90, 180)[1] === null);
assert.throws(() => data.urls(null, 2));
assert.throws(() => data.grid({elevation: Array(91).fill(null)}));
assert.throws(() => data.grid({elevation: [1, 2]}));
assert.throws(() => data.weather({current: {}}, 0));
let values = Array.from({length: 91}, (_, i) => i - 50);
let packet = Buffer.from(data.grid({elevation: values}));
for (let i = 0; i < 91; i++) assert.equal(packet.readInt16LE(2 * i), values[i]);
const weather = {
  current: {time: 100, temperature_2m: -7.7, weather_code: 0},
  daily: {sunrise: [10, 111], sunset: [95]}
};
const handlers = {}, out = [], storage = {};
const pairingFixture = 'T'.repeat(32), transfers = [];
let requests = [], mode = 0, hits = 0, pending, pendingHelper, holdMessage;
class TestXHR {
  open(method, url) {
    this.method = method;
    this.url = url;
    this.headers = {};
  }
  setRequestHeader(name, value) {
    this.headers[name] = value;
  }
  send() {
    transfers.push({url:this.url, method:this.method, authorization:this.headers.Authorization});
    requests.push(this.url);
    this.status = mode === 1 || (mode === 2 && this.url === topo) || (mode === 5 && this.url === data.skyExtraUrl(35, -82)) ? 503 : 200;
    if (mode === 7 && this.url.includes('127.0.0.1')) this.status = 401;
    this.responseText = JSON.stringify(
        this.url === wx       ? weather :
            this.url === topo ? {elevation: values} :
            (this.url === data.skyUrl(35, -82) || this.url === data.skyExtraUrl(35, -82)) ?
                                {elevation: Array.from({length: 99}, (_, i) => 100 + i)} :
                                {version: 1, theme: 'Säule', cpu: 22, battery: 75,
                                 location: {lat: 35, lon: -82, age_s: 10}});
    if (this.url.includes('127.0.0.1') && mode === 6) {
      pendingHelper = () => this.onload();
      return;
    }
    if (mode === 3) {
      pending = () => this.onload();
      return;
    }
    this.onload();
  }
}
vm.runInNewContext(fs.readFileSync(__dirname + '/../src/pkjs/index.js', 'utf8'), {
  require: k => require('../src/pkjs/' + k),
  localStorage: {getItem: k => storage[k], setItem: (k, v) => storage[k] = v},
  Pebble: {
    addEventListener: (name, fn) => handlers[name] = fn,
    sendAppMessage: (m, ok, fail) => {
      out.push(m);
      if (holdMessage) return holdMessage(ok, fail);
      ok();
    }
  },
  navigator: {
    geolocation: {
      getCurrentPosition: (ok, fail) => {
        hits++;
        if (mode === 4 || mode === 6)
          fail();
        else
          ok({coords: {latitude: 35, longitude: -82}});
      }
    }
  },
  XMLHttpRequest: TestXHR,
  setTimeout: () => 1,
  clearTimeout: () => {}
});
handlers.ready();
assert.equal(hits, 0);
function save(live, ridgeStyle = 0) {
  let r;
  handlers.configmessage({
    data: {type: 'save', settings: {Theme: 3, Home: 1, Live: live, Delay: 15, Colon: 0, RidgeStyle: ridgeStyle}},
    respond: v => r = v
  });
  assert.equal(r.settings.Theme, 3);
}
save(1);
assert.deepEqual(requests, [wx, topo, data.skyUrl(35, -82), data.skyExtraUrl(35, -82)]);
assert.equal(out.at(-1).Status, 1);
assert.equal(out.at(-4).Temp, -77);
assert.equal(out.at(-4).Weather, 1);
assert.equal(out.at(-3).Grid.length, 182);
assert.equal(out.at(-2).Ridge.length, 66);
assert.equal(out.at(-2).RidgeLayers.length, 99);
handlers.appmessage({payload: {Refresh: 1}});
assert.equal(hits, 1);
requests = [];
save(1, 1);
assert.deepEqual(requests, [wx, topo, data.skyUrl(35, -82)]);
assert.equal(out.at(-2).Ridge.length, 66);
assert.equal(out.at(-2).RidgeLayers, undefined);
assert.equal(out.at(-1).Status, 1);
mode = 5;
requests = [];
save(1);
assert.deepEqual(requests, [wx, topo, data.skyUrl(35, -82), data.skyExtraUrl(35, -82)]);
assert.equal(out.at(-2).Ridge.length, 66);
assert.equal(out.at(-2).RidgeLayers, undefined);
assert.equal(out.at(-1).Status, 5);
mode = 1;
save(1);
assert.equal(out.at(-1).Status, 3);
mode = 2;
save(1);
assert.equal(out.at(-1).Status, 4);
mode = 4;
save(1);
assert.equal(out.at(-1).Status, 2);
mode = 3;
save(1);
save(0);
const count = out.length;
pending();
assert.equal(out.length, count);
assert.equal(out.at(-1).Live, 0);
console.log('Settings, data validation, offline mode, deduplication, errors and opt-out passed.');

// The same numeric theme IDs must survive editing, storage and AppMessage transport.
const html = fs.readFileSync(__dirname + '/../config.html', 'utf8');
const list = html.match(/<select id="Theme">([\s\S]*?)<\/select>/)[1];
const options = Array.from(list.matchAll(/value="(\d+)">([^<]+)/g));
assert.deepEqual(options.map(m => m[2]), [
  'Tokyo Night', 'Gruvbox', 'Hackerman', 'Retro 82', 'Catppuccin', 'Vantablack', 'Säule',
  'Everforest', 'Dot Matrix', 'IBM ANSI', 'Nord', 'Kanagawa', 'Rosé Pine Dawn', 'Ristretto',
  'Jade Horse', 'Miasma'
]);
const strips = html.match(/var colors=\[([^\]]+)\]/)[1].split(',');
assert.equal(strips.length, options.length);
options.forEach(([_, id], i) => {
  assert.equal(Number(id), i);
  handlers.configmessage({
    data: {type: 'save', settings: {Theme: i}},
    respond: r => assert.equal(r.settings.Theme, i)
  });
  handlers.configmessage({data: {type: 'get'}, respond: r => assert.equal(r.settings.Theme, i)});
  assert.equal(JSON.parse(storage['omatime-settings-v1']).Theme, i);
  assert.equal(out.at(-1).Theme, i);
});
for (const invalid of [-1, 16, 1.5, '8']) {
  handlers.configmessage({
    data: {type: 'save', settings: {Theme: invalid}},
    respond: r => assert.equal(r.settings.Theme, 0)
  });
}
console.log('All sixteen theme options and fallback checks passed.');
mode = 0;
function saveConfig(settings, bridgeToken) {
  let reply;
  handlers.configmessage({data: {type: 'save', settings, bridgeToken}, respond: r => reply = r});
  return reply;
}
function configure(settings, bridgeToken) {
  return saveConfig(settings, bridgeToken).settings;
}
requests = [];
assert.match(saveConfig({AutoTheme:1}).helper, /Enter the pairing token/);
assert.equal(requests.length, 0);
assert.match(saveConfig({AutoTheme:1}, 'short').error, /32-character/);
let pref = configure({Order: 351, Home: 1, AutoTheme: 1, Note: '  Meet @ 4:00  '}, pairingFixture);
assert.equal(pref.Home, 2);
assert.equal(pref.Order, 351);
assert.equal(pref.Note, 'MEET @ 4:00');
assert.equal(out.at(-1).SyncTheme, 6);
assert.equal(out.at(-1).PhonePower, 75);
assert.equal(out.at(-1).Ram, -1);
assert.equal(configure({Order: 3423}).Order, 12345);
assert.equal(configure({Order: 40}).Order, 12345);
mode = 1;
configure({AutoTheme: 1, Theme: 9});
assert.equal(out.at(-1).Theme, 9); // transient failure preserves last valid theme/metrics
assert.equal(
    data.weather(
            {
              ...weather,
              hourly: {
                time: [1, 3700, 7300, 10900, 14500],
                precipitation_probability: [100, 12, 41, 10, 99]
              }
            },
            100)
        .Rain,
    41);
assert.throws(() => data.sky({elevation: Array(99).fill(null)}, 42));
assert.equal(data.sky({elevation: Array(99).fill(60)}, 60).length, 66);
console.log('Workspace order, Scout briefing, helper fallback and profile checks passed.');
const flat = data.sky({elevation: Array(99).fill(60)}, 60);
const range = xs => Math.max(...xs) - Math.min(...xs);
assert.equal(range(flat.slice(0,33)),0);
assert.equal(range(flat.slice(33)),0);
const hills = data.sky(require('./horizon_sample.json'),256);
assert(hills.every(n => Number.isInteger(n) && n >= 108 && n <= 200));
assert(range(hills.slice(0,33)) >= 6);
assert(range(hills.slice(33)) >= 20);
assert.notDeepEqual(hills,flat);
console.log('Real rolling-terrain fixture, flat-land and projection bounds passed.');

let six = configure({Order: 612345, Home: 5, Theme: 8});
assert.equal(six.Order, 612345);
assert.equal(six.Home, 5);
assert.equal(configure({Order: 6, Home: 5}).Order, 6);
assert.equal(configure({Order: 123456, Home: 5}).Home, 5);
assert.equal(configure({Order: 12345, Home: 5}).Home, 0);
assert.equal(configure({Order: 1234566}).Order, 12345);
assert.equal(configure({}).Order, 12345); // Health is opt-in.
console.log('Six-page settings, opt-in, and legacy order checks passed.');

assert.equal(configure({RidgeStyle:1}).RidgeStyle,1);
assert.equal(configure({RidgeStyle:2}).RidgeStyle,0);
assert.equal(configure({}).RidgeStyle,0);
const extra = new URL(data.skyExtraUrl(35,-82)).searchParams;
assert.equal(extra.get('latitude').split(',').length,99);
assert.notEqual(extra.get('latitude'),new URL(data.skyUrl(35,-82)).searchParams.get('latitude'));
const flatElevation = {elevation:Array(99).fill(60)};
const layeredFlat = data.layeredSky(flatElevation,flatElevation,60);
for(let i=0;i<3;i++)assert.equal(range(layeredFlat.slice(i*33,(i+1)*33)),0);
assert.throws(()=>data.layeredSky(flatElevation,null,60));
assert.throws(()=>data.layeredSky(flatElevation,{elevation:Array(99).fill(null)},60));
assert.throws(()=>data.layeredSky(flatElevation,flatElevation,null));
for(const name of ['rolling','valley','flat']){
  const f=require('./terrain/'+name+'.json');
  const y=data.layeredSky(f.base,f.extra,f.grid.elevation[45]);
  assert.equal(y.length,99);
  assert(y.every(n=>Number.isInteger(n)&&n>=108&&n<=200));
  if(name==='rolling')assert(y.slice(0,33).filter((n,i)=>n<y[66+i]).length>16);
}
console.log('Layered sampling, Classic fallback, projection bounds and terrain fixtures passed.');

const seven = configure({Order:7654321,Home:6,Comp1:15,Comp2:3,Comp3:11});
assert.equal(seven.Order,7654321);
assert.equal(seven.Home,6);
assert.equal(out.at(-1).Comp1,15);
assert.equal(out.at(-1).Comp2,3);
assert.equal(out.at(-1).Comp3,11);
handlers.configmessage({data:{type:'get'}, respond:r=>assert.equal(r.settings.Comp3,11)});
assert.equal(configure({Order:7,Home:6}).Order,7);
assert.equal(configure({Order:1234567,Home:6}).Home,6);
assert.equal(configure({Order:12345677}).Order,12345);
assert.equal(configure({Order:8}).Order,12345);
const bad = configure({Comp1:-1,Comp2:74,Comp3:0.5});
assert.deepEqual([bad.Comp1,bad.Comp2,bad.Comp3],[0,1,2]);
assert.equal(configure({}).Order,12345);
console.log('Seven-page settings, complication IDs and persistence passed.');

const omaComps = configure({Order:7,Home:6,Comp1:21,Comp2:22,Comp3:24});
assert.deepEqual([omaComps.Comp1,omaComps.Comp2,omaComps.Comp3],[21,22,24]);
const catalogComps = configure({Order:7,Home:6,Comp1:25,Comp2:68,Comp3:73});
assert.deepEqual([catalogComps.Comp1,catalogComps.Comp2,catalogComps.Comp3],[25,68,73]);
console.log('Omalauncher fixed and rotation IDs passed.');

const native = configure({Order:7,Home:6,Comp1:16,Comp2:20,Comp3:19});
assert.deepEqual([native.Comp1,native.Comp2,native.Comp3],[16,20,19]);
// Older hosts without the plugin API still save the choices and send unavailable packets.
assert.equal(out.at(-1).FavValue,'--');
assert.equal(out.at(-1).FavIndex,4);
console.log('Native favorite settings and graceful legacy-host fallback passed.');

requests = [];
mode = 6;
assert.equal(configure({AutoTheme:1, Live:1}).ShareHealth,0);
assert.deepEqual(requests,['http://127.0.0.1:17421/omatime/v1']);
pendingHelper();
assert.deepEqual(requests.slice(1),[wx, topo, data.skyUrl(35,-82), data.skyExtraUrl(35,-82)]);
assert.equal(out.at(-1).Status,1);
mode = 0;
assert.equal(configure({AutoTheme:1, ShareHealth:1}).ShareHealth,1);
handlers.appmessage({payload:{WatchPower:85, WatchPage:4}});
assert.equal(transfers.at(-1).method,'POST');
assert.equal(configure({AutoTheme:0, ShareHealth:1}).ShareHealth,0);
mode = 7;
assert.match(saveConfig({AutoTheme:1}).helper, /Pairing token rejected/);
assert.equal(saveConfig({AutoTheme:1}, '').bridgeTokenSaved,false);
assert(transfers.filter(r => r.url.includes('127.0.0.1')).every(r => r.authorization === 'Bearer ' + pairingFixture));
assert(transfers.filter(r => r.url.includes('open-meteo.com')).every(r => r.authorization === undefined));
handlers.configmessage({data:{type:'get'}, respond:r => {
  assert.equal(r.bridgeTokenSaved,false);
  assert.equal(r.bridgeToken,undefined);
  assert.equal(r.settings.bridgeToken,undefined);
}});
assert(out.every(packet => packet.bridgeToken === undefined));
console.log('Weather waits for a bridge fix after geolocation denial; health sharing has its own opt-in.');
console.log('Pairing token gates loopback reads and writes and stays out of weather and watch messages.');

// A reconnect invalidates pre-disconnect GETs, even with an unchanged view.
// It is a separate event from the normal minute tick and page entry.
const keyList = require('../package.json').pebble.messageKeys;
assert.equal(keyList.indexOf('Reconnect') + 10000,10062);
mode = 6;
configure({AutoTheme:1,Home:6,Order:7,Comp1:21,Comp2:22,Comp3:16},pairingFixture);
const oldHelper = pendingHelper;
const previous = out.length;
requests = [];
handlers.appmessage({payload:{10062:1,10040:1,10060:2}});
assert.equal(requests.length,1);
assert.equal(out.length,previous+1);
assert.equal(out.at(-1).FavState,5); // no source, restored even without plugin support
oldHelper();
assert.equal(out.length,previous+1);
pendingHelper();
assert.equal(out.length,previous+4);
assert.equal(out.at(-3).SyncTheme,6);
assert.equal(out.at(-2).OmaIndex,0);
assert.equal(out.at(-1).OmaIndex,1);
handlers.appmessage({payload:{BridgeView:1,FavRefresh:2}});
assert.equal(requests.length,1);
assert.equal(out.length,previous+4);
handlers.appmessage({payload:{Reconnect:1,BridgeView:1}});
assert.equal(requests.length,2);
pendingHelper();
assert.equal(out.length,previous+8);

mode = 3;
configure({Live:1});
const oldWeather = pending;
mode = 0;
const beforeRejoin = out.length;
handlers.appmessage({payload:{Reconnect:1,Refresh:1}});
assert.equal(out.length,beforeRejoin+4);
assert.equal(out.at(-1).Status,1);
oldWeather();
assert.equal(out.length,beforeRejoin+4);
const refreshed = hits;
handlers.appmessage({payload:{Reconnect:1,Refresh:1}});
assert.equal(hits,refreshed); // the completed request is still rate limited
console.log('Reconnection refreshes the active view, ignores old requests and preserves weather throttling.');


// A settings save while offline must survive a reconnect. The new settings
// precede the fresh snapshot, and the abandoned callback cannot restart a retry.
let oldFailure;
holdMessage = (ok,fail) => { oldFailure = fail; };
configure({AutoTheme:1,Theme:8,Order:7,Home:6,Comp1:21});
const beforeReset = out.length;
holdMessage = null;
handlers.appmessage({payload:{Reconnect:1,BridgeView:1}});
assert.equal(out[beforeReset].Theme,8);
assert.equal(out[beforeReset+1].SyncTheme,6);
assert.equal(out[beforeReset+2].OmaIndex,0);
oldFailure();
assert.equal(out.length,beforeReset+3);
console.log('A pending settings save survives a reset without stale telemetry or retries.');
