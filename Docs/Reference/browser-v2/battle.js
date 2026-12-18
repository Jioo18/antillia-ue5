// ================= Seegefecht mit Flottensteuerung =================
'use strict';
const AMMO = { round: { name: 'Rundkugel', short: 'Rund', range: 420 }, chain: { name: 'Kettenkugel', short: 'Kette', range: 240 }, grape: { name: 'Kartätsche', short: 'Kartätsche', range: 150 } };
const SAILS = [{ v: 1, n: 'Volle Segel' }, { v: .6, n: 'Gefechtssegel' }, { v: .12, n: 'Beigedreht' }];
const BT = 2.4; // Gefechts-Zeitraffer für Geschwindigkeit
const B = { scene: null, cam: null, ships: [], balls: [], pending: [], sel: new Set(), speed: 1, yaw: 0, pitch: .55, dist: 260, target: new THREE.Vector3(), follow: null, t: 0, over: false, checkT: 0, f: null, inspect: null };

function initBattleScene() {
  if (B.scene) return;
  const sc = B.scene = new THREE.Scene(); sc.fog = new THREE.FogExp2(0x9fb8cc, .00042);
  B.cam = new THREE.PerspectiveCamera(45, innerWidth / innerHeight, 1, 12000);
  sc.add(makeSky());
  B.lightD = new THREE.DirectionalLight(0xffffff, 1); sc.add(B.lightD, B.lightD.target);
  B.lightD.castShadow = true; B.lightD.shadow.mapSize.set(2048, 2048);
  const sc2 = B.lightD.shadow.camera; sc2.left = sc2.bottom = -170; sc2.right = sc2.top = 170; sc2.near = 10; sc2.far = 1400; B.lightD.shadow.bias = -.0008;
  B.hemi = new THREE.HemisphereLight(0xbfd8ff, 0x445533, .5); sc.add(B.hemi);
  const wg = new THREE.PlaneGeometry(4000, 4000, 260, 260); wg.rotateX(-Math.PI / 2);
  B.wmat = makeWaterMaterial({ amp: .5, scale: .55 });
  B.water = new THREE.Mesh(wg, B.wmat); sc.add(B.water);
  const shg = new THREE.PlaneGeometry(700, 700); shg.rotateX(-Math.PI / 2);
  B.shadowPlane = new THREE.Mesh(shg, new THREE.ShadowMaterial({ opacity: .28 })); B.shadowPlane.receiveShadow = true; B.shadowPlane.position.y = .35; sc.add(B.shadowPlane);
  B.smoke = new Particles(sc, 6000, false); B.fire = new Particles(sc, 2000, true);
  B.ballMesh = new THREE.InstancedMesh(new THREE.SphereGeometry(.35, 6, 4), IRON_MAT, 800); B.ballMesh.frustumCulled = false; sc.add(B.ballMesh);
  B.orderLines = new THREE.LineSegments(new THREE.BufferGeometry(), new THREE.LineBasicMaterial({ color: 0x9fffe0, transparent: true, opacity: .6 })); B.orderLines.frustumCulled = false; sc.add(B.orderLines);
  // Kielwasser
  B.wake = new THREE.Mesh(new THREE.BufferGeometry(), new THREE.ShaderMaterial({
    uniforms: { uT: { value: 0 }, uL: { value: 1 } }, transparent: true, depthWrite: false,
    vertexShader: `attribute float a;attribute float e;varying float vA;varying float vE;varying vec3 vW;void main(){vA=a;vE=e;vec4 w=modelMatrix*vec4(position,1.);vW=w.xyz;gl_Position=projectionMatrix*viewMatrix*w;}`,
    fragmentShader: `uniform float uT,uL;varying float vA;varying float vE;varying vec3 vW;${GLSL_NOISE}void main(){float n=vn(vW.xz*.45+uT*.2)*.6+vn(vW.xz*1.6-uT*.3)*.4;float edge=1.-pow(abs(vE),3.);float a=vA*edge*smoothstep(.5,.85,n+vA*.2);gl_FragColor=vec4(vec3(.92,.96,1.)*uL,a*.65);}`
  }));
  B.wake.frustumCulled = false; sc.add(B.wake);
}
function waveH(x, z, t) { const a = B.wmat.uniforms.uAmp.value; return (Math.sin(x * .071 + z * .031 + t * 1.05) * .55 + Math.sin(-x * .042 + z * .083 + t * .83) * .4 + Math.sin(x * .12 - z * .1 + t * 1.6) * .22) * a; }

function arcMesh(r0, r1, side) {
  const g = new THREE.RingGeometry(r0, r1, 24, 1, side > 0 ? -.5 : Math.PI - .5, 1); g.rotateX(-Math.PI / 2);
  const m = new THREE.Mesh(g, new THREE.MeshBasicMaterial({ color: 0x66ffcc, transparent: true, opacity: .13, depthWrite: false, side: THREE.DoubleSide }));
  m.visible = false; B.scene.add(m); return m;
}
function makeBattleShip(d, side, x, z, heading, nat) {
  const st = shipStats(d), c = SHIPS[d.ci];
  const flag = side === 0 ? playerFlag() : { nat: nat };
  const m = buildShip(d.ci, d.paint, flag); B.scene.add(m);
  const ring = new THREE.Mesh(new THREE.RingGeometry(c.L * .55, c.L * .55 + 1.6, 40), new THREE.MeshBasicMaterial({ color: side ? 0xff6655 : 0x66ffcc, transparent: true, opacity: .55, depthWrite: false }));
  ring.rotation.x = -Math.PI / 2; ring.visible = false; B.scene.add(ring);
  const el = document.createElement('div'); el.className = 'blab ' + (side ? 'foe' : 'own');
  el.innerHTML = `<span class="n">${esc(d.name)}</span><span class="bar hp"><b></b></span><span class="bar sl"><b></b></span><span class="bar cr"><b></b></span><span class="st"></span>`; $('#labels').appendChild(el);
  const g2 = Math.ceil(st.guns / 2);
  const s = {
    d, st, side, x, z, heading, speed: st.spd * .514 * BT * .6, model: m, ring, el, order: null, mode: side ? 'free' : 'manual', ammo: 'round', sail: 1,
    reload: { '-1': rnd(0, 2), '1': rnd(0, 2) }, guns: { '-1': g2, '1': g2 }, gunsMax: g2, fire: true, struck: false, sunk: false, sinkT: 0, captured: false, lost: false,
    board: null, boardT: 0, crew0: d.crew, nat, flee: false, escaped: false,
    morale: side ? (B.f.type === 'pirate' ? 85 : B.f.type === 'merchant' ? 55 : 80) : 90, water: 0, leak: 0, burn: 0, rudder: 100, masts: c.masts ? Array(c.masts).fill(100) : [], trail: [], lastHit: 0
  };
  s.arcs = [arcMesh(c.L * .5, AMMO.round.range, 1), arcMesh(c.L * .5, AMMO.round.range, -1)];
  return s;
}
function startBattle(f) {
  initBattleScene();
  G.mode = 'battle'; B.f = f; B.over = false; B.speed = 1; B.t = 0; B.sel.clear(); B.follow = null; B.inspect = null; B.pending = []; B.balls = []; B.smoke.clear(); B.fire.clear();
  for (const s of B.ships) { B.scene.remove(s.model, s.ring, ...s.arcs); s.el.remove(); }
  B.ships = [];
  B.wind = { dir: W.wind.dir, str: W.wind.str };
  B.wmat.uniforms.uAmp.value = .35 + W.wind.str * .35;
  let h0 = 0; if (Math.abs(angDiff(h0, B.wind.dir)) < .9) h0 = B.wind.dir + 1.3;
  const fwd = [Math.sin(h0), Math.cos(h0)], side = [Math.cos(h0), -Math.sin(h0)];
  S.fleet.forEach((d, i) => { const k = i * 85; B.ships.push(makeBattleShip(d, 0, -side[0] * 300 - fwd[0] * k, -side[1] * 300 - fwd[1] * k, h0, null)); });
  const h1 = h0 + (Math.random() < .5 ? Math.PI : 0) + rnd(-.4, .4);
  f.ships.forEach((d, i) => { const k = i * 85; B.ships.push(makeBattleShip(d, 1, side[0] * 300 + fwd[0] * (120 - k), side[1] * 300 + fwd[1] * (120 - k), h1, f.type === 'pirate' ? 'PIR' : f.nat)); });
  for (const s of B.ships) if (s.side === 1 && f.type === 'merchant') s.flee = true;
  B.sel.add(B.ships[0]); B.follow = B.ships[0];
  B.target.set(B.ships[0].x, 0, B.ships[0].z); B.yaw = h0 + Math.PI + .6; B.dist = 280; B.pitch = .5;
  $('#hud').classList.remove('on'); $('#bhud').classList.add('on'); chartOpen(false); invOpen(false);
  for (const l of W.labels) l.el.style.display = 'none';
  buildBattleHUD();
  toast(f.type === 'merchant' ? 'Die Handelsschiffe versuchen zu entkommen!' : 'Klar Schiff zum Gefecht!', 'warn');
  AUDIO.init();
}

// ---------- Steuerung der Schiffe ----------
function maxSpd(s) { return s.st.spd * .514 * BT; }
function sailCap(s) { if (!s.masts.length) return 100; return s.masts.filter(m => m > 0).length / s.masts.length * 100; }
function rigOf(s) { const r = SHIPS[s.d.ci].rig; return r === 'gaff' || r === 'lateen' ? 'fa' : 'square'; }
function engageHeading(s, T) {
  const rng = AMMO[s.ammo].range * .62, dx = T.x - s.x, dz = T.z - s.z, dist = Math.hypot(dx, dz), br = Math.atan2(dx, dz);
  if (dist > rng * 1.7) { const off = angDiff(br, s.heading) > 0 ? .35 : -.35; return br + off; }
  let best = null, bc = 1e9;
  for (const sg of [-1, 1]) {
    let h = br - sg * Math.PI / 2; if (dist < rng * .6) h -= sg * .35; else if (dist > rng * 1.05) h += sg * .3;
    const c = Math.abs(angDiff(s.heading, h)) + (polar(angDiff(h, B.wind.dir), rigOf(s)) < .25 ? 2 : 0) + (s.guns[sg] < s.gunsMax * .4 ? 1.2 : 0) + (s.reload[sg] > 3 ? .6 : 0);
    if (c < bc) { bc = c; best = h; }
  }
  return best;
}
function nearestFoe(s, activeOnly = true) { let b = null, bd = 1e9; for (const o of B.ships) { if (o.side === s.side || o.sunk || o.escaped || (activeOnly && o.struck)) continue; const d = Math.hypot(o.x - s.x, o.z - s.z); if (d < bd) { bd = d; b = o; } } return [b, bd]; }
function shipAI(s) {
  if (s.flee) {
    const [o, d] = nearestFoe(s); if (!o) return s.heading;
    let h = Math.atan2(s.x - o.x, s.z - o.z); if (polar(angDiff(h, B.wind.dir), 'square') < .5) h = B.wind.dir + Math.PI + (angDiff(B.wind.dir + Math.PI, h) > 0 ? .6 : -.6);
    if (d > 1100) { s.escaped = true; toast(`„${s.d.name}“ ist entkommen.`); }
    return h;
  }
  const [o] = nearestFoe(s); if (!o) return s.heading;
  if (s.side === 1 && B.f.type === 'pirate' && !s.board && !o.board && s.d.crew > o.d.crew * 1.4 && Math.hypot(o.x - s.x, o.z - s.z) < (SHIPS[s.d.ci].L + SHIPS[o.d.ci].L) / 2 + 30) {
    s.ammo = 'grape';
    if (Math.hypot(o.x - s.x, o.z - s.z) < (SHIPS[s.d.ci].L + SHIPS[o.d.ci].L) / 2 + 12) { startBoarding(s, o); toast(`Piraten entern die „${o.d.name}“!`, 'warn'); }
    return Math.atan2(o.x - s.x, o.z - s.z);
  }
  if (s.side === 1) { const d = Math.hypot(o.x - s.x, o.z - s.z); s.ammo = d < 140 && o.d.crew > 40 ? 'grape' : (B.f.type === 'pirate' && s.d.crew < o.d.crew * .7) || (o.d.sails > 70 && d < 230 && Math.random() < .002) ? 'chain' : s.ammo === 'chain' && o.d.sails > 40 && d < 230 ? 'chain' : 'round'; }
  return engageHeading(s, o);
}
function updateShip(s, dt) {
  if (s.sunk) { s.sinkT += dt; s.model.position.y -= dt * (.6 + s.sinkT * .15); s.model.rotation.z += dt * .05 * (s.d.id % 2 ? 1 : -1); s.model.rotation.x += dt * .02; if (s.sinkT > 14) s.model.visible = false; return; }
  if (s.escaped) { s.model.visible = false; return; }
  let want = s.heading, sailF = s.sail;
  if (s.struck || s.board) sailF = 0;
  else if (s.order && s.order.type === 'move') { want = Math.atan2(s.order.x - s.x, s.order.z - s.z); if (Math.hypot(s.order.x - s.x, s.order.z - s.z) < 25) s.order = null; }
  else if (s.order && s.order.type === 'attack') { const T = s.order.t; if (T.sunk || T.struck || T.escaped) s.order = null; else want = engageHeading(s, T); }
  else if (s.order && s.order.type === 'follow') {
    const L = s.order.t; if (L.sunk || L.struck) s.order = null; else {
      const k = s.order.k, gap = 75 * k, px = L.x - Math.sin(L.heading) * gap, pz = L.z - Math.cos(L.heading) * gap, d = Math.hypot(px - s.x, pz - s.z);
      want = d > 15 ? Math.atan2(px - s.x, pz - s.z) : L.heading;
      const ahead = (px - s.x) * Math.sin(L.heading) + (pz - s.z) * Math.cos(L.heading);
      sailF = ahead < -10 ? .12 : ahead < 20 ? L.sail * .9 : 1;
    }
  }
  else if (s.mode === 'free') want = shipAI(s);
  const rel = angDiff(s.heading, B.wind.dir);
  const sails = Math.min(s.d.sails, sailCap(s));
  const v = maxSpd(s) * Math.max(.1, polar(rel, rigOf(s))) * sailF * (.25 + .75 * sails / 100) * B.wind.str * (1 - s.water / 220);
  s.speed = lerp(s.speed, v, clamp(dt * .35, 0, 1));
  const tr = s.st.turn * Math.PI / 180 * 1.3 * (.3 + .7 * clamp(s.speed / (maxSpd(s) * .45), 0, 1)) * Math.max(.25, s.rudder / 100);
  const d = angDiff(s.heading, want); s.heading += clamp(d, -tr * dt, tr * dt);
  s.x += Math.sin(s.heading) * s.speed * dt; s.z += Math.cos(s.heading) * s.speed * dt;
  // Lecks, Pumpen, Feuer
  const cr = crewRatio(s);
  s.water = clamp(s.water + (s.leak - (s.leak > 0 || s.water > 0 ? .25 + .9 * cr : 0)) * dt, 0, 100);
  s.leak = Math.max(0, s.leak - .015 * cr * dt);
  if (s.water >= 100) { toast(`„${s.d.name}“ läuft voll Wasser!`, s.side ? 'good' : 'warn'); sinkShip(s); return; }
  if (s.burn > 0) {
    s.d.hp -= s.burn * 9 * dt; s.morale = Math.max(0, s.morale - s.burn * .8 * dt);
    if (Math.random() < dt * (.18 + .45 * cr)) s.burn = Math.max(0, s.burn - 1);
    else if (Math.random() < dt * .05) s.burn = Math.min(3, s.burn + 1);
    if (s.burn >= 3 && Math.random() < dt * .006) { toast(`Die Pulverkammer der „${s.d.name}“ explodiert!`, s.side ? 'good' : 'warn'); for (let k = 0; k < 80; k++) B.fire.emit(s.x + rnd(-6, 6), rnd(2, 10), s.z + rnd(-6, 6), rnd(-20, 20), rnd(10, 45), rnd(-20, 20), rnd(4, 9), 6, rnd(.6, 1.6), 1, .6, .2, 1); sinkShip(s); return; }
    const L = SHIPS[s.d.ci].L;
    if (Math.random() < dt * 14 * s.burn) { const lz = rnd(-.35, .35) * L, cx = s.x + Math.sin(s.heading) * lz, cz = s.z + Math.cos(s.heading) * lz; B.fire.emit(cx, SHIPS[s.d.ci].F + rnd(0, 2), cz, rnd(-1, 1), rnd(3, 7), rnd(-1, 1), rnd(1.5, 3), 1.5, rnd(.5, 1), 1, .5, .15, 1); B.smoke.emit(cx, SHIPS[s.d.ci].F + 3, cz, rnd(-1, 1), rnd(3, 6), rnd(-1, 1), 3, 5, 6, .15, .13, .12, .55); }
    if (s.d.hp <= 0) { sinkShip(s); return; }
  }
  if (s.morale < 100 && B.t - s.lastHit > 8) s.morale = Math.min(100, s.morale + dt * .6);
  // Feuer
  if (!s.struck && s.fire) for (const sg of [-1, 1]) {
    s.reload[sg] -= dt; if (s.reload[sg] > 0 || s.guns[sg] <= 0) continue;
    const sideAng = s.heading + sg * Math.PI / 2, rng = AMMO[s.ammo].range;
    let tgt = null, td = 1e9;
    for (const o of B.ships) {
      if (o.side === s.side || o.sunk || o.struck || o.escaped) continue;
      const dx = o.x - s.x, dz = o.z - s.z, dist = Math.hypot(dx, dz); if (dist > rng) continue;
      if (Math.abs(angDiff(sideAng, Math.atan2(dx, dz))) > .5) continue;
      const pref = s.order && s.order.t === o ? -1e5 : 0;
      if (dist + pref < td) { td = dist + pref; tgt = o; }
    }
    if (tgt) fireBroadside(s, sg, tgt);
  }
}
function crewRatio(s) { return clamp(s.d.crew / s.st.crewMax, 0, 1); }
function reloadTime(s) { const cr = crewRatio(s); return s.st.reload * (1 + Math.max(0, .6 - cr) * 1.5) * (1.45 - .45 * s.morale / 100); }
function fireBroadside(s, sg, T) {
  const cr = crewRatio(s), c = SHIPS[s.d.ci];
  const guns = Math.max(1, Math.round(s.guns[sg] * clamp(cr / .55, .2, 1)));
  s.reload[sg] = reloadTime(s) * rnd(.95, 1.1);
  const dist = Math.hypot(T.x - s.x, T.z - s.z), rng = AMMO[s.ammo].range;
  const pHit = clamp(.88 - .6 * dist / rng, .08, .92) * clamp(SHIPS[T.d.ci].L / 40, .55, 1.25) * (.65 + .35 * cr) * (.75 + .25 * s.morale / 100) * (s.ammo === 'grape' ? 1.15 : 1);
  const camD = B.cam.position.distanceTo(new THREE.Vector3(s.x, 0, s.z));
  for (let i = 0; i < guns; i++) {
    const lz = (rnd(-.32, .3)) * c.L, lx = sg * c.B * .55, ly = c.F * .55 + (c.decks > 1 ? (i % c.decks) * c.F * .3 - c.F * .15 : 0);
    B.pending.push({ t: i / guns * .9 + rnd(0, .08), s, T, sg, lx, ly, lz, pHit, dist, ammo: s.ammo, cal: s.st.cal });
  }
  AUDIO.boom(clamp(140 / (camD + 40), .03, .9) * (s.side ? .8 : 1));
  if (guns > 6) AUDIO.boom(clamp(110 / (camD + 40), .02, .7), .35);
}
function spawnBall(p) {
  const s = p.s, T = p.T; if (s.sunk) return;
  const cv = Math.cos(s.heading), sv = Math.sin(s.heading);
  const ox = s.x + p.lx * cv + p.lz * sv, oz = s.z - p.lx * sv + p.lz * cv, oy = p.ly + waveH(s.x, s.z, B.t) * .5;
  const dx = Math.sin(s.heading + p.sg * Math.PI / 2), dz = Math.cos(s.heading + p.sg * Math.PI / 2);
  for (let k = 0; k < 3; k++) B.fire.emit(ox + dx * 1.5, oy, oz + dz * 1.5, dx * rnd(8, 20), rnd(0, 2), dz * rnd(8, 20), rnd(1.5, 3), 6, .16, 1, .65, .25, 1);
  for (let k = 0; k < 4; k++) B.smoke.emit(ox + dx * rnd(1, 4), oy + rnd(-.5, 1), oz + dz * rnd(1, 4), dx * rnd(3, 9) + rnd(-1, 1), rnd(.3, 1.4), dz * rnd(3, 9) + rnd(-1, 1), rnd(2.5, 4.5), rnd(2.5, 5), rnd(6, 11), .82, .8, .76, .55);
  const hit = Math.random() < p.pHit && !T.sunk;
  let tx, ty, tz;
  if (hit) { const tc = Math.cos(T.heading), ts = Math.sin(T.heading), lz = rnd(-.4, .4) * SHIPS[T.d.ci].L, lx = rnd(-.3, .3) * SHIPS[T.d.ci].B; tx = T.x + lx * tc + lz * ts; tz = T.z - lx * ts + lz * tc; ty = p.ammo === 'chain' ? rnd(8, SHIPS[T.d.ci].L * .5) : rnd(.3, SHIPS[T.d.ci].F); }
  else { const lead = T.speed * p.dist / 170; tx = T.x + Math.sin(T.heading) * lead + rnd(-30, 30); tz = T.z + Math.cos(T.heading) * lead + rnd(-30, 30); ty = 0; }
  const D = Math.hypot(tx - ox, tz - oz);
  B.balls.push({ ox, oy, oz, tx, ty, tz, t: 0, T: D / 170 + .05, arc: D * .035, hit, tgt: T, ammo: p.ammo, cal: p.cal, dist: p.dist, from: s });
}
function applyHit(b) {
  const T = b.tgt; if (T.sunk) return;
  const st = T.st, c = SHIPS[T.d.ci], rng = AMMO[b.ammo].range, pen = b.cal * 14 * (1 - .5 * b.dist / rng), pf = clamp(pen / st.armor, .2, 1.3), d = T.d;
  // Längsbestreichen (Raking): Schuss von Bug oder Heck
  const fromAng = Math.abs(angDiff(T.heading, Math.atan2(b.from.x - T.x, b.from.z - T.z)));
  const sternRake = fromAng > Math.PI - .42, bowRake = fromAng < .42, rake = sternRake ? 2 : bowRake ? 1.6 : 1;
  const sideHit = angDiff(T.heading, Math.atan2(b.from.x - T.x, b.from.z - T.z)) > 0 ? 1 : -1;
  const crew0 = d.crew;
  if (b.ammo === 'round') {
    d.hp -= b.cal * 3.2 * pf * rnd(.7, 1.3) * (rake > 1 ? 1.25 : 1);
    if (Math.random() < .5 * rake) d.crew -= Math.ceil(b.cal / 10 * st.crewProt * rnd(.4, 1.8) * rake);
    d.sails -= .12;
    if (Math.random() < .045 * rake * pf && T.guns[sideHit] > 0) { T.guns[sideHit]--; }
    if (Math.random() < .012 * pf) T.burn = Math.max(T.burn, 1);
    if (b.ty < c.F * .35 && Math.random() < .3 * pf) T.leak += b.cal * .025;
    if (sternRake && Math.random() < .22) T.rudder = Math.max(0, T.rudder - 25);
    if (T.masts.length && Math.random() < .03) hitMast(T, b.cal * 2.5);
  } else if (b.ammo === 'chain') {
    d.sails -= b.cal * .2 * rnd(.6, 1.4); d.hp -= b.cal * .4; if (Math.random() < .2) d.crew -= 1;
    if (T.masts.length && Math.random() < .25) hitMast(T, b.cal * 1.2);
  } else { d.crew -= b.cal * .3 * st.crewProt * rnd(.5, 1.5) * (rake > 1 ? 1.4 : 1); d.hp -= b.cal * .3; }
  d.crew = Math.max(0, Math.round(d.crew)); d.sails = clamp(d.sails, 0, 100);
  const lost = crew0 - d.crew;
  T.morale = Math.max(0, T.morale - lost * 120 / st.crewMax - (rake > 1 ? .6 : .15)); T.lastHit = B.t;
  for (let k = 0; k < 5; k++) B.smoke.emit(b.tx, b.ty, b.tz, rnd(-4, 4), rnd(2, 8), rnd(-4, 4), rnd(.4, .9), -.1, rnd(.8, 1.6), .35, .25, .15, 1);
  B.smoke.emit(b.tx, b.ty, b.tz, 0, 1, 0, 2, 3, 3, .5, .48, .45, .5);
  const camD = B.cam.position.distanceTo(new THREE.Vector3(b.tx, b.ty, b.tz)); if (Math.random() < .5) AUDIO.hit(clamp(60 / (camD + 20), .01, .5));
  if (d.hp <= 0) sinkShip(T);
}
function hitMast(T, dmg) {
  const alive = T.masts.map((m, i) => [m, i]).filter(([m]) => m > 0); if (!alive.length) return;
  const [, i] = pick(alive); T.masts[i] -= dmg;
  if (T.masts[i] <= 0) {
    T.masts[i] = 0; const mm = T.model.userData.masts[i];
    if (mm) { mm.m.visible = false; if (mm.sg) mm.sg.visible = false; for (const j of mm.jibs) j.visible = false; for (const tp of mm.top || []) tp.visible = false; }
    T.morale = Math.max(0, T.morale - 8);
    toast(`Mast der „${T.d.name}“ geht über Bord!`, T.side ? 'good' : 'warn');
    for (let k = 0; k < 20; k++) B.smoke.emit(T.x + rnd(-8, 8), .5, T.z + rnd(-8, 8), rnd(-3, 3), rnd(4, 10), rnd(-3, 3), rnd(1, 2), -.2, rnd(1, 2), .9, .95, 1, .8);
  }
}
function sinkShip(T) {
  if (T.sunk) return; T.sunk = true; T.d.hp = 0; T.ring.visible = false; B.sel.delete(T); for (const a of T.arcs) a.visible = false;
  toast(`„${T.d.name}“ sinkt!`, T.side ? 'good' : 'warn');
  for (let k = 0; k < 40; k++) B.smoke.emit(T.x + rnd(-10, 10), rnd(0, 6), T.z + rnd(-10, 10), rnd(-3, 3), rnd(2, 6), rnd(-3, 3), rnd(3, 6), 4, rnd(5, 9), .25, .23, .2, .6);
  for (let k = 0; k < 30; k++) B.fire.emit(T.x + rnd(-8, 8), rnd(1, 8), T.z + rnd(-8, 8), rnd(-5, 5), rnd(4, 14), rnd(-5, 5), rnd(2, 5), 4, rnd(.4, 1.2), 1, .55, .2, 1);
  AUDIO.boom(.8); AUDIO.boom(.6, .25);
}
function strike(T) { if (T.struck) return; T.struck = true; T.order = null; T.model.userData.flag.visible = false; toast(`„${T.d.name}“ streicht die Flagge!`, T.side ? 'good' : 'warn'); }
function startBoarding(s, T) { s.board = T; T.board = s; s.boardInit = true; T.boardInit = false; s.boardT = 0; s.order = null; toast(`„${s.d.name}“ entert die „${T.d.name}“!`); }
function updateBoarding(s, dt) {
  const T = s.board; if (!T || T.board !== s) return;
  if (T.sunk || s.sunk) { s.board = T.board = null; s.boardInit = false; return; }
  s.boardT += dt;
  const dx = T.x - s.x, dz = T.z - s.z, d = Math.hypot(dx, dz), want = (SHIPS[s.d.ci].B + SHIPS[T.d.ci].B) * .6 + 2;
  if (d > want) { s.x += dx / d * dt * 6; s.z += dz / d * dt * 6; }
  if (Math.random() < dt * 8) B.smoke.emit(lerp(s.x, T.x, .5) + rnd(-6, 6), rnd(2, 5), lerp(s.z, T.z, .5) + rnd(-6, 6), rnd(-1, 1), rnd(.5, 2), rnd(-1, 1), 1.2, 2, 2.5, .85, .85, .82, .5);
  if (s.boardT < 1) return; s.boardT -= 1;
  if (T.struck) { capture(s, T); return; }
  const a = s.d.crew * rnd(.8, 1.2) * (.6 + .4 * s.morale / 100), b = T.d.crew * rnd(.8, 1.2) * 1.15 * (.6 + .4 * T.morale / 100);
  T.d.crew = Math.max(0, Math.round(T.d.crew - a * .07)); s.d.crew = Math.max(0, Math.round(s.d.crew - b * .06));
  T.morale = Math.max(0, T.morale - 3); s.morale = Math.max(0, s.morale - 2);
  if (T.d.crew <= Math.max(3, T.crew0 * .08) || T.morale < 8) capture(s, T);
  else if (s.d.crew <= Math.max(3, s.crew0 * .08)) capture(T, s);
}
function capture(winner, loser) {
  winner.board = loser.board = null; winner.boardInit = loser.boardInit = false; loser.struck = true; loser.captured = true; loser.model.userData.flag.visible = false;
  if (loser.side === 0) { loser.lost = true; B.sel.delete(loser); toast(`Die „${loser.d.name}“ wurde geentert und ist verloren!`, 'warn'); }
  else toast(`Die „${loser.d.name}“ ist gekapert!`, 'good');
}
function separate() {
  for (let i = 0; i < B.ships.length; i++) for (let j = i + 1; j < B.ships.length; j++) {
    const a = B.ships[i], b = B.ships[j]; if (a.sunk || b.sunk || a.escaped || b.escaped || a.board === b) continue;
    const dx = b.x - a.x, dz = b.z - a.z, d = Math.hypot(dx, dz), min = (SHIPS[a.d.ci].L + SHIPS[b.d.ci].L) * .32;
    if (d < min && d > .01) { const p = (min - d) / 2; a.x -= dx / d * p; a.z -= dz / d * p; b.x += dx / d * p; b.z += dz / d * p; a.speed *= .97; b.speed *= .97; }
  }
}
function battleStep(dt) {
  B.t += dt;
  for (const s of B.ships) updateShip(s, dt);
  for (const s of B.ships) if (s.board && s.boardInit) updateBoarding(s, dt);
  separate();
  for (let i = B.pending.length - 1; i >= 0; i--) { const p = B.pending[i]; p.t -= dt; if (p.t <= 0) { spawnBall(p); B.pending.splice(i, 1); } }
  for (let i = B.balls.length - 1; i >= 0; i--) {
    const b = B.balls[i]; b.t += dt; if (b.t < b.T) continue;
    if (b.hit && !b.tgt.sunk) applyHit(b);
    else { for (let k = 0; k < 8; k++) B.smoke.emit(b.tx + rnd(-1, 1), .3, b.tz + rnd(-1, 1), rnd(-2, 2), rnd(6, 14), rnd(-2, 2), rnd(.6, 1.4), -.2, rnd(.6, 1.2), .9, .95, 1, .8); }
    B.balls.splice(i, 1);
  }
  B.checkT += dt;
  if (B.checkT > 1) {
    B.checkT = 0;
    for (const s of B.ships) {
      if (s.sunk || s.struck || s.escaped) continue;
      const hr = s.d.hp / s.st.maxHp, cr = s.d.crew / s.st.crewMax;
      if (s.side === 1 && (hr < .16 || cr < .18 || s.morale < 12) && Math.random() < (B.f.type === 'pirate' ? .1 : .25)) strike(s);
      if (s.side === 0 && s.d.crew <= 2) { s.lost = true; strike(s); }
    }
    checkBattleEnd();
  }
}
function checkBattleEnd() {
  if (B.over) return;
  const foes = B.ships.filter(s => s.side === 1 && !s.sunk && !s.struck && !s.escaped), mine = B.ships.filter(s => s.side === 0 && !s.sunk && !s.lost);
  if (!mine.length) endBattle('defeat'); else if (!foes.length) endBattle('victory');
  const canRetreat = foes.every(f => mine.every(m => Math.hypot(f.x - m.x, f.z - m.z) > 650));
  const rb = $('#bretreat'); if (rb) { rb.disabled = !canRetreat; rb.title = canRetreat ? '' : 'Feinde sind zu nah (650 m)'; }
}

// ---------- Ende des Gefechts ----------
function endBattle(kind) {
  B.over = true; B.speed = 0;
  const f = B.f;
  const enemies = B.ships.filter(s => s.side === 1), mine = B.ships.filter(s => s.side === 0);
  const sunk = enemies.filter(s => s.sunk), prizes = enemies.filter(s => !s.sunk && s.struck && !s.escaped && (kind === 'victory' || s.captured));
  const lost = mine.filter(s => s.sunk || s.lost);
  let gold = 0; const lines = [];
  const hits = sunk.length + prizes.length;
  if (hits) {
    if (f.type === 'pirate') { for (const n of NATION_IDS) S.rep[n] = Math.min(100, S.rep[n] + 3 * hits); lines.push('Alle Nationen danken dir für die Piratenjagd.'); }
    else { S.rep[f.nat] = Math.max(-100, S.rep[f.nat] - 8 * hits); if (S.career === 'privateer' && atWar(S.patron, f.nat)) { S.rep[S.patron] = Math.min(100, S.rep[S.patron] + 4 * hits); } }
  }
  if (kind === 'victory' || prizes.length) {
    const lootFrac = (prizes.length + sunk.length * .3) / Math.max(1, enemies.length);
    gold += Math.round(f.gold * lootFrac);
    let room = fleetCapacity() - cargoUsed();
    for (const [g, q] of Object.entries(f.cargo)) { const take = Math.min(room, Math.round(q * prizes.length / Math.max(1, enemies.length))); if (take > 0) { S.cargo[g] = (S.cargo[g] || 0) + take; room -= take; lines.push(`Beute: ${take} Lasten ${GOODS.find(x => x.id === g).name}`); } }
    if (S.career === 'privateer' && f.type !== 'pirate' && atWar(S.patron, f.nat)) { const pm = Math.round(enemies.filter(e => e.sunk || e.struck).reduce((a, e) => a + shipValue(e.d) * .25, 0)); gold += pm; lines.push(`Prisengeld von ${NATIONS[S.patron].name}: ${fmt(pm)} Taler`); }
    if (f.type === 'pirate') { const bounty = enemies.filter(e => e.sunk || e.struck).length * 600; gold += bounty; lines.push(`Kopfgeld für Piraten: ${fmt(bounty)} Taler`); }
  }
  S.gold += gold; S.stats.sunk += sunk.length; S.stats.captured += prizes.length;
  const killed = mine.reduce((a, s) => a + Math.max(0, s.crew0 - s.d.crew), 0);
  for (const s of lost) S.fleet.splice(S.fleet.indexOf(s.d), 1);
  for (const s of mine) s.d.sails = Math.max(5, Math.min(s.d.sails, sailCap(s) + 20));
  const title = kind === 'victory' ? 'Sieg!' : kind === 'defeat' ? 'Niederlage' : 'Rückzug';
  const prizeHTML = prizes.map((p, i) => `<label class="chk prize"><input type="checkbox" data-i="${i}" ${S.fleet.length + i < 6 && S.fleet.length ? 'checked' : ''} ${!S.fleet.length ? 'disabled' : ''}> ${shipLine(p.d)} übernehmen <small>(sonst Verkauf als Prise: ${fmt(shipValue(p.d) * .6)} Taler)</small></label>`).join('');
  showModal({ title, html: `<p>Versenkt: ${sunk.length} · Gekapert: ${prizes.length}${lost.length ? ` · Eigene Schiffe verloren: ${lost.length}` : ''} · Gefallene Seeleute: ${killed}</p><p>Erbeutet: ${fmt(gold)} Taler</p>${lines.map(l => `<p>${l}</p>`).join('')}${prizeHTML ? `<h3>Prisen</h3>${prizeHTML}<p class="hint">Max. 6 Schiffe in der Flotte. Übernommene Prisen kommen mit einer kleinen Prisenbesatzung.</p>` : ''}`, buttons: [{
    label: 'Weiter', cls: 'go', fn: () => {
      prizes.forEach((p, i) => {
        const cb = document.querySelector(`#modal input[data-i="${i}"]`);
        if (cb && cb.checked && S.fleet.length < 6 && S.fleet.length) { p.d.crew = Math.max(8, Math.round(p.st.crewMax * .25)); p.d.hp = Math.max(p.d.hp, p.st.maxHp * .2); S.fleet.push(p.d); }
        else S.gold += Math.round(shipValue(p.d) * .6);
      });
      leaveBattle(kind);
    }
  }] });
}
function leaveBattle(kind) {
  const f = B.f;
  for (const s of B.ships) { B.scene.remove(s.model, s.ring, ...s.arcs); s.el.remove(); }
  const gone = new Set(B.ships.filter(s => s.side === 1 && (s.sunk || s.struck)).map(s => s.d));
  f.ships = f.ships.filter(s => !gone.has(s));
  B.ships = []; B.wake.geometry.setDrawRange(0, 0);
  $('#bhud').classList.remove('on'); $('#hud').classList.add('on');
  if (!f.ships.length) removeAI(f); else { f.cooldown = 40; f.chasing = false; for (const m of f.models) W.scene.remove(m); f.models = f.ships.slice(0, 3).map(s => { const m = buildShip(s.ci, s.paint, { nat: f.type === 'pirate' ? 'PIR' : f.nat }); m.scale.setScalar(WS); W.scene.add(m); return m; }); }
  if (!S.fleet.length) {
    const home = PORTS.find(p => p.id === S.home) || PORTS[0];
    S.gold = Math.round(S.gold / 2); S.cargo = {};
    S.fleet.push(makeShip(SHIP_BY_ID.sloop, { name: 'Zweite Chance', paint: NAT_PAINT.MER, frame: 'cedar', plank: 'cedar', crewFrac: .6 }));
    P.x = home.dx; P.z = home.dz;
    showModal({ title: 'Schiffbruch', html: `<p>Deine Flotte ist verloren. Treibgut und Glück bringen dich zurück nach ${esc(home.name)}. Die Hälfte deines Goldes ist dahin – aber ein kleines Schiff wartet auf dich.</p>`, buttons: [{ label: 'Weitersegeln', cls: 'go' }] });
  }
  const cap = fleetCapacity(); while (cargoUsed() > cap) { const k = Object.keys(S.cargo).find(k => S.cargo[k] > 0); S.cargo[k]--; }
  for (const k of Object.keys(S.cargo)) if (!S.cargo[k]) delete S.cargo[k];
  rebuildFleetModels(); P.trail = [];
  G.mode = 'world'; refreshHUD(); saveGame(true);
}

// ---------- Gefechts-Oberfläche ----------
const pct = (v, m) => Math.round(clamp(v / m * 100, 0, 100));
function pointOfSail(s) { const a = Math.abs(angDiff(s.heading, B.wind.dir)) * 180 / Math.PI; return a < 35 ? 'im Wind' : a < 60 ? 'hart am Wind' : a < 100 ? 'halber Wind' : a < 150 ? 'raumschots' : 'vor dem Wind'; }
function statusChips(s) {
  const c = [];
  if (s.sunk) return '<i class="ch bad">gesunken</i>';
  if (s.lost) return '<i class="ch bad">verloren</i>';
  if (s.captured) return '<i class="ch">gekapert</i>';
  if (s.struck) return '<i class="ch">Flagge gestrichen</i>';
  if (s.board) c.push('<i class="ch bad">Enterkampf</i>');
  if (s.burn) c.push(`<i class="ch bad">Feuer ${'I'.repeat(s.burn)}</i>`);
  if (s.leak > .05 || s.water > 2) c.push(`<i class="ch warn">Leck · ${Math.round(s.water)} % Wasser</i>`);
  if (s.rudder < 100) c.push(`<i class="ch warn">Ruder ${s.rudder} %</i>`);
  const bm = s.masts.filter(m => m <= 0).length; if (bm) c.push(`<i class="ch warn">${bm} Mast${bm > 1 ? 'en' : ''} verloren</i>`);
  if (s.morale < 30) c.push('<i class="ch bad">Moral bricht</i>');
  return c.join('');
}
function buildBattleHUD() {
  const mine = B.ships.filter(s => s.side === 0);
  $('#bcards').innerHTML = mine.map((s, i) => `<button class="bcard" data-i="${i}"><b>${i + 1} · ${esc(s.d.name)}</b><small>${SHIPS[s.d.ci].name}</small><div class="cg"></div><div class="chips"></div></button>`).join('');
  $('#bcards').querySelectorAll('.bcard').forEach((el, i) => { el.onclick = (e) => { const s = mine[i]; if (s.sunk || s.lost) return; if (!e.shiftKey) B.sel.clear(); B.sel.add(s); B.inspect = null; }; el.ondblclick = () => { B.follow = mine[i]; }; mine[i].card = el; });
}
function cardGrid(s) {
  const st = s.st;
  return `<span>Rumpf</span>${bar(s.d.hp, st.maxHp, 'hp')}<em>${pct(s.d.hp, st.maxHp)} %</em>
  <span>Segel</span>${bar(Math.min(s.d.sails, sailCap(s)), 100, 'sl')}<em>${Math.round(Math.min(s.d.sails, sailCap(s)))} %</em>
  <span>Crew</span>${bar(s.d.crew, st.crewMax, 'cr')}<em>${s.d.crew}/${st.crewMax}</em>
  <span>Moral</span>${bar(s.morale, 100, 'mo')}<em>${Math.round(s.morale)}</em>
  <span>Bb · Stb</span><span class="rl"><i style="width:${clamp(100 - s.reload[-1] / reloadTime(s) * 100, 0, 100)}%"></i><i style="width:${clamp(100 - s.reload[1] / reloadTime(s) * 100, 0, 100)}%"></i></span><em>${s.guns[-1]}·${s.guns[1]}</em>`;
}
function detailHTML(s) {
  const st = s.st, c = SHIPS[s.d.ci], foe = s.side === 1;
  const kn = s.speed / (.514 * BT);
  const ord = s.order ? (s.order.type === 'move' ? 'Kurs auf Wegpunkt' : s.order.type === 'attack' ? `Angriff auf „${esc(s.order.t.d.name)}“` : `Kiellinie hinter „${esc(s.order.t.d.name)}“`) : s.mode === 'free' ? 'Frei angreifen' : 'Kurs halten';
  return `<div class="dh ${foe ? 'foe' : ''}">${flagCanvasHTML(foe ? { nat: s.nat } : playerFlag(), 34)}<div><b>${esc(s.d.name)}</b><small>${c.name} · ${WOODS[s.d.frame].name}/${WOODS[s.d.plank].name}</small></div></div>
  <div class="dgrid">
   <span>Rumpf</span>${bar(s.d.hp, st.maxHp, 'hp')}<em>${Math.max(0, Math.round(s.d.hp))}/${st.maxHp}</em>
   <span>Segel</span>${bar(Math.min(s.d.sails, sailCap(s)), 100, 'sl')}<em>${Math.round(Math.min(s.d.sails, sailCap(s)))} %</em>
   <span>Masten</span>${bar(s.masts.filter(m => m > 0).length, Math.max(1, s.masts.length), 'sl')}<em>${s.masts.filter(m => m > 0).length}/${s.masts.length}</em>
   <span>Besatzung</span>${bar(s.d.crew, st.crewMax, 'cr')}<em>${s.d.crew}/${st.crewMax}</em>
   <span>Moral</span>${bar(s.morale, 100, 'mo')}<em>${Math.round(s.morale)} %</em>
   <span>Wasser</span>${bar(s.water, 100, 'wa')}<em>${Math.round(s.water)} %</em>
   <span>Ruder</span>${bar(s.rudder, 100, 'hp')}<em>${s.rudder} %</em>
   <span>Kanonen Bb</span>${bar(s.guns[-1], s.gunsMax, 'gu')}<em>${s.guns[-1]}/${s.gunsMax}</em>
   <span>Kanonen Stb</span>${bar(s.guns[1], s.gunsMax, 'gu')}<em>${s.guns[1]}/${s.gunsMax}</em>
   <span>Laden Bb</span>${bar(reloadTime(s) - Math.max(0, s.reload[-1]), reloadTime(s), 'rl2')}<em>${s.reload[-1] > 0 ? s.reload[-1].toFixed(1) + ' s' : 'bereit'}</em>
   <span>Laden Stb</span>${bar(reloadTime(s) - Math.max(0, s.reload[1]), reloadTime(s), 'rl2')}<em>${s.reload[1] > 0 ? s.reload[1].toFixed(1) + ' s' : 'bereit'}</em>
  </div>
  <p class="dl">${kn.toFixed(1)} kn · ${pointOfSail(s)} · ${st.cal}-Pfünder · Panzerung ${st.armor}</p>
  ${foe ? '' : `<p class="dl">${AMMO[s.ammo].name} · ${SAILS.find(x => x.v === s.sail).n} · ${ord}${s.fire ? '' : ' · Feuer gehalten'}</p>`}
  <div class="chips">${statusChips(s)}</div>`;
}
function battleHUDTick() {
  for (const s of B.ships) if (s.card) {
    const c = s.card;
    c.classList.toggle('sel', B.sel.has(s)); c.classList.toggle('dead', s.sunk || s.lost);
    c.querySelector('.cg').innerHTML = cardGrid(s); c.querySelector('.chips').innerHTML = statusChips(s);
  }
  const sel = [...B.sel][0];
  const show = B.inspect && !B.inspect.sunk ? B.inspect : sel;
  const dp = $('#bdetail'); if (show) { dp.style.display = ''; dp.innerHTML = detailHTML(show); } else dp.style.display = 'none';
  document.querySelectorAll('#bcmd [data-ammo]').forEach(b => b.classList.toggle('on', !!sel && sel.ammo === b.dataset.ammo));
  document.querySelectorAll('#bcmd [data-sail]').forEach(b => b.classList.toggle('on', !!sel && sel.sail === +b.dataset.sail));
  const fb = $('#bcmd [data-cmd="free"]'); if (fb) fb.classList.toggle('on', !!sel && sel.mode === 'free');
  const hb = $('#bcmd [data-cmd="hold"]'); if (hb) hb.classList.toggle('on', !!sel && !sel.fire);
  const eb = $('#bcmd [data-cmd="board"]'); if (eb) eb.disabled = !sel || !boardCandidate(sel);
  document.querySelectorAll('#bspeed button').forEach(b => b.classList.toggle('on', +b.dataset.sp === B.speed));
  const wa = $('#bwind'); if (wa) wa.style.transform = `rotate(${(B.wind.dir - B.yaw) * 180 / Math.PI + 180}deg)`;
}
function boardCandidate(s) {
  if (s.sunk || s.lost || s.board) return null;
  let best = null;
  for (const o of B.ships) { if (o.side === s.side || o.sunk || o.escaped || o.captured) continue; const d = Math.hypot(o.x - s.x, o.z - s.z); if (d < (SHIPS[s.d.ci].L + SHIPS[o.d.ci].L) / 2 + 18 && (o.struck || o.speed < 5 || s.speed < 5)) best = o; }
  return best;
}
function battleCmd(e) {
  const t = e.target.closest('button'); if (!t) return;
  const sel = [...B.sel];
  if (t.dataset.ammo) for (const s of sel) s.ammo = t.dataset.ammo;
  if (t.dataset.sail) for (const s of sel) s.sail = +t.dataset.sail;
  if (t.dataset.sp !== undefined) B.speed = +t.dataset.sp;
  const c = t.dataset.cmd;
  if (c === 'line' && sel.length > 1) { const L = sel[0]; sel.slice(1).forEach((s, i) => s.order = { type: 'follow', t: L, k: i + 1 }); toast('Kiellinie hinter der „' + L.d.name + '“'); }
  if (c === 'line' && sel.length === 1) { const mine = B.ships.filter(s => s.side === 0 && !s.sunk && !s.lost && s !== sel[0]); mine.forEach((s, i) => s.order = { type: 'follow', t: sel[0], k: i + 1 }); toast('Ganze Flotte in Kiellinie hinter der „' + sel[0].d.name + '“'); }
  if (c === 'free') { const on = !(sel[0] && sel[0].mode === 'free'); for (const s of sel) { s.mode = on ? 'free' : 'manual'; if (on) s.order = null; } }
  if (c === 'hold') { const on = sel[0] && sel[0].fire; for (const s of sel) s.fire = !on; }
  if (c === 'board') for (const s of sel) { const T = boardCandidate(s); if (T) startBoarding(s, T); }
  if (c === 'all') { B.sel.clear(); B.ships.filter(s => s.side === 0 && !s.sunk && !s.lost).forEach(s => B.sel.add(s)); }
  if (c === 'retreat' && !t.disabled) endBattle('retreat');
  if (c === 'sound') t.textContent = AUDIO.toggle() ? 'Ton an' : 'Ton aus';
  battleHUDTick();
}
function battlePickShip(mx, my) {
  let best = null, bd = 1e9;
  for (const s of B.ships) {
    if (s.sunk || s.escaped) continue; _v.set(s.x, 6, s.z).project(B.cam); if (_v.z > 1) continue;
    const sx = (_v.x * .5 + .5) * innerWidth, sy = (-_v.y * .5 + .5) * innerHeight;
    const r = Math.max(22, SHIPS[s.d.ci].L * 1.2 * innerHeight / B.cam.position.distanceTo(_v.set(s.x, 0, s.z)) * .6);
    const d = Math.hypot(sx - mx, sy - my); if (d < r && d < bd) { bd = d; best = s; }
  }
  return best;
}
function battleGround(mx, my, cam) { const ray = new THREE.Raycaster(); ray.setFromCamera(new THREE.Vector2(mx / innerWidth * 2 - 1, -my / innerHeight * 2 + 1), cam); const t = -ray.ray.origin.y / ray.ray.direction.y; return t > 0 ? ray.ray.origin.clone().addScaledVector(ray.ray.direction, t) : null; }
function battleLeftClick(mx, my, shift) {
  const s = battlePickShip(mx, my);
  if (s && s.side === 0 && !s.lost) { if (!shift) B.sel.clear(); B.sel.add(s); B.inspect = null; }
  else if (s && s.side === 1) B.inspect = s;
  else if (!shift && !s) { B.sel.clear(); B.inspect = null; }
}
function battleRightClick(mx, my) {
  const sel = [...B.sel].filter(s => !s.sunk && !s.lost); if (!sel.length) return;
  const s = battlePickShip(mx, my);
  if (s && s.side === 1) { for (const o of sel) { o.order = { type: 'attack', t: s }; } toast(`Angriff auf die „${s.d.name}“`); return; }
  const p = battleGround(mx, my, B.cam); if (!p) return;
  const cx = sel.reduce((a, o) => a + o.x, 0) / sel.length, cz = sel.reduce((a, o) => a + o.z, 0) / sel.length;
  const dir = Math.atan2(p.x - cx, p.z - cz), px = Math.cos(dir), pz = -Math.sin(dir);
  sel.forEach((o, i) => { const k = (i - (sel.length - 1) / 2) * 70; o.order = { type: 'move', x: p.x + px * k, z: p.z + pz * k }; });
}
function battleBoxSelect(x0, y0, x1, y1, shift) {
  if (!shift) B.sel.clear();
  const a = Math.min(x0, x1), b = Math.max(x0, x1), c = Math.min(y0, y1), d = Math.max(y0, y1);
  for (const s of B.ships) { if (s.side || s.sunk || s.lost) continue; _v.set(s.x, 4, s.z).project(B.cam); const sx = (_v.x * .5 + .5) * innerWidth, sy = (-_v.y * .5 + .5) * innerHeight; if (sx >= a && sx <= b && sy >= c && sy <= d) B.sel.add(s); }
}
function updateWake(t) {
  const pos = [], al = [], ed = [], idx = [];
  for (const s of B.ships) {
    if (s.sunk || s.escaped) continue;
    const L = SHIPS[s.d.ci].L, Bm = SHIPS[s.d.ci].B;
    const sx = s.x - Math.sin(s.heading) * L * .45, sz = s.z - Math.cos(s.heading) * L * .45;
    const last = s.trail[0];
    if (!last || Math.hypot(last.x - sx, last.z - sz) > 3) { s.trail.unshift({ x: sx, z: sz, h: s.heading, t: B.t, v: s.speed }); if (s.trail.length > 45) s.trail.pop(); }
    const n = s.trail.length; if (n < 2) continue;
    const base = pos.length / 3;
    for (let i = 0; i < n; i++) {
      const p = i === 0 ? { x: sx, z: sz, h: s.heading, t: B.t, v: s.speed } : s.trail[i], age = B.t - p.t, w = Bm * .3 + age * .5;
      const nx = Math.cos(p.h), nz = -Math.sin(p.h), a = clamp(1 - age / 22, 0, 1) * clamp(p.v / 8, 0, 1) * (i === 0 ? .5 : 1);
      pos.push(p.x - nx * w, .45, p.z - nz * w, p.x + nx * w, .45, p.z + nz * w); al.push(a, a); ed.push(-1, 1);
      if (i < n - 1) { const q = base + i * 2; idx.push(q, q + 2, q + 1, q + 1, q + 2, q + 3); }
    }
  }
  const g = B.wake.geometry; g.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); g.setAttribute('a', new THREE.Float32BufferAttribute(al, 1)); g.setAttribute('e', new THREE.Float32BufferAttribute(ed, 1)); g.setIndex(idx); g.setDrawRange(0, idx.length);
  B.wake.material.uniforms.uT.value = t; B.wake.material.uniforms.uL.value = .3 + .7 * ENV.day;
}
const _keys = {};
function updateBattle(dt, tReal) {
  const sp = B.speed; let rem = dt * sp;
  while (rem > 0) { const h = Math.min(rem, 1 / 30); battleStep(h); rem -= h; }
  B.smoke.update(dt * Math.max(sp, .0001), { x: -Math.sin(B.wind.dir) * 4, z: -Math.cos(B.wind.dir) * 4 }); B.fire.update(dt * Math.max(sp, .0001));
  B.smoke.mat.uniforms.uLight.value = .35 + .65 * ENV.day;
  const t = B.t;
  for (const s of B.ships) {
    if (!s.sunk) {
      const y = waveH(s.x, s.z, t), yf = waveH(s.x + Math.sin(s.heading) * 10, s.z + Math.cos(s.heading) * 10, t), ys = waveH(s.x + Math.cos(s.heading) * 6, s.z - Math.sin(s.heading) * 6, t);
      const heel = s.struck ? .08 : clamp(angDiff(s.heading, B.wind.dir), -1.5, 1.5) * -.035 * s.sail * B.wind.str;
      s.model.position.set(s.x, y * .8 - s.water * .02, s.z); s.model.rotation.set((y - yf) * .06, s.heading, (ys - y) * .1 + heel + s.water * .0015, 'YXZ');
      animateShip(s.model, tReal, angDiff(s.heading, B.wind.dir), s.struck ? .2 : s.sail);
      if (s.speed > 2 && sp > 0 && Math.random() < dt * 20) { const L = SHIPS[s.d.ci].L; B.smoke.emit(s.x + Math.sin(s.heading) * L * .45 + rnd(-1, 1), .3, s.z + Math.cos(s.heading) * L * .45 + rnd(-1, 1), Math.cos(s.heading) * rnd(-3, 3), .2, -Math.sin(s.heading) * rnd(-3, 3), 1.5, 2.5, 3, .95, .97, 1, .5); }
    }
    s.ring.visible = (B.sel.has(s) || B.inspect === s) && !s.sunk; s.ring.position.set(s.x, .5, s.z);
    s.arcs.forEach((a, k) => {
      const sg = k === 0 ? 1 : -1, on = B.sel.has(s) && !s.sunk && !s.struck;
      a.visible = on; if (!on) return;
      a.position.set(s.x, .6, s.z); a.rotation.y = s.heading; a.scale.setScalar(AMMO[s.ammo].range / AMMO.round.range);
      const ready = s.reload[sg] <= 0 && s.guns[sg] > 0; a.material.color.setHex(ready ? 0x66ffcc : 0xe8c46a); a.material.opacity = ready ? .16 : .08;
    });
  }
  updateWake(tReal);
  const m4 = new THREE.Matrix4(); let n = 0;
  for (const b of B.balls) { if (n >= 800) break; const u = b.t / b.T; m4.makeTranslation(lerp(b.ox, b.tx, u), lerp(b.oy, b.ty, u) + 4 * b.arc * u * (1 - u), lerp(b.oz, b.tz, u)); B.ballMesh.setMatrixAt(n++, m4); }
  B.ballMesh.count = n; B.ballMesh.instanceMatrix.needsUpdate = true;
  const lp = [];
  for (const s of B.sel) { if (!s.order || s.sunk) continue; const tx = s.order.type === 'move' ? s.order.x : s.order.t.x, tz = s.order.type === 'move' ? s.order.z : s.order.t.z; lp.push(s.x, 1, s.z, tx, 1, tz); }
  B.orderLines.geometry.dispose(); const g = new THREE.BufferGeometry(); g.setAttribute('position', new THREE.Float32BufferAttribute(lp, 3)); B.orderLines.geometry = g;
  const pan = 300 * dt * (B.dist / 260);
  const fx = -Math.sin(B.yaw), fz = -Math.cos(B.yaw);
  if (_keys.w || _keys.arrowup) { B.target.x += fx * pan; B.target.z += fz * pan; B.follow = null; }
  if (_keys.s || _keys.arrowdown) { B.target.x -= fx * pan; B.target.z -= fz * pan; B.follow = null; }
  if (_keys.a || _keys.arrowleft) { B.target.x += fz * pan; B.target.z -= fx * pan; B.follow = null; }
  if (_keys.d || _keys.arrowright) { B.target.x -= fz * pan; B.target.z += fx * pan; B.follow = null; }
  if (_keys.q) B.yaw += dt * 1.2; if (_keys.e) B.yaw -= dt * 1.2;
  if (B.follow && !B.follow.sunk) B.target.lerp(new THREE.Vector3(B.follow.x, 0, B.follow.z), 1 - Math.pow(.05, dt));
  const cp = Math.cos(B.pitch), spp = Math.sin(B.pitch);
  B.cam.position.set(B.target.x + Math.sin(B.yaw) * cp * B.dist, Math.max(4, spp * B.dist), B.target.z + Math.cos(B.yaw) * cp * B.dist);
  B.cam.lookAt(B.target.x, 8, B.target.z);
  B.water.position.set(Math.round(B.target.x / 20) * 20, 0, Math.round(B.target.z / 20) * 20);
  B.shadowPlane.position.set(B.target.x, .35, B.target.z);
  const sc = B.lightD.shadow.camera, ext = clamp(B.dist * .75, 90, 320); if (sc.right !== ext) { sc.left = sc.bottom = -ext; sc.right = sc.top = ext; sc.updateProjectionMatrix(); }
  for (const s of B.ships) {
    _v.set(s.x, SHIPS[s.d.ci].L * .95 + 4, s.z).project(B.cam);
    if (_v.z > 1 || s.escaped || (s.sunk && s.sinkT > 6)) { s.el.style.display = 'none'; continue; }
    s.el.style.display = ''; s.el.style.transform = `translate(${(_v.x * .5 + .5) * innerWidth}px,${(-_v.y * .5 + .5) * innerHeight}px) translate(-50%,-100%)`;
    const bs = s.el.querySelectorAll('.bar b'); bs[0].style.width = pct(s.d.hp, s.st.maxHp) + '%'; bs[1].style.width = Math.min(s.d.sails, sailCap(s)) + '%'; bs[2].style.width = pct(s.d.crew, s.st.crewMax) + '%';
    const stt = s.sunk ? 'sinkt' : s.captured ? 'gekapert' : s.struck ? 'Flagge gestrichen' : s.board ? 'Enterkampf' : s.burn ? 'brennt!' : s.water > 30 ? 'sinkt tiefer' : '';
    const se = s.el.querySelector('.st'); if (se.textContent !== stt) se.textContent = stt;
    s.el.classList.toggle('sel', B.sel.has(s) || B.inspect === s);
  }
}
