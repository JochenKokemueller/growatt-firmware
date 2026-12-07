#pragma once
#ifndef GROWATT_CHARGE_WRITES_ONLY
#define GROWATT_CHARGE_WRITES_ONLY 0
#endif
static const char ADMIN_PAGE[] PROGMEM=R"HTML(<!doctype html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Growatt administration</title></head><body>
<h1>Growatt administration</h1><p>Changes require your administrator login. Submit each action only once.</p>
<form id="charge"><label>Register <select name="reg"><option>3047</option><option>3048</option><option>3049</option></select></label><label>Value <input name="val" type="number" min="0" max="100" required></label><button>Write value</button></form>
<button id="enable">Enable Battery First 00:00–23:59</button> <button id="disable">Disable schedule 1</button>
<form id="generic"><label>Function <select name="function"><option>6</option><option>16</option></select></label><label>Register <input name="reg" type="number" min="0" max="65535" required></label><label>Value <input name="val" type="number" min="0" max="65535" required></label><label>Second value <input name="val2" type="number" min="0" max="65535"></label><button>Write registers</button></form>
<p><a href="/firmware">Firmware update</a></p><button id="portal">Start configuration access point</button><pre id="result"></pre><p><a href="/">Status</a></p>
<script>
async function token(){const r=await fetch('/admin/token',{cache:'no-store',credentials:'same-origin'});if(!r.ok)throw Error('Authorization failed: '+r.status);return (await r.json()).token;}
async function action(path,body){try{const key=await token();const r=await fetch(path,{method:'POST',credentials:'same-origin',headers:{'Content-Type':'text/plain','X-Growatt-CSRF':key},body});document.querySelector('#result').textContent=await r.text();}catch(e){document.querySelector('#result').textContent='Request failed. Read the device state before repeating an action.';}}
function write(p){return action('/postQueryModbus','operation=W&registerType=H&type=16b&'+p.toString());}
document.querySelector('#charge').onsubmit=e=>{e.preventDefault();write(new URLSearchParams(new FormData(e.target)));};
document.querySelector('#generic').onsubmit=e=>{e.preventDefault();const p=new URLSearchParams(new FormData(e.target));if(p.get('function')==='6')p.delete('val2');write(p);};
document.querySelector('#enable').onclick=()=>write(new URLSearchParams('function=16&reg=3038&val=40960&val2=5947'));
document.querySelector('#disable').onclick=()=>write(new URLSearchParams('function=16&reg=3038&val=0&val2=0'));
document.querySelector('#portal').onclick=()=>{if(confirm('Start the configuration access point and interrupt normal access?'))action('/StartAp','');};
)HTML"
#if GROWATT_CHARGE_WRITES_ONLY
"document.querySelector('#generic').hidden=true;"
#endif
R"HTML(</script></body></html>)HTML";
