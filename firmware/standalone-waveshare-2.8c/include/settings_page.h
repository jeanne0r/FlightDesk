#pragma once

// Page de reglages ouverte par le QR code. Chaque changement est applique tout de suite.
static const char kSettingsPage[] PROGMEM = R"HTML(<!doctype html>
<html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>FlightDesk</title>
<style>
:root{color-scheme:dark}
*{box-sizing:border-box}
body{margin:0 auto;max-width:520px;padding:16px 16px 72px;background:#03100c;color:#e3f5ec;font:17px/1.4 system-ui,sans-serif}
h1{font-size:24px;margin:4px 0 0;color:#9ef2cf}
#info{color:#8fb5a5;font-size:15px;margin:2px 0 14px}
section{background:#0a1c17;border:1px solid #1d4437;border-radius:16px;padding:6px 16px;margin:0 0 14px}
h2{font-size:15px;color:#9ef2cf;margin:10px 0 2px}
.row{display:flex;align-items:center;justify-content:space-between;gap:12px;min-height:52px;border-top:1px solid #143027}
h2+.row{border-top:0}
.row>span{flex:1}
small{display:block;color:#8fb5a5;font-size:14px}
input[type=text]{width:150px;font:inherit;padding:9px 11px;border-radius:10px;border:1px solid #2c5d4c;background:#04130e;color:inherit}
input[type=range]{width:100%;height:32px;accent-color:#9ef2cf}
.wide{display:block;padding:10px 0}
.wide output{float:right;color:#9ef2cf}
select{font:inherit;padding:9px;border-radius:10px;border:1px solid #2c5d4c;background:#04130e;color:inherit;max-width:190px}
input[type=checkbox]{appearance:none;-webkit-appearance:none;width:52px;height:30px;border-radius:15px;background:#29423a;position:relative;margin:0;flex:none}
input[type=checkbox]::after{content:"";position:absolute;left:3px;top:3px;width:24px;height:24px;border-radius:50%;background:#e3f5ec;transition:left .15s}
input[type=checkbox]:checked{background:#2f9e74}
input[type=checkbox]:checked::after{left:25px}
:focus-visible{outline:2px solid #ffa637;outline-offset:2px}
a{color:#9ef2cf;display:block;padding:14px 0}
#msg{position:fixed;left:16px;right:16px;bottom:14px;margin:auto;max-width:488px;padding:12px;border-radius:12px;text-align:center;background:#2f9e74;color:#fff;opacity:0;transition:opacity .2s;pointer-events:none}
#msg.on{opacity:1}#msg.bad{background:#b3402f}
</style></head><body>
<h1>FlightDesk</h1><p id="info">Connexion à la carte…</p>
<section><h2>Général</h2>
<label class="row"><span>Propriétaire</span><input type="text" id="owner" maxlength="24" autocomplete="off"></label>
<label class="row"><span>Code postal de la maison</span><input type="text" id="npa" maxlength="4" inputmode="numeric" autocomplete="off"></label>
<label class="row"><span>Rayon du radar</span><select id="range"><option value="20">20 km<option value="50">50 km<option value="100">100 km<option value="250">250 km</select></label>
<label class="row"><span>Alertes avion</span><select id="alerts"><option value="2">Avec le son<option value="1">Sans le son<option value="0">Aucune</select></label>
</section>
<section><h2>Écran</h2>
<label class="row wide">Luminosité de jour <output></output><input type="range" id="bright_day" min="10" max="100"></label>
<label class="row wide">Luminosité de nuit <output></output><input type="range" id="bright_night" min="5" max="100"></label>
<label class="row"><span>Mode nuit<small>De 22 h à 7 h</small></span><input type="checkbox" id="night_mode"></label>
<label class="row"><span>Cacher la barre du bas</span><input type="checkbox" id="nav_auto_hide"></label>
<label class="row"><span>Veille après 5 minutes</span><input type="checkbox" id="auto_sleep"></label>
<label class="row wide">Rotation de l'écran <output></output><input type="range" id="rotation" min="0" max="359"></label>
</section>
<section><h2>Voix et son</h2>
<label class="row wide">Volume de jour <output></output><input type="range" id="vol_day" min="0" max="100"></label>
<label class="row wide">Volume de nuit <output></output><input type="range" id="vol_night" min="0" max="100"></label>
<label class="row"><span>Voix</span><select id="male_voice"><option value="0">Féminine<option value="1">Masculine</select></label>
<label class="row"><span>Nombres vaudois<small>Septante, huitante, nonante</small></span><input type="checkbox" id="vaud_numbers"></label>
<label class="row"><span>Gags</span><select id="jokes"><option value="0">Doux<option value="1">Modéré<option value="2">Trash<option value="3">Cochon</select></label>
</section>
<section><a href="/mots">Apprendre la prononciation d'un mot</a></section>
<div id="msg" role="status"></div>
<script>
const $=id=>document.getElementById(id),msg=$('msg');let timer;
const units={rotation:'°'};
function say(text,bad){msg.textContent=text;msg.className='on'+(bad?' bad':'');clearTimeout(timer);timer=setTimeout(()=>msg.className='',bad?5000:1500)}
function show(e){const o=e.parentNode.querySelector('output');if(o)o.textContent=e.value+(units[e.id]||' %')}
const all=[...document.querySelectorAll('input,select')];
async function load(){
  try{
    const s=await(await fetch('/reglages.json')).json();
    for(const e of all){if(e===document.activeElement)continue;if(e.type==='checkbox')e.checked=!!s[e.id];else e.value=s[e.id];show(e)}
    $('info').textContent=(s.battery>=0?'Batterie '+s.battery+' %, ':'')+s.place;
  }catch(x){$('info').textContent='La carte ne répond pas. Vérifie que le téléphone est sur le même Wi-Fi.'}
}
async function save(e){
  const value=e.type==='checkbox'?(e.checked?1:0):e.value.trim();
  try{
    const r=await fetch('/reglages',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded','X-FlightDesk':'1'},body:new URLSearchParams({nom:e.id,valeur:value})});
    const t=await r.text();say(r.ok?'Enregistré':t,!r.ok);if(!r.ok||e.type==='text'){e.blur();load()}
  }catch(x){say('La carte ne répond pas',true)}
}
for(const e of all){e.addEventListener('input',()=>show(e));e.addEventListener('change',()=>save(e))}
load();
</script></body></html>)HTML";
