// Native host mock uses the documented Pebble source envelope, not live quotes.
const assert = require('assert');
const fav = require('../src/pkjs/favorites');
const calls = [], packets = [];
let api = {subscribeToSource(req) {
  const c = {req, closed:false}; calls.push(c);
  return {unsubscribe:()=>{c.closed=true;}};
}};
let clock = 1797712920;
let controller = fav.create(api,p=>packets.push(p),()=>clock);
const st=text=>({shortText:{text}});
const num=value=>({numericValue:{value}});
const desc=(category,item,property,index)=>({properties:{category:st(category),item:st(item),property:st(property),index:num(index)}});
const until=()=>(clock+60)*1000;
const q=(id,price,change)=>({instanceId:id,properties:{ticker:st(id),price:{shortText:{text:price},longText:{text:price+'  '+change}},day_change_percent:st(change)}});
const source=()=>calls.findLast(c=>!c.closed&&c.req.category==='finance');
const prefs=()=>calls.findLast(c=>!c.closed&&c.req.category==='preferences');
const packet=i=>packets.findLast(p=>p.FavIndex===i);
const settings={Order:1234567,Comp1:16,Comp2:17,Comp3:4};
controller.start({...settings,Order:12345});
assert.equal(calls.length,0);
controller.start(settings);
assert.equal(calls.length,1);
const selection=[desc('finance','stock','price',1),desc('finance','stock','day_change_percent',1)];
prefs().req.onData({instances:selection});
assert.equal(calls.length,2);
assert.deepEqual(source().req.properties.sort(),['day_change_percent','price','ticker']);
source().req.onData({validUntilMs:until(),instances:[q('QQQ','$400.00','-0.30%'),q('SPY','$612.34','+0.85%')]});
assert.equal(packet(0).FavLabel,'SPY');
assert.equal(packet(0).FavValue,'$612.34');
assert.equal(packet(1).FavLabel,'SPY %');
assert.equal(packet(1).FavValue,'+0.85%');
assert(packet(0).FavUntil>clock);
prefs().req.onData({instances:selection});
assert.equal(calls.length,2); // identical preference updates do not churn subscriptions
source().req.onData({validUntilMs:until(),instances:[q('SPY','$613.00','+0.95%')]});
assert.equal(packet(0).FavValue,'$613.00'); // earlier ticker dropped out
source().req.onData({validUntilMs:until(),instances:[q('QQQ','$400.00','-0.30%')]});
assert.equal(packet(0).FavValue,'$613.00'); // never use QQQ's price as SPY
assert.equal(packet(0).FavLabel,'SPY');
source().req.onError({code:'TIMEOUT'});
assert.equal(packet(0).FavValue,'$613.00');
const beforeReplay=packets.length;
controller.wake(true);
assert.equal(packets.length,beforeReplay+2);
assert.equal(packet(0).FavUntil,clock+60); // replays preserve the original expiry
clock+=61;
source().req.onData({validUntilMs:(clock-2)*1000,instances:[q('SPY','$614.00','+1.00%')]});
assert.equal(packet(0).FavUntil,0);
assert.equal(packet(0).FavState,4); // stale
let expired=source();
controller.wake(false);
assert(expired.closed);
let fresh=source();
controller.wake(false);
assert.strictEqual(source(),fresh); // repeated wake is rate limited
expired.req.onData({validUntilMs:until(),instances:[q('SPY','$999.00','+10.00%')]});
assert.equal(packet(0).FavValue,'--');
source().req.onData({validUntilMs:until(),instances:[q('SPY','$614.00','+1.00%')]});
source().req.onError({code:'PERMISSION_DENIED'});
assert.equal(packet(0).FavValue,'--');
assert.equal(packet(0).FavState,2);
clock+=45;
controller.wake(false);
assert.strictEqual(source(),fresh); // denied permissions do not prompt repeatedly
source().req.onData({validUntilMs:until(),instances:[q('SPY','$615.00','+1.01%')]});
assert.equal(packet(0).FavValue,'$615.00');
let old=source();
prefs().req.onData({instances:[desc('phone','phone_state','battery_level',0),selection[1]]});
assert(old.closed);
const length=packets.length;
old.req.onData({instances:[q('SPY','$999.00','+10.00%')]});
assert.equal(packets.length,length);
let phone=calls.findLast(c=>!c.closed&&c.req.category==='phone');
phone.req.onData({validUntilMs:until(),instances:[{instanceId:'phone',properties:{battery_level:{numericValue:{value:72,unit:'%'}}}}]});
assert.equal(packet(0).FavValue,'72 %');
controller.start({Order:7,Comp1:20,Comp2:20,Comp3:4});
assert(phone.closed);
prefs().req.onData({instances:[null,null,null,null,desc('calendar','event','title',0)]});
let calendar=calls.findLast(c=>!c.closed&&c.req.category==='calendar');
calendar.req.onData({validUntilMs:until(),instances:[{instanceId:'1',properties:{title:{longText:{text:'First meeting'}}}}]});
assert.equal(packet(4).FavValue,'FIRST MEETING');
calendar.req.onData({validUntilMs:until(),instances:[{instanceId:'2',properties:{title:{longText:{text:'New meeting'}}}}]});
assert.equal(packet(4).FavValue,'NEW MEETING'); // dynamic non-stock instances
const oldPrefs=prefs();
oldPrefs.req.onError({code:'TIMEOUT'});
assert(!calendar.closed);
assert.equal(packet(4).FavValue,'NEW MEETING');
clock+=45;
controller.wake(false);
assert(oldPrefs.closed);
assert(!calendar.closed);
prefs().req.onData({instances:[null,null,null,null,desc('calendar','event','title',0)]});
assert(!calendar.closed);
clock+=16;
controller.wake(false);
assert(calendar.closed); // the expired configured favorite gets a new subscription
prefs().req.onData({instances:[]});
assert.equal(packet(4).FavState,6); // unconfigured slots have no provider to restart
controller.stop();
assert(calls.every(c=>c.closed));
assert.equal(fav.display('−$12.34 +0.50%',22),'-$12.34 +0.50%');
assert.equal(fav.display('£8.50 €2 ¥12 25°C',22),'GBP 8.50 EUR 2 JPY...');
assert.equal(fav.display('This is a very long custom title 123',22),'THIS IS A VERY LONG...');
assert.equal(fav.reading({boolean:{value:false}}),'OFF');
assert.equal(fav.reading({numericValue:{value:0,unit:'%'}}),'0 %');
assert.equal(fav.reading({icon:{pixels:'abc'}}),'');
assert.deepEqual(fav.selected({Order:7,Comp1:16,Comp2:16,Comp3:20}),[0,4]);
console.log('Native plugin selection, grouped subscriptions, values/currencies, recovery, expiry, stale callbacks and teardown passed.');
