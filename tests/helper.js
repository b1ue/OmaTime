const assert=require('assert');
const h=require('../src/pkjs/helper');
const now=1800000000;
const fixture={version:1,helper_version:'2.0.0',theme:'Säule',cpu:42,cpu_age_s:2.1,cpu_window_s:15,cpu_source:'visible-process',cpu_status:'ok',
   ram:61,ram_age_s:5,disk:25,disk_age_s:2,battery:90,battery_age_s:9};
let p=h.packet(fixture,now);
assert.equal(p.SyncTheme,6);
assert.equal(p.Cpu,42);
assert.equal(p.CpuAt,now-3);
assert.equal(p.RamAt,now-5);
assert.equal(p.PhonePower,90);
p=h.packet({...fixture,cpu_age_s:31},now);
assert.equal(p.Cpu,-1);assert.equal(p.CpuAt,0);assert.equal(p.Ram,61);
p=h.packet({version:1,cpu:7,battery:56,theme:'IBM ANSI'},now);
assert.equal(p.CpuAt,now);assert.equal(p.SyncTheme,9);
assert.equal(h.usesMetrics({Comp1:16,Comp2:13,Comp3:4},6),true);
assert.equal(h.usesMetrics({Comp1:16,Comp2:3,Comp3:4},6),false);
assert.equal(h.usesMetrics({},4),true);
let jobs=[],requests=[],sent=[];
const link=h.create((url,cb,limit)=>requests.push({url,cb,limit}),x=>sent.push(x),
   (fn,ms)=>{let j={fn,ms};jobs.push(j);return j;},j=>{j.cancelled=true},()=>now);
const pending=()=>jobs.findLast(x=>!x.cancelled);
const last=()=>requests.at(-1);
link.reset({AutoTheme:0,Home:4});assert.equal(requests.length,0);
link.reset({AutoTheme:1,Home:0});assert.equal(requests.length,1);assert.equal(last().limit,3500);
last().cb(fixture);assert.equal(pending().ms,60000);
link.view(1);assert.equal(requests.length,2);last().cb(fixture);assert.equal(pending().ms,10000);
let n=sent.length;
pending().fn();last().cb(null);
assert.equal(pending().ms,5000);
assert.deepEqual(sent.at(-1),{BridgePulse:1}); // no clearing packet
pending().fn();last().cb(null);assert.equal(pending().ms,10000);
pending().fn();last().cb(fixture);assert.equal(pending().ms,10000);
assert.equal(sent.at(-1).Cpu,42);
link.view(0);assert.equal(pending().ms,60000);
link.view(1);let old=last();link.reset({AutoTheme:0,Home:0});n=sent.length;old.cb(fixture);
assert.equal(sent.length,n);assert.equal(link.state(),'Off');
link.reset({AutoTheme:1,Home:4});
last().cb({...fixture,cpu:null,cpu_age_s:null,cpu_status:'warming'});
assert.equal(pending().ms,4000);
pending().fn();last().cb(fixture);assert.equal(pending().ms,10000);

// 0.4.0: dynamic palette, charging, Scout note, Oma slots, location fallback, watch telemetry
const customPal=[192,234,227,242,252,223,209,193,250,222];
const v3={...fixture,helper_version:'3.0.0',theme:'lcars',palette:customPal,
  battery_charging:true,note:'  deploy done! ',
  location:{lat:35.02,lon:-81.89,age_s:5},
  slots:[{index:0,label:'NEXT',value:'14:00 Standup',ttl:300},
         {index:3,label:'AGENTS',value:'CODEX+AGY',ttl:90}]};
p=h.packet(v3,now);
assert.equal(p.SyncTheme,-1);
assert.deepEqual(p.SyncPalette,customPal);
assert.equal(p.PhoneCharging,1);
assert.equal(p.SyncNote,'DEPLOY DONE');
assert.equal(h.usesMetrics({Comp1:21,Comp2:0,Comp3:1},6),true);
assert.deepEqual(h.selectedOma({Order:1234567,Comp1:21,Comp2:24,Comp3:21}),[0,3]);
const sp=h.slotPackets(v3,now,[0,2,3]);
assert.equal(sp.length,3);
assert.equal(sp[0].OmaIndex,0);assert.equal(sp[0].OmaValue,'14:00 STANDUP');assert.equal(sp[0].OmaUntil,now+300);
assert.equal(sp[1].OmaIndex,2);assert.equal(sp[1].OmaValue,'--');assert.equal(sp[1].OmaUntil,0);
assert.equal(sp[2].OmaIndex,3);assert.equal(sp[2].OmaLabel,'AGENTS');assert.equal(sp[2].OmaValue,'CODEX+AGY');

let posted=[], tick=now;
const link2=h.create((url,cb,limit)=>requests.push({url,cb,limit}),x=>sent.push(x),
   (fn,ms)=>{let j={fn,ms};jobs.push(j);return j;},j=>{j.cancelled=true},()=>tick,
   (url,body,limit,done)=>posted.push({url,body,done}));
link2.reset({AutoTheme:1,Home:6,Order:1234567,Comp1:21,Comp2:0,Comp3:24});
let locationReply;
link2.findLocation(value => locationReply = value);
last().cb(fixture);
assert.equal(locationReply,undefined);
assert.equal(pending().ms,3000);
pending().fn();
last().cb({...v3, location:{...v3.location,age_s:599}});
assert(link2.state().includes('lcars (live palette)'));
assert.deepEqual(locationReply,{lat:35.02,lon:-81.89});
assert.deepEqual(link2.location(),{lat:35.02,lon:-81.89});
tick++;
assert.equal(link2.location(),null);

const watch = {battery:87,charging:false,steps:5000,bpm:72,page:6,connected:true};
link2.reportWatch(watch);
assert.equal(posted.length,1);
assert.deepEqual(posted[0].body,{battery:87,charging:false,page:6,connected:true,health_shared:false});
posted[0].done();
link2.reset({AutoTheme:1,ShareHealth:1,Home:6});
link2.reportWatch(watch);
assert.deepEqual(posted[1].body,{battery:87,charging:false,page:6,connected:true,
  health_shared:true,health:{steps:5000,bpm:72}});
link2.reportWatch({...watch,page:5}); // Would be queued behind the in-flight reading.
link2.reset({AutoTheme:0,ShareHealth:1,Home:6});
assert.equal(posted.length,2);
posted[1].done();
assert.deepEqual(posted[2].body,{health_shared:false});
console.log('Helper link: fast/slow visibility cadence, independent sample ages, warm-up, retry, opt-out, dynamic palette, Oma slots and watch telemetry passed.');

const catalog = require('../src/pkjs/catalog');
const all = catalog.selected({Order:7,Comp1:68,Comp2:70,Comp3:27});
assert.equal(all.length,43);
assert.deepEqual(catalog.selected({Order:7,Comp1:67,Comp2:69,Comp3:25}),[25,26,27,28,29,30,31,67]);
assert.deepEqual(h.selectedOma({Order:7,Comp1:72,Comp2:69,Comp3:24}),[0,1,2,3]);
assert(h.usesMetrics({Comp1:69,Comp2:0,Comp3:4},6));
assert.deepEqual(catalog.selected({Order:12345,Comp1:68}),[]);
const catalogPackets = [];
let catalogTime = 1000;
const emit = require('../src/pkjs/outbox').create({
  sendAppMessage(p, ok) { catalogPackets.push(p.OmaCatalog); ok(); }
},setTimeout,clearTimeout,()=>catalogTime).send;
const reply = {catalog:[{id:25,label:'BAT TEMP',value:'31°C',until:1100},
                        {id:30,label:'HEALTH',value:'GOOD',until:999}]};
catalog.publish(emit,reply,all,catalogTime);
assert.deepEqual(catalogPackets.map(p=>p.length),[16*35,16*35,11*35]);
const [first] = catalogPackets;
assert.deepEqual(first.slice(0,5),[25,76,4,0,0]);
assert.equal(Buffer.from(first.slice(5,13)).toString(),'BAT TEMP');
assert.equal(Buffer.from(first.slice(13,35)).toString().replace(/\x00+$/,''),'31*C');
assert.deepEqual(first.slice(5*35,5*35+5),[30,0,0,0,0]);
catalogTime = 1010;
catalog.publish(emit,reply,all,catalogTime);
assert.equal(catalogPackets.length,3);
catalogTime = 1020;
catalog.publish(emit,{catalog:[]},all,catalogTime);
assert.deepEqual(catalogPackets[3].slice(0,5),[25,0,0,0,0]);
console.log('Catalog ranges, grouping, batched payload and expiry passed.');
