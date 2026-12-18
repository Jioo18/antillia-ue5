// ================= Hauptprogramm =================
'use strict';
const G = { mode: 'title', r: null, clock: new THREE.Clock(), hudT: 0, titleHour: 17.2 };
const SAVE_KEY = 'antillia-save-1';

function newGame(o) {
  const rep = {}; for (const n of NATION_IDS) rep[n] = 0;
  if (o.career === 'privateer') { rep[o.patron] = 20; for (const n of NATION_IDS) if (atWar(o.patron, n)) rep[n] = -20; }
  if (o.career === 'pirate') for (const n of NATION_IDS) rep[n] = -50;
  S = { captain: o.captain, career: o.career, patron: o.patron || null, rep, gold: o.career === 'trader' ? 2500 : o.career === 'privateer' ? 2000 : 1500, home: o.home, time: 8, fleet: [], cargo: {}, flag: Object.assign({}, o.flag), ownFlag: false, markets: newMarkets(), stats: { sunk: 0, captured: 0, traded: 0 }, inPort: null };
  const paint = o.career === 'pirate' ? Object.assign({}, NAT_PAINT.PIR) : { hull: '#2f2620', stripe: '#c79a3a', sail: '#efe6d2', bottom: '#b8733d' };
  const cls = o.career === 'trader' ? 'schooner' : o.career === 'privateer' ? 'brigantine' : 'sloop';
  S.fleet.push(makeShip(SHIP_BY_ID[cls], { name: o.shipName || 'Fortuna', paint, frame: 'cedar', plank: 'cedar' }));
  if (o.career === 'pirate') S.cargo.rum = 20;
  const home = PORTS.find(p => p.id === o.home);
  P.x = home.dx; P.z = home.dz; P.heading = 0; P.path = []; P.trail = [];
}
function saveGame(quiet) {
  try { localStorage.setItem(SAVE_KEY, JSON.stringify({ S, P: { x: P.x, z: P.z, h: P.heading }, uid: SHIP_UID, v: 1 })); if (!quiet) toast('Spiel gespeichert.', 'good'); }
  catch (e) { if (!quiet) toast('Speichern ist in diesem Browser nicht möglich.', 'warn'); }
}
function loadGame() {
  try { const d = JSON.parse(localStorage.getItem(SAVE_KEY)); if (!d || !d.S) return false; S = d.S; P.x = d.P.x; P.z = d.P.z; P.heading = d.P.h; SHIP_UID = d.uid || 1000; S.inPort = null; return true; }
  catch (e) { return false; }
}
function hasSave() { try { return !!localStorage.getItem(SAVE_KEY); } catch (e) { return false; } }

// ---------- HUD ----------
function refreshHUD() {
  if (!S) return;
  $('#hdate').textContent = dateStr(S.time); $('#hclock').textContent = clockStr(S.time);
  $('#hgold').textContent = fmt(S.gold); $('#hcargo').textContent = `${cargoUsed()}/${fleetCapacity()}`;
  $('#hcrew').textContent = S.fleet.reduce((a, s) => a + s.crew, 0);
  const key = JSON.stringify(playerFlag()) + S.career;
  if ($('#hcareer').dataset.k !== key) { $('#hcareer').dataset.k = key; $('#hcareer').innerHTML = flagCanvasHTML(playerFlag(), 34) + `<span>${esc(S.captain)}<small>${careerName()}</small></span>`; }
  const fk = S.fleet.map(s => s.id + ':' + Math.round(s.hp) + ':' + s.crew + s.name).join();
  if ($('#hfleet').dataset.k !== fk) { $('#hfleet').dataset.k = fk; $('#hfleet').innerHTML = S.fleet.map(s => { const st = shipStats(s); return `<div class="fc"><b>${esc(s.name)}</b><small>${SHIPS[s.ci].name}</small><div class="igrid"><span>Rumpf</span>${bar(s.hp, st.maxHp, 'hp')}<em>${Math.round(s.hp / st.maxHp * 100)} %</em><span>Crew</span>${bar(s.crew, st.crewMax, 'cr')}<em>${s.crew}/${st.crewMax}</em></div></div>`; }).join(''); }
  document.querySelectorAll('#hspeed button').forEach(b => b.classList.toggle('on', +b.dataset.ts === W.timeScale));
  const np = G.mode === 'world' ? nearPort() : null;
  const eb = $('#henter'); eb.style.display = np ? '' : 'none'; if (np) { eb.textContent = `${np.name} anlaufen`; eb.onclick = () => tryEnterPort(np); }
  $('#hwind').style.transform = `rotate(${(W.wind.dir - W.yaw) * 180 / Math.PI + 180}deg)`;
  $('#hwinds').textContent = ['Flaute', 'leichte Brise', 'frische Brise', 'steife Brise'][clamp(Math.floor((W.wind.str - .6) / .12), 0, 3)];
}

// ---------- Titelbildschirm ----------
const T = { career: 'trader', patron: 'ENG', home: 'portroyal', flag: { bg: 'hsplit', c1: '#1d2b44', c2: '#b8862f', emblem: 'star', ec: '#f4efe0' } };
function renderTitle() {
  const homes = PORTS.filter(p => T.career === 'pirate' ? p.haven : T.career === 'privateer' ? p.nat === T.patron : !p.haven);
  if (!homes.find(p => p.id === T.home)) T.home = homes[0].id;
  if (T.career === 'pirate') T.flag = { bg: 'plain', c1: '#111111', c2: '#eeeeee', emblem: 'skull', ec: '#eeeeee' };
  const car = [['trader', 'Freier Händler', 'Unabhängig, neutral zu allen Nationen. Startet mit einem Schoner und dem größten Geldbeutel.'], ['privateer', 'Freibeuter', 'Segelt mit Kaperbrief einer Nation und kapert legal deren Feinde. Startet mit einer Brigantine.'], ['pirate', 'Pirat', 'Alles ist Beute – aber jede Marine jagt dich. Nur Nassau und Tortuga nehmen dich auf.']];
  $('#tform').innerHTML = `
   <label>Name des Kapitäns</label><input id="tname" maxlength="26" value="${esc($('#tname') ? $('#tname').value : 'Kapitän Morgenstern')}">
   <label>Name deines ersten Schiffs</label><input id="tship" maxlength="26" value="${esc($('#tship') ? $('#tship').value : 'Fortuna')}">
   <label>Laufbahn</label><div class="cars">${car.map(([k, n, d]) => `<button data-car="${k}" class="${T.career === k ? 'on' : ''}"><b>${n}</b><span>${d}</span></button>`).join('')}</div>
   ${T.career === 'privateer' ? `<label>Kaperbrief von</label><div class="nats">${NATION_IDS.map(n => `<button data-nat="${n}" class="${T.patron === n ? 'on' : ''}">${flagCanvasHTML({ nat: n }, 36)}${NATIONS[n].name}</button>`).join('')}</div>` : ''}
   <label>Heimathafen</label><select id="thome">${homes.map(p => `<option value="${p.id}" ${p.id === T.home ? 'selected' : ''}>${p.name} (${NATIONS[p.nat].name})</option>`).join('')}</select>
   <button class="go big" id="tstart">In See stechen</button>`;
}
function startFromTitle(load) {
  AUDIO.init();
  if (load) { if (!loadGame()) { toast('Kein Spielstand gefunden.'); return; } }
  else newGame({ captain: ($('#tname').value || 'Kapitän').trim(), shipName: ($('#tship').value || 'Fortuna').trim(), career: T.career, patron: T.patron, home: $('#thome').value, flag: T.flag });
  $('#title').classList.remove('on'); $('#hud').classList.add('on');
  for (const f of [...W.ai]) removeAI(f);
  for (let i = 0; i < 22; i++) spawnAI(true);
  W.target.set(P.x, 0, P.z); W.dist = 150; W.pan.set(0, 0, 0);
  rebuildFleetModels(); G.mode = 'world'; refreshHUD();
  if (!load) { const home = PORTS.find(p => p.id === S.home); openPort(home); showModal({ title: `Willkommen in ${esc(home.name)}, ${esc(S.captain)}!`, html: `<p>Hier ist dein Heimathafen. Kaufe im <b>Markt</b> günstige Erzeugnisse und verkaufe sie dort, wo sie gefragt sind. In der <b>Werft</b> baust du neue Schiffe aus verschiedenen Hölzern, unter <b>Flotte & Design</b> lackierst du sie und entwirfst deine Flagge.</p><p>Auf See: Linksklick setzt Kurs, ein Klick auf einen Hafen- oder Schiffsnamen steuert ihn an. Rechte Maustaste dreht die Kamera, das Mausrad zoomt, <b>M</b> zeigt die ganze Karte.</p>`, buttons: [{ label: 'Verstanden', cls: 'go' }] }); }
}

// ---------- Eingabe ----------
function setupInput() {
  const cv = G.r.domElement; let down = null;
  cv.addEventListener('contextmenu', e => e.preventDefault());
  cv.addEventListener('pointerdown', e => { down = { x: e.clientX, y: e.clientY, b: e.button, moved: false, yaw: G.mode === 'battle' ? B.yaw : W.yaw, pitch: G.mode === 'battle' ? B.pitch : W.pitch }; cv.setPointerCapture(e.pointerId); AUDIO.init(); });
  cv.addEventListener('pointermove', e => {
    if (!down) return; const dx = e.clientX - down.x, dy = e.clientY - down.y;
    if (Math.hypot(dx, dy) > 6) down.moved = true; if (!down.moved) return;
    const rot = down.b === 2 || (down.b === 0 && e.pointerType === 'touch' && G.mode !== 'battle') || down.b === 1;
    if (rot) {
      if (G.mode === 'battle') { B.yaw = down.yaw - dx * .006; B.pitch = clamp(down.pitch + dy * .004, .08, 1.45); }
      else if (G.mode === 'world' || G.mode === 'title') { W.yaw = down.yaw - dx * .006; W.pitch = clamp(down.pitch + dy * .004, .25, 1.5); }
    } else if (G.mode === 'battle' && down.b === 0) { const sb = $('#selbox'); sb.style.display = 'block'; sb.style.left = Math.min(down.x, e.clientX) + 'px'; sb.style.top = Math.min(down.y, e.clientY) + 'px'; sb.style.width = Math.abs(dx) + 'px'; sb.style.height = Math.abs(dy) + 'px'; }
    else if (G.mode === 'world' && down.b === 0) { const k = W.dist / innerHeight * 1.6; const c = Math.cos(W.yaw), s = Math.sin(W.yaw); W.pan.x = (down.px || 0) - (dx * c + dy * s) * k; W.pan.z = (down.pz || 0) - (-dx * s + dy * c) * k; }
  });
  cv.addEventListener('pointerdown', e => { if (down) { down.px = W.pan.x; down.pz = W.pan.z; } });
  cv.addEventListener('pointerup', e => {
    if (!down) return; const d = down; down = null; $('#selbox').style.display = 'none';
    if (G.mode === 'world') { if (!d.moved && d.b === 0) worldPick(e.clientX, e.clientY); }
    else if (G.mode === 'battle') {
      if (d.b === 0 && !d.moved) battleLeftClick(e.clientX, e.clientY, e.shiftKey);
      else if (d.b === 0 && d.moved) battleBoxSelect(d.x, d.y, e.clientX, e.clientY, e.shiftKey);
      else if (d.b === 2 && !d.moved) battleRightClick(e.clientX, e.clientY);
    }
  });
  cv.addEventListener('wheel', e => { e.preventDefault(); const k = Math.exp(e.deltaY * .0012); if (G.mode === 'battle') B.dist = clamp(B.dist * k, 30, 1400); else W.dist = clamp(W.dist * k, 35, 1500); }, { passive: false });
  addEventListener('keydown', e => {
    if (e.target.tagName === 'INPUT' || e.target.tagName === 'SELECT') return;
    const k = e.key.toLowerCase(); _keys[k] = true;
    if (G.mode === 'battle') {
      if (k === ' ') { B.speed = B.speed ? 0 : 1; e.preventDefault(); }
      if (k >= '1' && k <= '6') { const mine = B.ships.filter(s => s.side === 0); const s = mine[+k - 1]; if (s && !s.sunk && !s.lost) { if (!e.shiftKey) B.sel.clear(); B.sel.add(s); } }
      if (k === 'f') B.follow = [...B.sel][0] || null;
    } else if (G.mode === 'world') {
      if (k === ' ') { W.timeScale = W.timeScale ? 0 : 1; e.preventDefault(); }
      if (k === 'm') chartOpen();
      if (k === 'i') invOpen();
      if (k === 'escape') { chartOpen(false); invOpen(false); }
      if (k === 'f') W.pan.set(0, 0, 0);
      if (k === 'e') { const np = nearPort(); if (np) tryEnterPort(np); }
    }
  });
  addEventListener('keyup', e => { _keys[e.key.toLowerCase()] = false; });
  $('#port').addEventListener('click', portClick); $('#port').addEventListener('input', portInput); $('#port').addEventListener('change', portInput);
  $('#bcmd').addEventListener('click', battleCmd); $('#btop').addEventListener('click', battleCmd);
  $('#hspeed').addEventListener('click', e => { const b = e.target.closest('button'); if (b) { W.timeScale = +b.dataset.ts; refreshHUD(); } });
  $('#hmap').onclick = () => chartOpen();
  $('#hinv').onclick = () => invOpen();
  setupChart();
  $('#hsave').onclick = () => saveGame();
  $('#hsound').onclick = e => { e.target.textContent = AUDIO.toggle() ? 'Ton an' : 'Ton aus'; };
  $('#hcenter').onclick = () => W.pan.set(0, 0, 0);
  $('#title').addEventListener('click', e => {
    const c = e.target.closest('[data-car]'), n = e.target.closest('[data-nat]');
    if (c) { T.career = c.dataset.car; if (T.career !== 'pirate' && T.flag.emblem === 'skull') T.flag = { bg: 'hsplit', c1: '#1d2b44', c2: '#b8862f', emblem: 'star', ec: '#f4efe0' }; renderTitle(); }
    if (n) { T.patron = n.dataset.nat; renderTitle(); }
    if (e.target.id === 'tstart') startFromTitle(false);
    if (e.target.id === 'tload') startFromTitle(true);
  });
  $('#title').addEventListener('change', e => { if (e.target.id === 'thome') T.home = e.target.value; });
  document.querySelectorAll('.help').forEach(h => h.onclick = () => h.classList.add('off'));
  addEventListener('resize', onResize);
}
function onResize() {
  G.r.setSize(innerWidth, innerHeight); chartResize();
  for (const c of [W.cam, B.cam]) if (c) { c.aspect = innerWidth / innerHeight; c.updateProjectionMatrix(); }
}

// ---------- Schleife ----------
function frame() {
  requestAnimationFrame(frame);
  const dt = Math.min(G.clock.getDelta(), .1), t = G.clock.elapsedTime;
  if (G.mode === 'battle') {
    updateEnv(S.time % 24);
    applyLighting(B.scene, B.lightD, B.hemi, B.target);
    B.wmat.uniforms.uTime.value = t; B.wmat.uniforms.uDay.value = ENV.day;
    updateBattle(dt, t);
    WIN_MAT.color.setRGB(lerp(.17, 1, ENV.night), lerp(.14, .7, ENV.night), lerp(.1, .3, ENV.night));
    G.hudT += dt; if (G.hudT > .15) { G.hudT = 0; battleHUDTick(); }
    G.r.render(B.scene, B.cam);
    return;
  }
  let hour;
  if (G.mode === 'title') { G.titleHour = (G.titleHour + dt * .12) % 24; if (G.titleHour > 20.5) G.titleHour = 5.3; hour = G.titleHour; W.yaw += dt * .03; }
  else { if (G.mode === 'world') updateTime(dt); hour = S.time % 24; }
  updateEnv(hour);
  if (G.mode === 'world') { updatePlayer(dt); }
  if (G.mode === 'world' || G.mode === 'title') updateAI(G.mode === 'title' ? dt : dt, t);
  if (S) updateFleetModels(dt, t);
  if (G.mode === 'title') { W.target.lerp(new THREE.Vector3(geo(-76.6, 18.1)[0], 0, geo(-76.6, 18.1)[1]), 1); }
  updateWorldCamera(dt);
  applyLighting(W.scene, W.lightD, W.hemi, W.target);
  W.water.material.uniforms.uTime.value = t; W.water.material.uniforms.uDay.value = ENV.day;
  W.townLights.material.opacity = ENV.night * .95;
  WIN_MAT.color.setRGB(lerp(.17, 1, ENV.night), lerp(.14, .7, ENV.night), lerp(.1, .3, ENV.night));
  for (const p of PORTS) if (p.flagMesh && Math.abs(p.x - W.target.x) < 400 && Math.abs(p.z - W.target.z) < 400) { const g = p.flagMesh.geometry.attributes.position, b = p.flagBase; for (let i = 0; i < g.count; i++) g.setZ(i, Math.sin(b[i * 3] * 1.2 - t * 6) * b[i * 3] * .08); g.needsUpdate = true; p.flagMesh.rotation.y = W.wind.dir + Math.PI / 2; }
  W.fx.update(dt * W.timeScale); W.fx.mat.uniforms.uLight.value = .3 + .7 * ENV.day;
  updateClouds(dt, W.cam);
  updateLabels(W.cam);
  if (G.mode === 'port') previewTick(t);
  if (CH.open) { if (G.mode !== 'world') chartOpen(false); else drawChart(); }
  G.invT = (G.invT || 0) + dt; if (G.invT > 1) { G.invT = 0; if (S && G.mode === 'world') renderInv(); }
  G.hudT += dt; if (G.hudT > .25 && S && G.mode !== 'title') { G.hudT = 0; refreshHUD(); }
  G.r.render(W.scene, W.cam);
}

function boot() {
  try {
    G.r = new THREE.WebGLRenderer({ canvas: $('#c'), antialias: true, powerPreference: 'high-performance' });
  } catch (e) { $('#loading').textContent = 'WebGL ist in diesem Browser nicht verfügbar.'; return; }
  G.r.setPixelRatio(Math.min(devicePixelRatio, 1.75)); G.r.setSize(innerWidth, innerHeight); G.r.shadowMap.enabled = true; G.r.shadowMap.type = THREE.PCFSoftShadowMap;
  $('#loading').textContent = 'Karibik wird kartiert…';
  setTimeout(() => {
    buildWorld(G.r);
    // Demo-Zustand für den Titelbildschirm
    newGame({ captain: 'Demo', career: 'trader', home: 'portroyal', flag: T.flag }); S.fleet = []; rebuildFleetModels();
    for (let i = 0; i < 24; i++) spawnAI(true);
    W.dist = 420; W.pitch = .42;
    renderTitle(); if (hasSave()) $('#tcont').innerHTML = '<button class="go" id="tload">Gespeichertes Spiel fortsetzen</button>';
    setupInput(); onResize();
    $('#loading').remove(); $('#title').classList.add('on');
    frame();
  }, 30);
}
boot();
