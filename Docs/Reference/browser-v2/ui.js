// ================= Oberfläche: Hafen, Werft, Flotte, Flaggen, Dialoge =================
'use strict';
const $ = s => document.querySelector(s);
const esc = s => String(s).replace(/[&<>"']/g, c => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
const fmt = n => Math.round(n).toLocaleString('de-DE');
function toast(msg, cls) {
  const el = document.createElement('div'); el.className = 'toast ' + (cls || ''); el.textContent = msg; $('#toasts').prepend(el);
  setTimeout(() => el.classList.add('out'), 4200); setTimeout(() => el.remove(), 5000);
  while ($('#toasts').children.length > 5) $('#toasts').lastChild.remove();
}
function showModal({ title, html, buttons }) {
  const m = $('#modal'); m.innerHTML = `<div class="box"><h2>${title}</h2><div class="mb">${html}</div><div class="btns"></div></div>`;
  const b = m.querySelector('.btns');
  for (const bt of buttons) { const e = document.createElement('button'); e.className = bt.cls || ''; e.textContent = bt.label; e.onclick = () => { m.classList.remove('on'); bt.fn && bt.fn(); }; b.appendChild(e); }
  m.classList.add('on');
}
const _flagURL = {};
const flagCanvasHTML = (f, w = 60) => { const k = JSON.stringify(f); if (!_flagURL[k]) { const cv = document.createElement('canvas'); cv.width = 160; cv.height = 104; drawFlag(cv, f); _flagURL[k] = cv.toDataURL(); } return `<img class="flagimg" style="width:${w}px" src="${_flagURL[k]}" alt="Flagge">`; };
function shipLine(s) { const c = SHIPS[s.ci]; return `${esc(s.name)} <small>${c.name}</small>`; }
function bar(v, max, cls) { return `<span class="bar ${cls || ''}"><b style="width:${clamp(v / max * 100, 0, 100)}%"></b></span>`; }

// ---------- 3D-Vorschau ----------
const PV = { r: null, scene: null, cam: null, model: null, ang: 0, el: null };
function previewInit() {
  if (PV.r) return;
  PV.el = document.createElement('canvas'); PV.el.className = 'pv';
  PV.r = new THREE.WebGLRenderer({ canvas: PV.el, antialias: true, alpha: true }); PV.r.setPixelRatio(Math.min(2, devicePixelRatio));
  PV.scene = new THREE.Scene(); PV.cam = new THREE.PerspectiveCamera(32, 1.4, 1, 2000);
  const d = new THREE.DirectionalLight(0xfff4e0, 1.1); d.position.set(60, 90, 40); PV.scene.add(d, new THREE.HemisphereLight(0xcfe2ff, 0x40362a, .8));
  const water = new THREE.Mesh(new THREE.CircleGeometry(140, 48), new THREE.MeshLambertMaterial({ color: 0x1d5a6e, transparent: true, opacity: .85 })); water.rotation.x = -Math.PI / 2; water.position.y = .4; PV.scene.add(water);
}
function previewShow(slot, ci, paint, flag) {
  previewInit(); slot.appendChild(PV.el);
  if (PV.model) PV.scene.remove(PV.model);
  PV.model = buildShip(ci, paint, flag); PV.scene.add(PV.model); PV.L = SHIPS[ci].L;
  const w = slot.clientWidth || 420, h = slot.clientHeight || 300; PV.r.setSize(w, h, false); PV.cam.aspect = w / h; PV.cam.updateProjectionMatrix();
}
function previewTick(t) {
  if (!PV.model || !PV.el.isConnected) return;
  PV.ang += .004; const L = PV.L * 2.6;
  PV.cam.position.set(Math.sin(PV.ang) * L, PV.L * .75, Math.cos(PV.ang) * L); PV.cam.lookAt(0, PV.L * .36, 0);
  PV.model.rotation.z = Math.sin(t * 1.2) * .02; animateShip(PV.model, t, 2.2, 1);
  PV.r.render(PV.scene, PV.cam);
}

// ---------- Hafen ----------
const PORT = { p: null, tab: 'market', sel: 0, build: { ci: 1, frame: null, plank: null, name: '' } };
function openPort(p) {
  G.mode = 'port'; S.inPort = p.id; PORT.p = p; PORT.tab = PORT.tab || 'market';
  P.path = []; P.goal = null; W.marker.visible = false; updatePathLine();
  PORT.build.frame = p.woods[0]; PORT.build.plank = p.woods[0]; PORT.build.ci = Math.min(PORT.build.ci, p.yard);
  for (const f of [...W.ai]) if (Math.hypot(f.x - P.x, f.z - P.z) < 60 && f.chasing) { f.cooldown = 60; f.chasing = false; }
  $('#port').classList.add('on'); renderPort(); saveGame(true);
}
function closePort() {
  $('#port').classList.remove('on'); G.mode = 'world'; S.inPort = null; rebuildFleetModels();
  const p = PORT.p; const a = Math.atan2(p.dx - p.x, p.dz - p.z); P.heading = a; P.x = p.dx + Math.sin(a) * 4; P.z = p.dz + Math.cos(a) * 4; if (blocked(P.x, P.z)) { P.x = p.dx; P.z = p.dz; }
  P.trail = []; refreshHUD();
}
function repText(n) { const r = S.rep[n]; return r >= 40 ? 'geehrt' : r >= 10 ? 'freundlich' : r > -10 ? 'neutral' : r > -30 ? 'misstrauisch' : r > -60 ? 'feindselig' : 'verhasst'; }
function renderPort() {
  const p = PORT.p, nat = NATIONS[p.nat];
  const tabs = [['market', 'Markt'], ['yard', 'Werft'], ['fleet', 'Flotte & Design'], ['tavern', 'Taverne'], ['office', p.haven ? 'Bruderschaft' : p.free ? 'Hafenamt' : 'Gouverneur']];
  $('#port').innerHTML = `
  <header class="phead">${flagCanvasHTML({ nat: p.nat }, 54)}<div><h1>${esc(p.name)}</h1><p>${nat.name}${p.haven ? ' · Piratenhafen' : ''} · Ansehen: ${isOpenPort(p) ? (p.free ? 'Freihafen' : '—') : repText(p.nat)}${S.home === p.id ? ' · <b>Heimathafen</b>' : ''}</p></div>
  <div class="pstat"><span>${fmt(S.gold)} Taler</span><span>Laderaum ${cargoUsed()}/${fleetCapacity()}</span><span>${dateStr(S.time)}</span></div>
  <button class="go" data-act="leave">Ablegen</button></header>
  <nav class="ptabs">${tabs.map(([k, l]) => `<button data-tab="${k}" class="${PORT.tab === k ? 'on' : ''}">${l}</button>`).join('')}</nav>
  <section class="pbody">${({ market: renderMarket, yard: renderYard, fleet: renderFleetTab, tavern: renderTavern, office: renderOffice })[PORT.tab]()}</section>`;
  const slot = $('#port .pvslot');
  if (slot) {
    if (PORT.tab === 'yard') previewShow(slot, PORT.build.ci, S.fleet[0] ? S.fleet[0].paint : NAT_PAINT.MER, playerFlag());
    else { const s = S.fleet[PORT.sel] || S.fleet[0]; previewShow(slot, s.ci, s.paint, playerFlag()); }
  }
  const fc = $('#flagcv'); if (fc) drawFlag(fc, S.flag);
}
function renderMarket() {
  const p = PORT.p, cap = fleetCapacity(), used = cargoUsed();
  return `<div class="mk"><table class="tbl"><thead><tr><th>Ware</th><th>Kaufen</th><th>Verkaufen</th><th>Hafen</th><th>An Bord</th><th></th></tr></thead><tbody>
  ${GOODS.map(g => { const b = goodPrice(p, g.id, false), s = goodPrice(p, g.id, true), have = S.cargo[g.id] || 0, tag = p.prod.includes(g.id) ? '<em class="cheap">Erzeugnis</em>' : p.dem.includes(g.id) ? '<em class="dear">gefragt</em>' : '';
    return `<tr><td>${g.name} ${tag}</td><td>${b}</td><td>${s}</td><td>${S.markets[p.id][g.id]}</td><td>${have}</td>
    <td class="tb"><button data-act="buy" data-g="${g.id}" data-n="1">+1</button><button data-act="buy" data-g="${g.id}" data-n="10">+10</button><button data-act="buy" data-g="${g.id}" data-n="max">Max</button>
    <button data-act="sell" data-g="${g.id}" data-n="1">−1</button><button data-act="sell" data-g="${g.id}" data-n="10">−10</button><button data-act="sell" data-g="${g.id}" data-n="max">Alles</button></td></tr>`; }).join('')}
  </tbody></table><p class="hint">Laderaum ${used} / ${cap} Lasten. Erzeugnisse sind hier billig, gefragte Waren bringen viel. Jeder Handel verschiebt den Preis.</p></div>`;
}
function trade(gid, n, sell) {
  const p = PORT.p; let done = 0, money = 0;
  const lim = sell ? (S.cargo[gid] || 0) : 1e9;
  const want = n === 'max' ? 9999 : +n;
  for (let i = 0; i < want; i++) {
    if (sell) { if ((S.cargo[gid] || 0) <= 0) break; const pr = goodPrice(p, gid, true); S.cargo[gid]--; S.gold += pr; money += pr; S.markets[p.id][gid]++; }
    else { const pr = goodPrice(p, gid, false); if (S.gold < pr || cargoUsed() >= fleetCapacity() || S.markets[p.id][gid] <= 0) break; S.cost = S.cost || {}; const hv = S.cargo[gid] || 0; S.cost[gid] = ((S.cost[gid] || 0) * hv + pr) / (hv + 1); S.cargo[gid] = hv + 1; S.gold -= pr; money += pr; S.markets[p.id][gid]--; }
    done++;
  }
  if (!done) toast(sell ? 'Nichts zu verkaufen.' : 'Kein Platz, kein Geld oder kein Vorrat.');
  else if (n === 'max') toast(`${done} Lasten ${GOODS.find(g => g.id === gid).name} ${sell ? 'verkauft' : 'gekauft'} für ${fmt(money)} Taler.`);
}
function statRows(st, cmp) {
  const rows = [['Rumpf', st.maxHp], ['Panzerung', st.armor], ['Geschwindigkeit', st.spd.toFixed(1) + ' kn'], ['Wendigkeit', st.turn.toFixed(1) + '°/s'], ['Kanonen', `${st.guns} × ${st.cal}-Pfünder`], ['Besatzung', st.crewMax], ['Laderaum', st.cargo]];
  return `<table class="kv">${rows.map(r => `<tr><td>${r[0]}</td><td>${r[1]}</td></tr>`).join('')}</table>`;
}
function renderYard() {
  const p = PORT.p, b = PORT.build;
  const tmp = { ci: b.ci, frame: b.frame, plank: b.plank }, st = shipStats(tmp), price = shipPrice(b.ci, b.frame, b.plank);
  const woodBtns = (key) => p.woods.map(w => `<button data-act="wood" data-k="${key}" data-w="${w}" class="${b[key] === w ? 'on' : ''}" title="${esc(WOODS[w].note)}">${WOODS[w].name}</button>`).join('');
  const repair = S.fleet.map((s, i) => { const st2 = shipStats(s), dmg = st2.maxHp - s.hp, sl = 100 - s.sails; const cost = Math.round(dmg * 1.4 + sl * SHIPS[s.ci].L * .8); return { s, i, cost }; });
  const total = repair.reduce((a, r) => a + r.cost, 0);
  return `<div class="yard">
  <div class="col list">${SHIPS.map((c, i) => `<button data-act="cls" data-i="${i}" class="cls ${b.ci === i ? 'on' : ''}" ${i > p.yard ? 'disabled' : ''}><b>${c.name}</b><span>${c.guns} Kanonen · ${c.crew} Mann · ${c.cargo} Lasten</span></button>`).join('')}
  <p class="hint">${p.yard < 13 ? 'Diese Werft baut höchstens bis ' + SHIPS[p.yard].name + '.' : 'Große Werft: alle Klassen.'}</p></div>
  <div class="col mid"><h3>${SHIPS[b.ci].name}</h3>
   <label>Spantenholz (Rahmen → Rumpfstärke)</label><div class="chips">${woodBtns('frame')}</div><p class="hint">${esc(WOODS[b.frame].note)}</p>
   <label>Beplankung (→ Panzerung)</label><div class="chips">${woodBtns('plank')}</div><p class="hint">${esc(WOODS[b.plank].note)}</p>
   <label>Name</label><input id="bname" maxlength="28" value="${esc(b.name || '')}" placeholder="z. B. Seeadler">
   ${statRows(st)}
   <button class="go big" data-act="build" ${S.gold < price || S.fleet.length >= 6 ? 'disabled' : ''}>Bauen für ${fmt(price)} Taler</button>
   ${S.fleet.length >= 6 ? '<p class="hint">Deine Flotte ist voll (max. 6 Schiffe).</p>' : ''}
  </div>
  <div class="col right"><div class="pvslot"></div>
   <h3>Reparatur</h3>${repair.map(r => `<div class="rep">${shipLine(r.s)} ${bar(r.s.hp, shipStats(r.s).maxHp, 'hp')} ${bar(r.s.sails, 100, 'sl')} <span>${r.cost ? fmt(r.cost) + ' T' : 'heil'}</span></div>`).join('')}
   <button data-act="repair" ${!total || S.gold < total ? 'disabled' : ''}>Alles reparieren (${fmt(total)} Taler)</button></div></div>`;
}
const SWATCH = { hull: ['#2a2420', '#151515', '#5a2418', '#1f2633', '#3b2b1c', '#2f4a3a', '#6b4a2b', '#7a1f1f', '#e6e0d0'], stripe: ['#c79a3a', '#d6b13a', '#a8402f', '#1a1410', '#e9e4d4', '#2f5d8a', '#3f7a46', '#7a1f1f'], sail: ['#efe6d2', '#f5f0e2', '#d9cba8', '#7d776c', '#222222', '#8b1e1e', '#2b3d63', '#c9a227'], bottom: ['#b8733d', '#d9d2bf', '#3a3128'] };
const PAINT_LBL = { hull: 'Rumpf', stripe: 'Zierstreifen', sail: 'Segel', bottom: 'Unterwasser' };
function renderFleetTab() {
  const s = S.fleet[PORT.sel] || S.fleet[0]; PORT.sel = S.fleet.indexOf(s);
  const st = shipStats(s);
  const f = S.flag;
  return `<div class="fleet">
  <div class="col list">${S.fleet.map((x, i) => `<button data-act="sel" data-i="${i}" class="cls ${i === PORT.sel ? 'on' : ''}"><b>${i === 0 ? '⚑ ' : ''}${esc(x.name)}</b><span>${SHIPS[x.ci].name} · ${WOODS[x.frame].name}/${WOODS[x.plank].name}</span>${bar(x.hp, shipStats(x).maxHp, 'hp')}${bar(x.crew, shipStats(x).crewMax, 'cr')}</button>`).join('')}
   <div class="row"><button data-act="flagship" ${PORT.sel === 0 ? 'disabled' : ''}>Zum Flaggschiff</button><button data-act="sellship" ${S.fleet.length < 2 ? 'disabled' : ''}>Verkaufen (${fmt(shipValue(s))})</button></div></div>
  <div class="col mid"><div class="pvslot"></div>
   <label>Name</label><input id="sname" maxlength="28" value="${esc(s.name)}">
   ${Object.keys(PAINT_LBL).map(k => `<label>${PAINT_LBL[k]}</label><div class="sw">${SWATCH[k].map(c => `<button data-act="paint" data-k="${k}" data-c="${c}" style="background:${c}" class="${s.paint[k] === c ? 'on' : ''}" aria-label="${c}"></button>`).join('')}<input type="color" data-act="paintc" data-k="${k}" value="${s.paint[k]}"></div>`).join('')}
   <button data-act="paintall">Diese Farben für die ganze Flotte</button>
  </div>
  <div class="col right"><h3>Eigene Flagge</h3><canvas id="flagcv" width="160" height="104"></canvas>
   <label>Muster</label><div class="chips">${Object.entries(FLAG_PATTERNS).map(([k, l]) => `<button data-act="fbg" data-v="${k}" class="${f.bg === k ? 'on' : ''}">${l}</button>`).join('')}</div>
   <label>Farben</label><div class="row"><input type="color" data-act="fcol" data-k="c1" value="${f.c1}"><input type="color" data-act="fcol" data-k="c2" value="${f.c2}"><input type="color" data-act="fcol" data-k="ec" value="${f.ec}"></div>
   <label>Wappen</label><div class="chips">${Object.entries(FLAG_EMBLEMS).map(([k, l]) => `<button data-act="fem" data-v="${k}" class="${f.emblem === k ? 'on' : ''}">${l}</button>`).join('')}</div>
   ${S.career === 'privateer' ? `<label class="chk"><input type="checkbox" data-act="ownflag" ${S.ownFlag ? 'checked' : ''}> Eigene Flagge statt ${NATIONS[S.patron].name}s Flagge führen</label>` : ''}
   ${statRows(st)}</div></div>`;
}
function tradeTips() {
  const tips = [];
  for (const g of GOODS) {
    let lo = null, hi = null;
    for (const p of PORTS) { const b = goodPrice(p, g.id, false), s = goodPrice(p, g.id, true); if (!lo || b < lo.v) lo = { p, v: b }; if (!hi || s > hi.v) hi = { p, v: s }; }
    if (hi.v - lo.v > g.base * .5) tips.push({ g, lo, hi, gain: hi.v - lo.v });
  }
  return tips.sort((a, b) => b.gain - a.gain).slice(0, 4);
}
function renderTavern() {
  const p = PORT.p, cost = p.haven ? 8 : 14;
  const need = S.fleet.reduce((a, s) => a + shipStats(s).crewMax - s.crew, 0);
  const tips = tradeTips();
  const wars = WARS.map(([a, b]) => `${NATIONS[a].name} gegen ${NATIONS[b].name}`).join(' · ');
  return `<div class="tav"><div class="col"><h3>Matrosen anheuern</h3><p>Handgeld: ${cost} Taler je Mann. Heuer an Bord: 0,35 Taler pro Mann und Tag.</p>
  ${S.fleet.map(s => `<div class="rep">${shipLine(s)} ${bar(s.crew, shipStats(s).crewMax, 'cr')} <span>${s.crew}/${shipStats(s).crewMax}</span></div>`).join('')}
  <button class="go" data-act="hire" ${!need ? 'disabled' : ''}>Alle Schiffe auffüllen (${need} Mann, ${fmt(need * cost)} Taler)</button></div>
  <div class="col"><h3>Gerüchte am Tresen</h3>${tips.map(t => `<p class="tip">„${t.g.name} kriegst du in <b>${t.lo.p.name}</b> für ${t.lo.v}, in <b>${t.hi.p.name}</b> zahlen sie ${t.hi.v}.“</p>`).join('') || '<p>Heute weiß niemand etwas.</p>'}
  <h3>Lage in der Karibik</h3><p>Im Krieg: ${wars}.</p></div></div>`;
}
function renderOffice() {
  const p = PORT.p;
  const reps = NATION_IDS.map(n => `<div class="rep">${flagCanvasHTML({ nat: n }, 30)} ${NATIONS[n].name} <span class="repbar"><b style="left:${50 + S.rep[n] / 2}%"></b></span> <span>${repText(n)} (${S.rep[n]})</span></div>`).join('');
  const acts = [];
  if (p.free) acts.push(`<p>Der dänische Gouverneur fragt nicht, woher deine Ladung stammt. Hier handeln alle Flaggen – auch Piraten.</p>`);
  else if (!p.haven) {
    if (S.career === 'trader' && S.rep[p.nat] >= 0) acts.push(`<button class="go" data-act="marque">Kaperbrief von ${NATIONS[p.nat].name} annehmen</button><p class="hint">Du darfst Schiffe von ${NATION_IDS.filter(n => atWar(p.nat, n)).map(n => NATIONS[n].name).join(' und ')} kapern. Deren Marine wird dich jagen.</p>`);
    if (S.career === 'privateer' && S.patron === p.nat) acts.push(`<button data-act="unmarque">Kaperbrief zurückgeben</button><p class="hint">Du wirst wieder freier Händler.</p>`);
    if (S.career === 'privateer' && S.patron !== p.nat && S.rep[p.nat] >= 0 && !atWar(S.patron, p.nat)) acts.push(`<p class="hint">Du segelst bereits unter dem Kaperbrief von ${NATIONS[S.patron].name}.</p>`);
    if (S.career === 'pirate') { const c = 2500 + Math.max(0, -S.rep[p.nat]) * 60; acts.push(`<button class="go" data-act="pardon" ${S.gold < c ? 'disabled' : ''}>Begnadigung erkaufen (${fmt(c)} Taler)</button><p class="hint">Du wirst freier Händler, dein Ansehen bei ${NATIONS[p.nat].name} wird auf 0 gesetzt.</p>`); }
  } else {
    if (S.career !== 'pirate') acts.push(`<button class="warn" data-act="gopirate">Der Bruderschaft der Küste beitreten</button><p class="hint">Du wirst Pirat: Alle Schiffe sind Beute, aber alle Nationen jagen dich. Nur Piratenhäfen nehmen dich noch auf.</p>`);
    else acts.push(`<p>Die Bruderschaft hält dir die Treue, Käpt'n.</p>`);
  }
  if (S.home !== p.id) acts.push(`<button data-act="home">${esc(p.name)} zum Heimathafen machen</button>`);
  return `<div class="off"><div class="col"><h3>${esc(S.captain)} · ${careerName()}</h3>${reps}
   <p class="hint">Versenkt: ${S.stats.sunk} · Gekapert: ${S.stats.captured} · Gehandelt: ${fmt(S.stats.traded)} Taler Umsatz</p></div>
   <div class="col">${acts.join('')}<button data-act="save">Spiel speichern</button></div></div>`;
}
function portClick(e) {
  const t = e.target.closest('[data-act],[data-tab]'); if (!t || t.disabled) return;
  if (t.dataset.tab) { PORT.tab = t.dataset.tab; renderPort(); return; }
  const a = t.dataset.act, p = PORT.p, b = PORT.build, s = S.fleet[PORT.sel];
  switch (a) {
    case 'leave': closePort(); return;
    case 'buy': case 'sell': { const g0 = S.gold; trade(t.dataset.g, t.dataset.n, a === 'sell'); S.stats.traded += Math.abs(S.gold - g0); break; }
    case 'cls': b.ci = +t.dataset.i; break;
    case 'wood': b[t.dataset.k] = t.dataset.w; break;
    case 'build': {
      const price = shipPrice(b.ci, b.frame, b.plank); if (S.gold < price || S.fleet.length >= 6) return;
      const nm = ($('#bname').value || '').trim() || pick(FIRST_NAMES);
      const ns = makeShip(b.ci, { name: nm, frame: b.frame, plank: b.plank, paint: S.fleet[0] ? S.fleet[0].paint : NAT_PAINT.MER, crewFrac: .3 });
      S.gold -= price; S.fleet.push(ns); b.name = '';
      toast(`Die „${nm}“ läuft vom Stapel! Heuere in der Taverne Besatzung an.`, 'good'); break;
    }
    case 'repair': for (const x of S.fleet) { const st = shipStats(x), cost = Math.round((st.maxHp - x.hp) * 1.4 + (100 - x.sails) * SHIPS[x.ci].L * .8); if (S.gold >= cost) { S.gold -= cost; x.hp = st.maxHp; x.sails = 100; } } toast('Die Zimmerleute haben ganze Arbeit geleistet.', 'good'); break;
    case 'sel': PORT.sel = +t.dataset.i; break;
    case 'flagship': { const [x] = S.fleet.splice(PORT.sel, 1); S.fleet.unshift(x); PORT.sel = 0; break; }
    case 'sellship': { if (S.fleet.length < 2) return; const v = shipValue(s); S.gold += v; S.fleet.splice(PORT.sel, 1); PORT.sel = 0; const cap = fleetCapacity(); while (cargoUsed() > cap) { const k = Object.keys(S.cargo).find(k => S.cargo[k] > 0); S.cargo[k]--; } toast(`Verkauft für ${fmt(v)} Taler.`); break; }
    case 'paint': s.paint[t.dataset.k] = t.dataset.c; break;
    case 'paintall': for (const x of S.fleet) x.paint = Object.assign({}, s.paint); toast('Die ganze Flotte trägt jetzt diese Farben.'); break;
    case 'fbg': S.flag.bg = t.dataset.v; break;
    case 'fem': S.flag.emblem = t.dataset.v; break;
    case 'hire': { const cost = p.haven ? 8 : 14; for (const x of S.fleet) { const need = shipStats(x).crewMax - x.crew, n = Math.min(need, Math.floor(S.gold / cost)); x.crew += n; S.gold -= n * cost; } toast('Neue Männer kommen an Bord.', 'good'); break; }
    case 'marque': S.career = 'privateer'; S.patron = p.nat; S.rep[p.nat] += 10; for (const n of NATION_IDS) if (atWar(p.nat, n)) S.rep[n] = Math.min(S.rep[n], -15); toast(`Du segelst nun mit Kaperbrief von ${NATIONS[p.nat].name}!`, 'good'); break;
    case 'unmarque': S.career = 'trader'; S.patron = null; toast('Kaperbrief zurückgegeben. Du bist wieder freier Händler.'); break;
    case 'pardon': { const c = 2500 + Math.max(0, -S.rep[p.nat]) * 60; S.gold -= c; S.career = 'trader'; S.rep[p.nat] = 0; toast('Begnadigt! Ein neues Leben als ehrlicher Händler.', 'good'); break; }
    case 'gopirate': S.career = 'pirate'; S.patron = null; for (const n of NATION_IDS) S.rep[n] = Math.min(S.rep[n], -40); toast('Die schwarze Flagge weht! Du bist jetzt Pirat.', 'warn'); break;
    case 'home': S.home = p.id; toast(`${p.name} ist jetzt dein Heimathafen.`); break;
    case 'save': saveGame(); return;
    default: return;
  }
  renderPort();
}
function portInput(e) {
  const t = e.target, a = t.dataset.act, s = S.fleet[PORT.sel];
  if (t.id === 'sname') { s.name = t.value.slice(0, 28) || s.name; return; }
  if (t.id === 'bname') { PORT.build.name = t.value; return; }
  if (a === 'paintc') { s.paint[t.dataset.k] = t.value; if (e.type === 'change') renderPort(); else previewShow($('#port .pvslot'), s.ci, s.paint, playerFlag()); }
  if (a === 'fcol') { S.flag[t.dataset.k] = t.value; drawFlag($('#flagcv'), S.flag); if (e.type === 'change') renderPort(); }
  if (a === 'ownflag') { S.ownFlag = t.checked; renderPort(); }
}

// ---------- Begegnungen ----------
function fleetDesc(f) { return f.ships.map(s => `${SHIPS[s.ci].name} „${esc(s.name)}“`).join(', '); }
function attackConsequence(f) {
  if (f.type === 'pirate') return { text: 'Piratenjagd bringt dir Ansehen bei allen Nationen.', becomesPirate: false };
  if (S.career === 'pirate') return { text: 'Beute ist Beute – die Bruderschaft wird stolz sein.', becomesPirate: false };
  if (S.career === 'privateer' && atWar(S.patron, f.nat)) return { text: `Eine rechtmäßige Prise unter dem Kaperbrief von ${NATIONS[S.patron].name}. Es winkt Prisengeld.`, becomesPirate: false };
  if (S.career === 'privateer') return { text: `${NATIONS[f.nat].name} ist nicht im Krieg mit ${NATIONS[S.patron].name}. Dein Kaperbrief verfällt – du wirst zum Piraten!`, becomesPirate: true };
  return { text: 'Als freier Händler macht dich dieser Überfall zum Piraten. Alle Nationen werden dich jagen!', becomesPirate: true };
}
function openEncounter(f, theyAttack) {
  G.mode = 'encounter'; P.path = []; P.goal = null; W.marker.visible = false; updatePathLine();
  const who = f.type === 'pirate' ? 'Piraten' : f.type === 'navy' ? `Kriegsschiffe (${NATIONS[f.nat].name})` : `Handelsschiffe (${NATIONS[f.nat].name})`;
  const mine = S.fleet.map(s => SHIPS[s.ci].guns).reduce((a, b) => a + b, 0), theirs = f.ships.map(s => SHIPS[s.ci].guns).reduce((a, b) => a + b, 0);
  const odds = `Kanonen: deine Flotte ${mine} · Gegner ${theirs}`;
  if (theyAttack) {
    const myS = fleetSpeed(S.fleet), thS = fleetSpeed(f.ships);
    const chance = clamp(.45 + (myS - thS) * .12 + ENV.night * .25, .08, .92);
    showModal({ title: `${who} stellen euch!`, html: `<p>${fleetDesc(f)}</p><p>${odds}</p><p>Fluchtchance: ${Math.round(chance * 100)} %</p>`, buttons: [
      { label: 'Gefecht annehmen', cls: 'go', fn: () => startBattle(f) },
      { label: 'Fliehen', fn: () => { if (Math.random() < chance) { f.cooldown = 30; f.chasing = false; G.mode = 'world'; toast('Ihr seid entkommen!', 'good'); } else { toast('Die Flucht misslingt – sie holen euch ein!', 'warn'); startBattle(f); } } }
    ] });
  } else {
    const c = attackConsequence(f);
    showModal({ title: `${who} in Reichweite`, html: `<p>${fleetDesc(f)}</p><p>${odds}</p><p class="${c.becomesPirate ? 'warn' : ''}">${c.text}</p>`, buttons: [
      { label: 'Angreifen', cls: c.becomesPirate ? 'warn' : 'go', fn: () => { if (c.becomesPirate) { S.career = 'pirate'; S.patron = null; for (const n of NATION_IDS) S.rep[n] = Math.min(S.rep[n], -40); toast('Du bist jetzt ein Pirat!', 'warn'); rebuildFleetModels(); } startBattle(f); } },
      { label: 'Abdrehen', fn: () => { f.cooldown = 20; G.mode = 'world'; } }
    ] });
  }
}
