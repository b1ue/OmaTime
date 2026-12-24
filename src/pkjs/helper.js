// Read-only OmaTime loopback telemetry. Fast only when metrics are on screen.
var URL = 'http://127.0.0.1:17421/omatime/v1';
var themes = ['tokyo-night','gruvbox','hackerman','retro-82','catppuccin','vantablack','saule',
              'everforest','dot-matrix','ibm-ansi','nord','kanagawa','rose-pine','ristretto',
              'jade-horse','miasma'];
function themeIndex(value) {
  var name = String(value || '').toLowerCase().replace(/ä/g,'a').replace(/é/g,'e')
      .replace(/[^a-z0-9]+/g,'-').replace(/^omarchy-/,'').replace(/-theme$/,'');
  if (name === 'dot-matrice' || name === 'dotmatrix') name = 'dot-matrix';
  if (name === 'rose-pine-dawn' || name === 'rosepine') name = 'rose-pine';
  if (name === 'catppuccin-mocha') name = 'catppuccin';
  return themes.indexOf(name);
}
function usesMetrics(p, page) {
  if (page === 4) return true;
  if (page !== 6) return false;
  return [p.Comp1,p.Comp2,p.Comp3].some(function(n){return n >= 12 && n <= 15;});
}
function packet(reply, now) {
  var choice=themeIndex(reply.theme), result={SyncAt:now,SyncTheme:choice};
  [['battery','PhonePower','PhoneAt',150],['cpu','Cpu','CpuAt',30],
   ['ram','Ram','RamAt',90],['disk','Storage','StorageAt',180]].forEach(function(m){
    var value=reply[m[0]], age=reply[m[0]+'_age_s'];
    // Older helpers do not include ages; treat their response as a new sample.
    if (age === undefined && !reply.helper_version) age=0;
    var valid=typeof value==='number' && isFinite(value) && value>=0 && value<=100 &&
      typeof age==='number' && isFinite(age) && age>=0 && age<m[3];
    result[m[1]]=valid?Math.round(value):-1;
    result[m[2]]=valid?Math.max(0,now-Math.ceil(age)):0;
  });
  return result;
}
function create(get, send, timer, cancel, now) {
  var generation=0, pending=null, busy=false, enabled=false, fast=false, failures=0, status='Off', ready=false;
  function clear(){if(pending!==null)cancel(pending);pending=null;}
  function schedule(ms) { clear(); if(enabled)pending=timer(poll,ms); }
  function poll() {
    clear();
    if(!enabled||busy)return;
    busy=true;
    var id=generation;
    if(!ready)status='Checking Omalauncher';
    get(URL,function(reply){
      if(id!==generation||!enabled)return;
      busy=false;
      if(reply&&reply.version===1){
        failures=0;ready=true;
        var msg=packet(reply,now());
        send(msg);
        status=msg.SyncTheme<0?'Connected • manual theme':'Connected • '+themes[msg.SyncTheme];
        if(reply.helper_version) {
          var source=reply.cpu_source==='visible-process'?'visible-process CPU':'proc-stat CPU';
          status+=' • '+source;
          if(msg.Cpu>=0 && typeof reply.cpu_window_s==='number' && reply.cpu_window_s>0)
            status+=' '+Math.round(reply.cpu_window_s)+'s window';
          else status+=' ('+String(reply.cpu_status||'warming')+')';
        } else status+=' • legacy helper; update omatime.py';
        schedule(fast?(msg.Cpu<0&&reply.helper_version&&reply.cpu_status==='warming'?4000:10000):60000);
      } else {
        failures++;
        status='Helper unavailable • retrying; last valid readings expire automatically';
        // Do not wipe all metrics because one request failed. Repaint the active
        // page on failures so sample ages, not the poll outcome, govern expiry.
        if(fast)send({BridgePulse:1});
        schedule(Math.min(fast?30000:60000,(fast?5000:15000)*Math.pow(2,Math.min(failures-1,3))));
      }
    },3500);
  }
  function reset(prefs) {
    generation++; clear(); busy=false; failures=0;ready=false;
    enabled=!!prefs.AutoTheme;fast=usesMetrics(prefs,prefs.Home);
    status=enabled?'Checking Omalauncher':'Off';
    if(enabled)poll();
  }
  function view(value) {
    var next=value===1;
    if(!enabled||next===fast)return;
    fast=next;
    if(fast)poll();
    else if(!busy)schedule(60000);
  }
  return {reset:reset,view:view,state:function(){return status;}};
}
module.exports={create:create,packet:packet,usesMetrics:usesMetrics,themeIndex:themeIndex};
