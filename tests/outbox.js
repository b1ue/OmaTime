// Deterministic Bluetooth tests. No watch or wall-clock delays required.
const assert = require('assert');
const outbox = require('../src/pkjs/outbox');
const helper = require('../src/pkjs/helper');
const catalog = require('../src/pkjs/catalog');
let t = 1800000000;
const now = () => t;
const sent = [], timers = [];
function timer(fn, ms) {
  const item = {fn, ms};
  timers.push(item);
  return item;
}
function cancel(item) { item.cancelled = true; }
const radio = outbox.create({
  sendAppMessage(msg, ok, fail) { sent.push({msg,ok,fail}); }
}, timer, cancel, now);
const last = () => sent.at(-1);
const slot = (value, ttl = 90) => ({
  OmaIndex:0, OmaLabel:'NEXT', OmaValue:value, OmaUntil:ttl ? t+ttl : 0
});
const favorite = (value, ttl) => ({
  FavIndex:0, FavLabel:'STEPS', FavValue:value, FavUntil:t+ttl, FavState:1
});

// The acknowledgement, not the enqueue, establishes the watch's state.
radio.send(slot('A'));
radio.send(slot('B'));
radio.send(slot('A'));
last().ok();
assert.equal(sent.length,1);
radio.send(slot('B'));
radio.send(slot('A'));
last().fail();
assert.equal(timers.at(-1).ms,1200);
timers.at(-1).fn();
assert.equal(last().msg.OmaValue,'A');
last().ok();
t += 10;
radio.send(slot('A'));
assert.equal(sent.length,3);
radio.send(slot('A',30)); // shorter expiry, even with the same value
assert.equal(sent.length,4);
last().ok();
t += 10;
radio.send(slot('A'));
assert.equal(sent.length,5);
last().ok();
radio.send(slot('--',0));
assert.equal(last().msg.OmaUntil,0);
last().ok();
radio.send(favorite('10',120));
last().ok();
radio.send(favorite('10',120));
assert.equal(sent.length,7);
radio.send(favorite('10',180)); // providers need not repeat an extension
assert.equal(sent.length,8);
last().ok();

// Nothing queued during a long outage should grow with the number of polls.
radio.send({SyncAt:t,Cpu:1,CpuAt:t});
const blocked = last();
const count = sent.length;
for (let i = 0; i < 100; ++i) {
  radio.send({SyncAt:t,Cpu:i,CpuAt:t});
  radio.send(slot(String(i)));
  radio.send(favorite(String(i),5));
}
const item = (id,value) => ({id,label:'TEST',value,until:t+90});
catalog.publish(radio.send,{catalog:[item(25,'OLD'),item(26,'KEEP')]},[25,26],t);
catalog.publish(radio.send,{catalog:[item(25,'NEW')]},[25],t);
catalog.publish(radio.send,{catalog:[{...item(27,'EXPIRED'),until:t+2}]},[27],t);
t += 6;
blocked.ok();
assert.equal(last().msg.Cpu,99);
last().ok();
assert.equal(last().msg.OmaValue,'99');
last().ok();
const batch = last().msg.OmaCatalog;
assert.equal(batch.length,70);
assert.equal(Buffer.from(batch.slice(13,16)).toString(),'NEW');
assert.equal(Buffer.from(batch.slice(48,52)).toString(),'KEEP');
last().ok();
assert.equal(sent.length,count+3);

// The newest data replaces failed batches too, including individual clears.
catalog.publish(radio.send,{catalog:[item(25,'CHANGE'),item(26,'CHANGED')]},[25,26],t);
last().fail();
catalog.publish(radio.send,{catalog:[]},[25],t);
timers.at(-1).fn();
const retry = last().msg.OmaCatalog;
assert.equal(retry.length,70);
assert.equal(retry[35],26);
assert.deepEqual(retry.slice(0,5),[25,0,0,0,0]);
last().ok();

radio.send({Order:7});
for (const delay of [1200,2400,3600,30000,60000,120000,240000,300000,300000]) {
  last().fail();
  assert.equal(timers.at(-1).ms,delay);
  timers.at(-1).fn();
}
const before = last();
radio.send(slot('OLD'));
assert(radio.reset().settings);
radio.send(slot('NEW'));
before.fail();
before.ok();
assert.equal(last().msg.OmaValue,'NEW');
last().fail();
radio.reset();
assert(timers.at(-1).cancelled);

// Repeated samples with a fresh timestamp need a heartbeat and TTL renewals,
// but a changed theme, note or charging state cannot wait for either.
radio.send({SyncAt:t,SyncTheme:1});
last().ok();
const heartbeat = sent.length;
t += 59;
radio.send({SyncAt:t,SyncTheme:1});
assert.equal(sent.length,heartbeat);
t++;
radio.send({SyncAt:t,SyncTheme:1});
assert.equal(sent.length,heartbeat+1);
last().ok();
const changed = {SyncAt:t, SyncTheme:-1, SyncPalette:[192,193]};
for (const patch of [{},{SyncPalette:[192,194]},{PhoneCharging:1},{SyncNote:'TEST'}]) {
  const n = sent.length;
  radio.send(Object.assign({},changed,patch));
  Object.assign(changed,patch);
  assert.equal(sent.length,n+1);
  last().ok();
}

// Six 10-second polls of an unchanged helper with fresh CPU samples.
const packets = [];
const quick = outbox.create({
  sendAppMessage(msg, ok) { packets.push(msg); ok(); }
}, timer, cancel, now);
const snapshot = {version:1,theme:'nord',cpu:40,battery:60,ram:20,disk:10,
  slots:[{index:0,value:'MEETING',ttl:300},{index:1,value:'MUSIC',ttl:90},
         {index:2,value:'07:00',ttl:300}]};
const link = helper.create((url,cb)=>cb(snapshot), quick.send, timer, cancel, now);
link.reset({AutoTheme:1,Home:6,Order:7,Comp1:21,Comp2:22,Comp3:23});
for (let i=1; i<6; i++) {
  assert.equal(timers.at(-1).ms,10000);
  t += 10;
  timers.at(-1).fn();
}
assert.equal(packets.length,6);
assert.deepEqual(packets.filter(m=>m.SyncAt).map(m=>t-m.CpuAt),[50,30,10]);
snapshot.cpu = 41;
snapshot.slots[1].value = 'OTHER';
t += 10;
timers.at(-1).fn();
assert.equal(packets.length,8);
assert.equal(packets[6].Cpu,41);
assert.equal(packets[7].OmaValue,'OTHER');
console.log('Outbox passed coalescing, retry, reset, expiry, batch and heartbeat checks.');
console.log('Stable fixture sent 6 messages over six fast polls with three selected slots.');
