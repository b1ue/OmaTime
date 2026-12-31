// Settings DOM regression test.
const {JSDOM} = require('jsdom');
const fs = require('fs'), assert = require('assert');
let ready, saved, sentToken, tokenSaved = false;
const defaults = {
  Theme: 0,
  Home: 0,
  Colon: 1,
  Shake: 1,
  Delay: 15,
  Units: 0,
  Live: 0,
  Animate: 1,
  Local: 1,
  RidgeStyle: 0,
  AutoTheme: 0,
  ShareHealth: 0,
  Order: 12345,
  Comp1: 0, Comp2: 1, Comp3: 2
};
const dom = new JSDOM(fs.readFileSync(__dirname + '/../config.html', 'utf8'), {
  runScripts: 'dangerously',
  beforeParse(w) {
    w.Pebble = {
      addEventListener: (ev, fn) => {
        if (ev === 'ready') ready = fn;
      },
      sendMessage: async (t, m) => {
        if (m.type === 'save') {
          saved = m.settings;
          sentToken = m.bridgeToken;
          if (sentToken !== undefined) tokenSaved = !!sentToken;
        }
        return {settings: m.settings || defaults, helper: 'Off', bridgeTokenSaved: tokenSaved};
      }
    };
  }
});
const doc = dom.window.document;
const all = s => doc.querySelectorAll(s);
ready();
setImmediate(async () => {
  try {
    assert.equal(all('#list input').length, 7);
    assert.equal(all('#list input')[5].checked,false);
    assert.equal(all('#list input')[6].checked,false);
    assert.equal(doc.querySelector('#Comp1').disabled,true);
    all('#list button')[1].click();
    assert.equal(doc.querySelector('#Home').value, '0');
    all('#list input')[1].click();
    assert.equal(doc.querySelector('#Home').value, '1');
    doc.querySelector('#Note').value = 'SCOUT @ 4';
    doc.querySelector('#Theme').value = '14';
    doc.querySelector('#RidgeStyle').value = '1';
    doc.querySelector('#save').click();
    assert.equal(saved.Order, 2345);
    assert.equal(saved.Theme, 14);
    assert.equal(saved.RidgeStyle, 1);
    assert.equal(saved.Note, 'SCOUT @ 4');
    await new Promise(resolve => setImmediate(resolve));
    assert.equal(doc.querySelector('#Note').value, 'SCOUT @ 4');
    assert.equal(all('#list input')[5].checked,false);
    assert.equal(all('#list input')[6].checked,false);
    assert.equal(doc.querySelector('#Comp1').disabled,true);
    all('#list input')[5].click();
    doc.querySelector('#Home').value='5';
    doc.querySelector('#save').click();
    assert.equal(saved.Order,23456);
    assert.equal(saved.Home,5);
    await new Promise(resolve=>setImmediate(resolve));
    // Leave Health as the only enabled workspace, keeping at least one.
    for(let i=0;i<4;i++)all('#list input')[i].click();
    assert.equal(all('#list input:checked:disabled').length,1);
    all('#list input')[6].click();
    assert.equal(doc.querySelector('#Comp1').disabled,false);
    doc.querySelector('#Comp1').value='3';
    doc.querySelector('#Comp2').value='69';
    doc.querySelector('#Comp3').value='62';
    doc.querySelector('#Home').value='6';
    doc.querySelector('#save').click();
    assert.equal(saved.Order,67);
    assert.equal(saved.Home,6);
    assert.deepEqual([saved.Comp1,saved.Comp2,saved.Comp3],[3,69,62]);
    await new Promise(resolve=>setImmediate(resolve));
    assert.equal(doc.querySelector('#Comp3').value,'62');
    const sharing = doc.querySelector('#ShareHealth');
    assert.equal(sharing.disabled,true);
    doc.querySelector('#AutoTheme').click();
    assert.equal(sharing.disabled,false);
    assert.equal(sharing.checked,false);
    const token = doc.querySelector('#BridgeToken');
    token.value = 'T'.repeat(32);
    sharing.click();
    doc.querySelector('#save').click();
    assert.equal(saved.ShareHealth,1);
    assert.equal(sentToken,'T'.repeat(32));
    assert.equal(saved.bridgeToken,undefined);
    await new Promise(resolve=>setImmediate(resolve));
    assert.equal(token.value,'');
    assert.equal(token.placeholder,'Token saved');
    doc.querySelector('#AutoTheme').click();
    doc.querySelector('#save').click();
    assert.equal(saved.ShareHealth,0);
    assert.equal(sentToken,undefined);
    await new Promise(resolve=>setImmediate(resolve));
    doc.querySelector('#ForgetToken').click();
    doc.querySelector('#save').click();
    assert.equal(sentToken,'');
    await new Promise(resolve=>setImmediate(resolve));
    assert.equal(doc.querySelector('#ForgetTokenRow').hidden,true);
    console.log('Complications enabled, selected independently and saved.');
    console.log(
        'Settings loaded, reordered, hid the home page, saved and kept one workspace enabled.');
  } finally {
    dom.window.close();
  }
});
