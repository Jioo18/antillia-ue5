// ================= Weltkarte: Gelände, Navigation, Flotten, Zeit =================
'use strict';
const TR = 2.5;                                   // Geländeraster (Einheiten)
const NX = Math.round((W_MAXX - W_MINX) / TR) + 1, NZ = Math.round((W_MAXZ - W_MINZ) / TR) + 1;
const NAV = 2, GX = Math.ceil(NX / NAV), GZ = Math.ceil(NZ / NAV);  // Navigationsraster = 6 Einheiten
const WS = .17;                                 // Maßstab der Schiffsmodelle auf der Karte
const HOURS_PER_SEC = 1 / 1.4;
let HEIGHT, NAVBLOCK;

function genTerrain() {
  const polys = LAND.map(p => { const pts = p.map(([lo, la]) => geo(lo, la)); let x0 = 1e9, x1 = -1e9, z0 = 1e9, z1 = -1e9; for (const [x, z] of pts) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); z0 = Math.min(z0, z); z1 = Math.max(z1, z); } return { pts, x0, x1, z0, z1 }; });
  const isles = ISLES.map(([lo, la, rx, ry, r]) => { const [x, z] = geo(lo, la); return { x, z, rx: rx * DEG, ry: ry * DEG, c: Math.cos(r), s: Math.sin(r) }; });
  const inPoly = (P, x, z) => { if (x < P.x0 || x > P.x1 || z < P.z0 || z > P.z1) return false; let c = false; const p = P.pts; for (let i = 0, j = p.length - 1; i < p.length; j = i++) { const [xi, zi] = p[i], [xj, zj] = p[j]; if ((zi > z) !== (zj > z) && x < (xj - xi) * (z - zi) / (zj - zi) + xi) c = !c; } return c; };
  const land = new Uint8Array(NX * NZ);
  for (let iz = 0; iz < NZ; iz++) for (let ix = 0; ix < NX; ix++) {
    let x = W_MINX + ix * TR, z = W_MINZ + iz * TR;
    x += (fbm(x * .02, z * .02, 3) - .5) * 14; z += (fbm(x * .02 + 50, z * .02 + 50, 3) - .5) * 14;
    let L = false;
    for (const P of polys) if (inPoly(P, x, z)) { L = true; break; }
    if (!L) for (const e of isles) { const dx = x - e.x, dz = z - e.z, u = (dx * e.c + dz * e.s) / e.rx, v = (-dx * e.s + dz * e.c) / e.ry; if (u * u + v * v < 1) { L = true; break; } }
    land[iz * NX + ix] = L ? 1 : 0;
  }
  // Chamfer-Distanzen
  const dist = (mask) => {
    const d = new Float32Array(NX * NZ), INF = 1e6;
    for (let i = 0; i < d.length; i++) d[i] = mask[i] ? INF : 0;
    const s2 = Math.SQRT2;
    for (let z = 0; z < NZ; z++) for (let x = 0; x < NX; x++) { const i = z * NX + x; if (!d[i]) continue; let v = d[i]; if (x > 0) v = Math.min(v, d[i - 1] + 1); if (z > 0) { v = Math.min(v, d[i - NX] + 1); if (x > 0) v = Math.min(v, d[i - NX - 1] + s2); if (x < NX - 1) v = Math.min(v, d[i - NX + 1] + s2); } d[i] = v; }
    for (let z = NZ - 1; z >= 0; z--) for (let x = NX - 1; x >= 0; x--) { const i = z * NX + x; if (!d[i]) continue; let v = d[i]; if (x < NX - 1) v = Math.min(v, d[i + 1] + 1); if (z < NZ - 1) { v = Math.min(v, d[i + NX] + 1); if (x < NX - 1) v = Math.min(v, d[i + NX + 1] + s2); if (x > 0) v = Math.min(v, d[i + NX - 1] + s2); } d[i] = v; }
    return d;
  };
  const dl = dist(land), sea = land.map(v => 1 - v), ds = dist(sea);
  const banks = [[-77.4, 23.9, 1.6, .9, -.5], [-78.2, 26.75, 1.05, .35, .15], [-80.8, 22.9, 1.3, .3, .1], [-83.2, 21.6, 1.1, .35, 0], [-72.4, 21.55, .7, .35, .1], [-81.3, 15.3, 1.0, .6, 0], [-61.4, 12.6, .3, .6, 0], [-60.2, 17.4, .5, .45, 0]].map(([lo, la, rx, ry, r]) => { const [x, z] = geo(lo, la); return { x, z, rx: rx * DEG, ry: ry * DEG, c: Math.cos(r), s: Math.sin(r) }; });
  HEIGHT = new Float32Array(NX * NZ);
  for (let iz = 0; iz < NZ; iz++) for (let ix = 0; ix < NX; ix++) {
    const i = iz * NX + ix, x = W_MINX + ix * TR, z = W_MINZ + iz * TR;
    let h;
    if (land[i]) {
      const d = dl[i] * TR, n = fbm(x * .012, z * .012, 4), r = 1 - Math.abs(fbm(x * .03 + 9, z * .03, 3) * 2 - 1);
      h = .5 + Math.min(d, 60) * .22 * (.45 + n * 1.3) + Math.max(0, d - 6) * r * r * .22 * n * 2;
      h = Math.min(h, 42);
    } else {
      const d = ds[i] * TR;
      h = -.25 - d * .22 * (.6 + fbm(x * .03, z * .03, 2) * .8);
      for (const e of banks) { const dx = x - e.x, dz = z - e.z, u = (dx * e.c + dz * e.s) / e.rx, v = (-dx * e.s + dz * e.c) / e.ry, q = u * u + v * v; if (q < 1.3) h = Math.max(h, lerp(-1.3 - fbm(x * .05, z * .05, 2) * 1.5, h, smooth(.7, 1.3, q))); }
      h = Math.max(h, -24.5);
    }
    HEIGHT[i] = h;
  }
  NAVBLOCK = new Uint8Array(GX * GZ);
  for (let gz = 0; gz < GZ; gz++) for (let gx = 0; gx < GX; gx++) {
    let b = 0; for (let a = 0; a < 2; a++) for (let c = 0; c < 2; c++) { const ix = Math.min(NX - 1, gx * NAV + a), iz = Math.min(NZ - 1, gz * NAV + c); if (HEIGHT[iz * NX + ix] > -.75) b = 1; }
    NAVBLOCK[gz * GX + gx] = b;
  }
}
function heightAt(x, z) { const ix = clamp(Math.round((x - W_MINX) / TR), 0, NX - 1), iz = clamp(Math.round((z - W_MINZ) / TR), 0, NZ - 1); return HEIGHT[iz * NX + ix]; }
const gcell = (x, z) => [clamp(Math.floor((x - W_MINX) / (TR * NAV)), 0, GX - 1), clamp(Math.floor((z - W_MINZ) / (TR * NAV)), 0, GZ - 1)];
const gcenter = (gx, gz) => [W_MINX + (gx + .5) * TR * NAV, W_MINZ + (gz + .5) * TR * NAV];
function blocked(x, z) { if (x < W_MINX + 10 || x > W_MAXX - 10 || z < W_MINZ + 10 || z > W_MAXZ - 10) return true; const [gx, gz] = gcell(x, z); return NAVBLOCK[gz * GX + gx] === 1; }
function nearestWater(x, z, maxR = 30) {
  const [gx, gz] = gcell(x, z);
  for (let r = 0; r <= maxR; r++) for (let dz = -r; dz <= r; dz++) for (let dx = -r; dx <= r; dx++) {
    if (Math.max(Math.abs(dx), Math.abs(dz)) !== r) continue; const a = gx + dx, b = gz + dz;
    if (a < 2 || b < 2 || a >= GX - 2 || b >= GZ - 2) continue; if (!NAVBLOCK[b * GX + a]) return gcenter(a, b);
  }
  return [x, z];
}
function lineFree(x0, z0, x1, z1) { const d = Math.hypot(x1 - x0, z1 - z0), n = Math.ceil(d / 3); for (let i = 1; i <= n; i++) { const t = i / n; if (blocked(lerp(x0, x1, t), lerp(z0, z1, t))) return false; } return true; }
function findPath(x0, z0, x1, z1) {
  if (lineFree(x0, z0, x1, z1)) return [[x1, z1]];
  let [sx, sz] = gcell(x0, z0); let [tx, tz] = gcell(x1, z1);
  if (NAVBLOCK[tz * GX + tx]) { const w = nearestWater(x1, z1); [tx, tz] = gcell(w[0], w[1]); }
  if (NAVBLOCK[sz * GX + sx]) { const w = nearestWater(x0, z0, 4); [sx, sz] = gcell(w[0], w[1]); }
  const N = GX * GZ, gS = new Float32Array(N).fill(1e9), from = new Int32Array(N).fill(-1), closed = new Uint8Array(N);
  const heap = [], push = (i, f) => { heap.push([f, i]); let k = heap.length - 1; while (k > 0) { const p = (k - 1) >> 1; if (heap[p][0] <= heap[k][0]) break; [heap[p], heap[k]] = [heap[k], heap[p]]; k = p; } };
  const pop = () => { const top = heap[0], last = heap.pop(); if (heap.length) { heap[0] = last; let k = 0; for (;;) { const l = 2 * k + 1, r = l + 1; let m = k; if (l < heap.length && heap[l][0] < heap[m][0]) m = l; if (r < heap.length && heap[r][0] < heap[m][0]) m = r; if (m === k) break; [heap[m], heap[k]] = [heap[k], heap[m]]; k = m; } } return top; };
  const H = (x, z) => Math.hypot(x - tx, z - tz);
  const s = sz * GX + sx, goal = tz * GX + tx; gS[s] = 0; push(s, H(sx, sz));
  const D = [[1, 0, 1], [-1, 0, 1], [0, 1, 1], [0, -1, 1], [1, 1, 1.414], [1, -1, 1.414], [-1, 1, 1.414], [-1, -1, 1.414]];
  let found = false, it = 0;
  while (heap.length && it++ < 200000) {
    const [, c] = pop(); if (closed[c]) continue; closed[c] = 1; if (c === goal) { found = true; break; }
    const cx = c % GX, cz = (c / GX) | 0;
    for (const [dx, dz, w] of D) {
      const nx = cx + dx, nz = cz + dz; if (nx < 1 || nz < 1 || nx >= GX - 1 || nz >= GZ - 1) continue; const n = nz * GX + nx;
      if (NAVBLOCK[n] || closed[n]) continue; if (dx && dz && (NAVBLOCK[cz * GX + nx] || NAVBLOCK[nz * GX + cx])) continue;
      const g = gS[c] + w; if (g < gS[n]) { gS[n] = g; from[n] = c; push(n, g + H(nx, nz)); }
    }
  }
  if (!found) return null;
  const raw = []; for (let c = goal; c !== -1; c = from[c]) raw.push(gcenter(c % GX, (c / GX) | 0)); raw.reverse();
  raw[raw.length - 1] = NAVBLOCK[gcell(x1, z1)[1] * GX + gcell(x1, z1)[0]] ? raw[raw.length - 1] : [x1, z1];
  const out = []; let cur = [x0, z0], i = 0;
  while (i < raw.length - 1) { let j = raw.length - 1; while (j > i + 1 && !lineFree(cur[0], cur[1], raw[j][0], raw[j][1])) j--; out.push(raw[j]); cur = raw[j]; i = j; }
  if (!out.length) out.push(raw[raw.length - 1]);
  return out;
}

// ---------- Schiffe (Daten) ----------
let SHIP_UID = 1;
function makeShip(ci, opts = {}) {
  const c = SHIPS[ci];
  const s = { id: SHIP_UID++, ci, name: opts.name || pick(FIRST_NAMES), frame: opts.frame || 'oak', plank: opts.plank || 'oak', paint: Object.assign({}, opts.paint || NAT_PAINT.MER), hp: 0, sails: 100, crew: 0 };
  const st = shipStats(s); s.hp = st.maxHp; s.crew = Math.round(st.crewMax * (opts.crewFrac || 1));
  return s;
}
function shipStats(s) {
  const c = SHIPS[s.ci], f = WOODS[s.frame], p = WOODS[s.plank];
  return {
    cls: c, maxHp: Math.round(c.hp * (f.hp * .6 + p.hp * .4)), armor: Math.round(c.armor * (f.armor * .4 + p.armor * .6)),
    spd: c.spd * (f.speed + p.speed) / 2, turn: c.turn * (f.turn + p.turn) / 2, crewMax: c.crew, cargo: c.cargo, guns: c.guns, cal: c.cal,
    crewProt: (f.crew + p.crew) / 2, reload: 8 + c.cal * .28
  };
}
function shipPrice(ci, frame, plank) { const c = SHIPS[ci]; return Math.round(c.price * (.5 + .25 * WOODS[frame].cost + .25 * WOODS[plank].cost) / 50) * 50; }
function shipValue(s) { const st = shipStats(s); return Math.round(shipPrice(s.ci, s.frame, s.plank) * (.35 + .4 * s.hp / st.maxHp)); }
const POLAR_A = [0, 30, 45, 60, 90, 120, 150, 180];
const POLAR = { square: [.05, .08, .32, .62, .9, 1, .96, .86], fa: [.05, .2, .62, .86, 1, .94, .8, .7] };
function polar(rel, rig) {
  const a = Math.abs(rel) * 180 / Math.PI, t = (rig === 'gaff' || rig === 'lateen') ? POLAR.fa : POLAR.square;
  for (let i = 1; i < POLAR_A.length; i++) if (a <= POLAR_A[i]) return lerp(t[i - 1], t[i], (a - POLAR_A[i - 1]) / (POLAR_A[i] - POLAR_A[i - 1]));
  return t[t.length - 1];
}

// ---------- Spielzustand ----------
let S = null; // Spielstand
const MONTHS = ['Januar', 'Februar', 'März', 'April', 'Mai', 'Juni', 'Juli', 'August', 'September', 'Oktober', 'November', 'Dezember'];
function dateStr(h) { const d = new Date(1715, 2, 1, 0, 0, 0); d.setTime(d.getTime() + h * 3600e3); return `${d.getDate()}. ${MONTHS[d.getMonth()]} ${d.getFullYear()}`; }
function clockStr(h) { const hh = Math.floor(h % 24), mm = Math.floor((h % 1) * 60 / 10) * 10; return `${String(hh).padStart(2, '0')}:${String(mm).padStart(2, '0')}`; }
function playerFlag() { return S.career === 'privateer' && !S.ownFlag ? { nat: S.patron } : S.flag; }
function careerName() { return S.career === 'trader' ? 'Freier Händler' : S.career === 'privateer' ? `Freibeuter (Kaperbrief ${NATIONS[S.patron].name})` : 'Pirat'; }
function fleetCapacity() { return S.fleet.reduce((a, s) => a + shipStats(s).cargo, 0); }
function cargoUsed() { return Object.values(S.cargo).reduce((a, b) => a + b, 0); }
function fleetSpeed(fleet) { return Math.min(...fleet.map(s => { const st = shipStats(s); return st.spd * (.4 + .6 * s.sails / 100); })); }
function fleetRig(fleet) { return SHIPS[fleet[0].ci].rig === 'gaff' || SHIPS[fleet[0].ci].rig === 'lateen' ? 'fa' : 'square'; }
function isHostileNation(n) { // feindlich gegenüber Spieler?
  if (n === 'PIR') return S.career !== 'pirate';
  if (S.career === 'pirate') return true;
  if (S.career === 'privateer' && atWar(S.patron, n)) return true;
  return S.rep[n] < -30;
}
function newMarkets() {
  const m = {};
  for (const p of PORTS) { m[p.id] = {}; for (const g of GOODS) m[p.id][g.id] = Math.round(goodNorm(p, g.id) * rnd(.7, 1.3)); }
  return m;
}
function goodNorm(p, gid) { return p.prod.includes(gid) ? 260 : p.dem.includes(gid) ? 30 : 110; }
function goodPrice(p, gid, sell) {
  const g = GOODS.find(x => x.id === gid), stock = S.markets[p.id][gid], norm = goodNorm(p, gid);
  const mod = p.prod.includes(gid) ? .62 : p.dem.includes(gid) ? 1.5 : 1;
  const f = clamp(1.35 - .55 * stock / norm, .55, 1.7);
  return Math.max(1, Math.round(g.base * mod * f * (sell ? .9 : 1.06) * (p.haven && sell ? .85 : 1)));
}

// ---------- Weltszene ----------
const W = { scene: null, cam: null, water: null, ports: [], ai: [], labels: [], fleetModels: [], trail: [], marker: null, pathLine: null, yaw: .3, pitch: .95, dist: 160, target: new THREE.Vector3(), pan: new THREE.Vector3(), lightD: null, hemi: null, townLights: null, wind: { dir: Math.PI / 2 + .35, str: .8 }, hourAcc: 0, timeScale: 1, paused: false };

function buildWorld(renderer) {
  const t0 = performance.now();
  genTerrain();
  const scene = W.scene = new THREE.Scene();
  scene.fog = new THREE.FogExp2(0x9fb8cc, .00055);
  W.cam = new THREE.PerspectiveCamera(45, innerWidth / innerHeight, 1, 12000);
  scene.add(makeSky());
  W.lightD = new THREE.DirectionalLight(0xffffff, 1); scene.add(W.lightD, W.lightD.target);
  W.hemi = new THREE.HemisphereLight(0xbfd8ff, 0x445533, .5); scene.add(W.hemi);
  // Höhentextur
  const tex = new Uint8Array(NX * NZ * 4);
  for (let i = 0; i < NX * NZ; i++) { const v = clamp(Math.round((HEIGHT[i] + 25) / 50 * 255), 0, 255); tex[i * 4] = v; tex[i * 4 + 3] = 255; }
  const hmap = new THREE.DataTexture(tex, NX, NZ, THREE.RGBAFormat); hmap.magFilter = hmap.minFilter = THREE.LinearFilter; hmap.wrapS = hmap.wrapT = THREE.ClampToEdgeWrapping; hmap.needsUpdate = true;
  const wmat = makeWaterMaterial({ map: hmap, rect: new THREE.Vector4(W_MINX - TR / 2, W_MINZ - TR / 2, NX * TR, NZ * TR), scale: 1 });
  const wg = new THREE.PlaneGeometry(9000, 7000, 1, 1); wg.rotateX(-Math.PI / 2);
  W.water = new THREE.Mesh(wg, wmat); W.water.position.set((W_MINX + W_MAXX) / 2, 0, (W_MINZ + W_MAXZ) / 2); scene.add(W.water);
  // Gelände
  const tg = new THREE.PlaneGeometry((NX - 1) * TR, (NZ - 1) * TR, NX - 1, NZ - 1); tg.rotateX(-Math.PI / 2);
  const tp = tg.attributes.position;
  for (let i = 0; i < tp.count; i++) tp.setY(i, HEIGHT[i] < -.3 ? HEIGHT[i] - 2 : HEIGHT[i]);
  tg.computeVertexNormals();
  const terr = new THREE.Mesh(tg, makeTerrainMaterial()); terr.position.set(W_MINX + (NX - 1) * TR / 2, 0, W_MINZ + (NZ - 1) * TR / 2); scene.add(terr);
  // Vegetation
  const trees = [];
  for (let k = 0; k < 60000 && trees.length < 9000; k++) {
    const x = rnd(W_MINX, W_MAXX), z = rnd(W_MINZ, W_MAXZ), h = heightAt(x, z);
    if (h > 1.6 && h < 26 && fbm(x * .03, z * .03, 2) > .42) trees.push([x, h, z]);
  }
  const tgeo = new THREE.IcosahedronGeometry(1.5, 0); tgeo.scale(1, .8, 1);
  const tim = new THREE.InstancedMesh(tgeo, new THREE.MeshLambertMaterial({ color: 0xffffff }), trees.length);
  const m4 = new THREE.Matrix4(), q = new THREE.Quaternion(), sc = new THREE.Vector3(), cc = new THREE.Color();
  trees.forEach(([x, h, z], i) => { const s = rnd(.7, 1.6); sc.set(s, s * rnd(.8, 1.3), s); q.setFromAxisAngle(new THREE.Vector3(0, 1, 0), rnd(0, 6)); m4.compose(new THREE.Vector3(x, h + .6 * s, z), q, sc); tim.setMatrixAt(i, m4); cc.setHSL(rnd(.24, .33), rnd(.45, .7), rnd(.13, .24)); tim.setColorAt(i, cc); });
  scene.add(tim);
  // Palmen an den Stränden
  const palms = [];
  for (let k = 0; k < 120000 && palms.length < 3500; k++) { const x = rnd(W_MINX, W_MAXX), z = rnd(W_MINZ, W_MAXZ), h = heightAt(x, z); if (h > .9 && h < 2.6 && Math.random() < .5) palms.push([x, h, z]); }
  const trG = new THREE.CylinderGeometry(.1, .17, 2.6, 4); trG.translate(0, 1.3, 0);
  const frG = new THREE.ConeGeometry(1.3, .55, 7); frG.translate(0, 2.65, 0);
  const trM = new THREE.InstancedMesh(trG, new THREE.MeshLambertMaterial({ color: 0x6b5236 }), palms.length), frM = new THREE.InstancedMesh(frG, new THREE.MeshLambertMaterial({ color: 0x2f6b25 }), palms.length);
  palms.forEach(([x, h, z], i) => { const sc2 = rnd(.7, 1.2); q.setFromEuler(new THREE.Euler(rnd(-.2, .2), rnd(0, 6), rnd(-.2, .2))); m4.compose(new THREE.Vector3(x, h - .1, z), q, sc.set(sc2, sc2, sc2)); trM.setMatrixAt(i, m4); frM.setMatrixAt(i, m4); });
  scene.add(trM, frM);
  // Wolken
  const ccv = document.createElement('canvas'); ccv.width = ccv.height = 128; const cg = ccv.getContext('2d');
  for (let k = 0; k < 14; k++) { const x = 64 + rnd(-30, 30), y = 64 + rnd(-18, 18), r = rnd(18, 34); const gr = cg.createRadialGradient(x, y, 0, x, y, r); gr.addColorStop(0, 'rgba(255,255,255,.55)'); gr.addColorStop(1, 'rgba(255,255,255,0)'); cg.fillStyle = gr; cg.fillRect(0, 0, 128, 128); }
  const ctex = new THREE.CanvasTexture(ccv);
  W.clouds = [];
  for (let k = 0; k < 70; k++) {
    const cx = rnd(W_MINX, W_MAXX), cz = rnd(W_MINZ, W_MAXZ), cy = rnd(75, 120), n = 4 + Math.floor(Math.random() * 5);
    for (let j = 0; j < n; j++) { const sp = new THREE.Sprite(new THREE.SpriteMaterial({ map: ctex, transparent: true, depthWrite: false, opacity: .8 })); const sz = rnd(40, 80); sp.scale.set(sz, sz * .6, 1); sp.position.set(cx + rnd(-50, 50), cy + rnd(-6, 8), cz + rnd(-30, 30)); sp.userData.o = rnd(.55, .9); scene.add(sp); W.clouds.push(sp); }
  }
  // Häfen
  const houses = [], roofs = [], forts = [], lights = [];
  for (const p of PORTS) {
    const [px, pz] = geo(p.lon, p.lat);
    const dock = nearestWater(px, pz, 12);
    p.x = px; p.z = pz; p.dx = dock[0]; p.dz = dock[1];
    // Bauplätze an Land nahe dem Hafen
    const cand = [];
    for (let k = 0; k < 400 && cand.length < 34; k++) { const a = rnd(0, 6.28), r = rnd(2, 16), x = px + Math.cos(a) * r, z = pz + Math.sin(a) * r, h = heightAt(x, z); if (h > .7 && h < 9) cand.push([x, h, z]); }
    cand.forEach(([x, h, z], i) => { const s = rnd(.8, 1.4); houses.push([x, h, z, s]); roofs.push([x, h + 1.3 * s, z, s]); if (i % 3 === 0) lights.push([x, h + 1.6, z]); });
    // Fort
    let best = null, bd = 1e9; for (let k = 0; k < 200; k++) { const x = dock[0] + rnd(-14, 14), z = dock[1] + rnd(-14, 14), h = heightAt(x, z); if (h > .6 && h < 5) { const d = Math.hypot(x - dock[0], z - dock[1]); if (d < bd) { bd = d; best = [x, h, z]; } } }
    if (best) forts.push(best);
    // Flagge
    const fpos = best || cand[0] || [px, 1, pz];
    const pole = new THREE.Mesh(new THREE.CylinderGeometry(.15, .15, 9, 5), WOOD_MAT); pole.position.set(fpos[0], fpos[1] + 4.5, fpos[2]); scene.add(pole);
    const fg = new THREE.PlaneGeometry(5, 3.2, 6, 2); fg.translate(2.5, 0, 0);
    const fm = new THREE.Mesh(fg, new THREE.MeshLambertMaterial({ map: flagTexture({ nat: p.nat }), side: THREE.DoubleSide })); fm.position.set(fpos[0], fpos[1] + 7.4, fpos[2]); scene.add(fm);
    p.flagMesh = fm; p.flagBase = Float32Array.from(fg.attributes.position.array);
    const lab = addLabel(`<b>${p.name}</b><i style="background:${NATIONS[p.nat].color}"></i>`, 'port');
    lab.el.onclick = (e) => { e.stopPropagation(); setCourseToPort(p); };
    lab.pos = new THREE.Vector3(px, 6, pz); lab.port = p;
  }
  const hg = new THREE.BoxGeometry(1.5, 1.3, 1.5); hg.translate(0, .65, 0);
  const him = new THREE.InstancedMesh(hg, new THREE.MeshLambertMaterial({ color: 0xffffff }), houses.length);
  const rg = new THREE.ConeGeometry(1.25, 1, 4); rg.rotateY(Math.PI / 4); rg.translate(0, .5, 0);
  const rim = new THREE.InstancedMesh(rg, new THREE.MeshLambertMaterial({ color: 0xffffff }), roofs.length);
  houses.forEach(([x, h, z, s], i) => { q.setFromAxisAngle(new THREE.Vector3(0, 1, 0), rnd(0, 1.5)); m4.compose(new THREE.Vector3(x, h, z), q, sc.set(s, s, s)); him.setMatrixAt(i, m4); cc.setHSL(rnd(.08, .14), rnd(.2, .5), rnd(.72, .9)); him.setColorAt(i, cc); });
  roofs.forEach(([x, h, z, s], i) => { q.setFromAxisAngle(new THREE.Vector3(0, 1, 0), rnd(0, 1.5)); m4.compose(new THREE.Vector3(x, h, z), q, sc.set(s, s, s)); rim.setMatrixAt(i, m4); cc.setHSL(rnd(.0, .05), rnd(.5, .7), rnd(.3, .42)); rim.setColorAt(i, cc); });
  scene.add(him, rim);
  const fgeo = new THREE.CylinderGeometry(4, 4.6, 2.2, 6); fgeo.translate(0, 1.1, 0);
  const fim = new THREE.InstancedMesh(fgeo, new THREE.MeshLambertMaterial({ color: 0x8f8778 }), forts.length);
  forts.forEach(([x, h, z], i) => { m4.makeTranslation(x, h - .3, z); fim.setMatrixAt(i, m4); });
  scene.add(fim);
  // Nachtlichter
  const lg = new THREE.BufferGeometry(); lg.setAttribute('position', new THREE.Float32BufferAttribute(lights.flat(), 3));
  W.townLights = new THREE.Points(lg, new THREE.PointsMaterial({ color: 0xffbb55, size: 2.2, transparent: true, opacity: 0, depthWrite: false, blending: THREE.AdditiveBlending }));
  scene.add(W.townLights);
  // Kursmarkierung
  W.marker = new THREE.Mesh(new THREE.RingGeometry(2.2, 3, 24), new THREE.MeshBasicMaterial({ color: 0xffffff, transparent: true, opacity: .7, depthWrite: false }));
  W.marker.rotation.x = -Math.PI / 2; W.marker.visible = false; scene.add(W.marker);
  W.pathLine = new THREE.Line(new THREE.BufferGeometry(), new THREE.LineDashedMaterial({ color: 0xffffff, dashSize: 4, gapSize: 3, transparent: true, opacity: .55 }));
  W.pathLine.frustumCulled = false; scene.add(W.pathLine);
  W.fx = new Particles(scene, 1500, false);
  console.log('Welt erzeugt in', Math.round(performance.now() - t0), 'ms');
}

// ---------- Beschriftungen ----------
function addLabel(html, cls) { const el = document.createElement('div'); el.className = 'lab ' + (cls || ''); el.innerHTML = html; document.getElementById('labels').appendChild(el); const l = { el, pos: new THREE.Vector3(), on: true }; W.labels.push(l); return l; }
function removeLabel(l) { l.el.remove(); W.labels.splice(W.labels.indexOf(l), 1); }
const _v = new THREE.Vector3();
function updateLabels(cam) {
  const w = innerWidth, h = innerHeight, rects = [];
  const ordered = W.labels.slice().sort((a, b) => (b.port ? b.port.yard + (b.port.id === (S && S.home) ? 20 : 0) : -1) - (a.port ? a.port.yard + (a.port.id === (S && S.home) ? 20 : 0) : -1));
  for (const l of ordered) {
    if (!l.on) { l.el.style.display = 'none'; continue; }
    _v.copy(l.pos).project(cam);
    const d = cam.position.distanceTo(l.pos);
    if (_v.z > 1 || Math.abs(_v.x) > 1.1 || Math.abs(_v.y) > 1.1 || d > (l.port ? 1600 : 420) || (l.port && W.dist > 650 && l.port.yard < 9)) { l.el.style.display = 'none'; continue; }
    const sx = (_v.x * .5 + .5) * w, sy = (-_v.y * .5 + .5) * h;
    if (l.port) { const r = [sx - 60, sy - 24, sx + 60, sy]; if (rects.some(q => r[0] < q[2] && r[2] > q[0] && r[1] < q[3] && r[3] > q[1])) { l.el.style.display = 'none'; continue; } rects.push(r); }
    l.el.style.display = ''; l.el.style.transform = `translate(${sx}px,${sy}px) translate(-50%,-100%)`;
  }
}

// ---------- Spielerflotte auf der Karte ----------
const P = { x: 0, z: 0, heading: 0, speed: 0, path: [], goal: null, models: [], trail: [], wake: 0 };
function rebuildFleetModels() {
  for (const m of P.models) W.scene.remove(m);
  P.models = S.fleet.map(s => { const m = buildShip(s.ci, s.paint, playerFlag()); m.scale.setScalar(WS); W.scene.add(m); return m; });
}
function setCourse(x, z, goal) {
  const path = findPath(P.x, P.z, x, z);
  if (!path) { toast('Dort kommt kein Schiff hin.'); return; }
  P.path = path; P.goal = goal || { type: 'point' };
  const last = path[path.length - 1]; W.marker.position.set(last[0], .3, last[1]); W.marker.visible = true;
  updatePathLine();
}
function setCourseToPort(p) { if (G.mode !== 'world') return; setCourse(p.dx, p.dz, { type: 'port', port: p }); toast(`Kurs auf ${p.name}`); }
function updatePathLine() {
  const pts = [new THREE.Vector3(P.x, .4, P.z), ...P.path.map(([x, z]) => new THREE.Vector3(x, .4, z))];
  W.pathLine.geometry.dispose(); W.pathLine.geometry = new THREE.BufferGeometry().setFromPoints(pts); W.pathLine.computeLineDistances();
  W.pathLine.visible = P.path.length > 0;
}
function steer(ent, tx, tz, dt, turnRate) {
  const want = Math.atan2(tx - ent.x, tz - ent.z);
  const d = angDiff(ent.heading, want);
  ent.heading += clamp(d, -turnRate * dt, turnRate * dt);
  return Math.abs(d);
}
function updatePlayer(dt) {
  if (!P.path.length) { P.speed = lerp(P.speed, 0, dt * 2); return; }
  if (P.goal && P.goal.type === 'fleet') { // Verfolgung
    const f = P.goal.fleet; if (!W.ai.includes(f)) { P.path = []; P.goal = null; W.marker.visible = false; updatePathLine(); return; }
    P.path = [[f.x, f.z]]; W.marker.position.set(f.x, .3, f.z);
  }
  const [tx, tz] = P.path[0];
  steer(P, tx, tz, dt * W.timeScale, 1.6);
  const rel = angDiff(P.heading, W.wind.dir);
  const v = fleetSpeed(S.fleet) * Math.max(.42, polar(rel, fleetRig(S.fleet))) * W.wind.str * HOURS_PER_SEC * .667 * 1.25;
  P.speed = lerp(P.speed, v, dt);
  const step = P.speed * dt * W.timeScale;
  const nx = P.x + Math.sin(P.heading) * step, nz = P.z + Math.cos(P.heading) * step;
  if (!blocked(nx, nz)) { P.x = nx; P.z = nz; } else { const p = findPath(P.x, P.z, ...P.path[P.path.length - 1]); if (p) P.path = p; else P.path = []; }
  if (Math.hypot(tx - P.x, tz - P.z) < Math.max(3, step * 1.5)) {
    P.path.shift();
    if (!P.path.length) {
      W.marker.visible = false;
      if (P.goal && P.goal.type === 'port') tryEnterPort(P.goal.port);
      P.goal = null;
    }
  }
  if (Math.random() < .5) updatePathLine();
}
function updateFleetModels(dt, t) {
  // Kielwasser-Spur für Folgeschiffe
  const last = P.trail[0];
  if (!last || Math.hypot(last[0] - P.x, last[1] - P.z) > .8) { P.trail.unshift([P.x, P.z, P.heading]); if (P.trail.length > 200) P.trail.pop(); }
  P.models.forEach((m, i) => {
    let x = P.x, z = P.z, hd = P.heading;
    if (i > 0) { const k = Math.min(P.trail.length - 1, i * 11); if (k >= 0 && P.trail[k]) [x, z, hd] = P.trail[k]; else { x -= Math.sin(hd) * 9 * i; z -= Math.cos(hd) * 9 * i; } }
    m.position.set(x, Math.sin(t * 1.3 + i) * .08, z); m.rotation.y = hd;
    m.rotation.z = Math.sin(t * 1.1 + i) * .03 + clamp(angDiff(hd, W.wind.dir), -1, 1) * -.05; m.rotation.x = Math.sin(t * .9 + i * 2) * .02;
    animateShip(m, t, angDiff(hd, W.wind.dir), P.speed > .3 ? 1 : .5);
    if (P.speed > .5 && Math.random() < dt * 30 * W.timeScale * .3) W.fx.emit(x - Math.sin(hd) * 3 + rnd(-.5, .5), .2, z - Math.cos(hd) * 3 + rnd(-.5, .5), 0, 0, 0, 1.2, 1.5, 3, .9, .95, 1, .45);
  });
}

// ---------- KI-Flotten ----------
function spawnAI(atRandomSea) {
  const r = Math.random();
  let type = r < .45 ? 'merchant' : r < .75 ? 'navy' : 'pirate';
  let nat = type === 'pirate' ? 'PIR' : pick(NATION_IDS);
  const ports = PORTS.filter(p => type === 'pirate' ? true : p.nat === nat || (!p.haven && !atWar(p.nat, nat)));
  const homes = ports.filter(p => type === 'pirate' ? p.haven : p.nat === nat); const from = atRandomSea ? null : pick(homes.length ? homes : ports);
  const to = pick(ports);
  let x, z;
  if (from) { x = from.dx; z = from.dz; } else { do { x = rnd(W_MINX + 60, W_MAXX - 60); z = rnd(W_MINZ + 60, W_MAXZ - 60); } while (blocked(x, z)); }
  const pool = { merchant: ['fluyt', 'indiaman', 'brigantine', 'schooner', 'brig', nat === 'ESP' ? 'galleon' : 'fluyt'], navy: ['brig', 'corvette', 'frigate', 'frigate', 'fourth', 'xebec', 'third'], pirate: ['sloop', 'schooner', 'brigantine', 'cutter', 'brig', 'xebec'] }[type];
  let n = type === 'merchant' ? 1 + (Math.random() < .4) : type === 'navy' ? 1 + Math.floor(Math.random() * 3) : 1 + (Math.random() < .5);
  const ships = [];
  for (let i = 0; i < n; i++) {
    let id = pick(pool); if (type === 'navy' && id === 'third' && Math.random() < .5) id = 'frigate'; if (type === 'navy' && i === 0 && Math.random() < .06) id = pick(['third', 'first']);
    const ci = SHIP_BY_ID[id], woods = Object.keys(WOODS);
    ships.push(makeShip(ci, { name: pick(NAT_SHIPNAMES[nat]), paint: type === 'merchant' ? NAT_PAINT.MER : NAT_PAINT[nat], frame: pick(woods), plank: pick(woods), crewFrac: rnd(.75, 1) }));
  }
  const cargo = {};
  if (type === 'merchant') { const cap = ships.reduce((a, s) => a + SHIPS[s.ci].cargo, 0); const g1 = pick(GOODS), g2 = pick(GOODS); cargo[g1.id] = Math.round(cap * rnd(.3, .6)); cargo[g2.id] = (cargo[g2.id] || 0) + Math.round(cap * rnd(.1, .3)); if (g1.id === 'silver') cargo.silver = Math.round(cap * .15); }
  const f = { type, nat, ships, cargo, x, z, heading: rnd(0, 6.28), path: [], dest: to, models: [], cooldown: 0, chasing: false, gold: type === 'pirate' ? Math.round(rnd(300, 1500)) : type === 'navy' ? Math.round(rnd(200, 800)) : Math.round(rnd(400, 2500)) };
  f.path = type === 'pirate' ? roamPath(f) : (findPath(x, z, to.dx, to.dz) || []);
  const flag = { nat: type === 'pirate' ? 'PIR' : nat };
  f.models = ships.slice(0, 3).map(s => { const m = buildShip(s.ci, s.paint, flag); m.scale.setScalar(WS); W.scene.add(m); return m; });
  const icon = type === 'merchant' ? 'Handel' : type === 'navy' ? 'Marine' : 'Piraten';
  f.label = addLabel(`<i style="background:${NATIONS[nat].color}"></i>${icon} · ${ships.length} ${ships.length > 1 ? 'Schiffe' : 'Schiff'}`, 'ship ' + type);
  W.ai.push(f);
  return f;
}
function roamPath(f) { for (let k = 0; k < 20; k++) { const x = f.x + rnd(-300, 300), z = f.z + rnd(-300, 300); if (!blocked(x, z)) { const p = findPath(f.x, f.z, x, z); if (p) return p; } } return []; }
function removeAI(f) { for (const m of f.models) W.scene.remove(m); removeLabel(f.label); W.ai.splice(W.ai.indexOf(f), 1); }
function updateAI(dt, t) {
  const night = ENV.night > .5;
  for (const f of [...W.ai]) {
    f.cooldown = Math.max(0, f.cooldown - dt * W.timeScale);
    const dP = Math.hypot(P.x - f.x, P.z - f.z);
    const hostile = isHostileNation(f.nat) && f.type !== 'merchant';
    const detect = night ? 45 : 85;
    let tx, tz;
    if (G.mode === 'world' && hostile && f.cooldown <= 0 && dP < detect && !S.inPort) {
      if (!f.chasing) { f.chasing = true; toast(`${f.type === 'pirate' ? 'Piraten' : NATIONS[f.nat].name + 's Marine'} nehmen Kurs auf euch!`, 'warn'); }
      tx = P.x; tz = P.z;
      if (dP < 7) { openEncounter(f, true); return; }
    } else {
      if (f.chasing && dP > detect * 1.4) f.chasing = false;
      if (f.type === 'merchant' && S.career === 'pirate' && dP < 50) { tx = f.x + (f.x - P.x); tz = f.z + (f.z - P.z); if (blocked(tx, tz)) { tx = f.path[0] ? f.path[0][0] : f.x; tz = f.path[0] ? f.path[0][1] : f.z; } }
      else if (f.path.length) { [tx, tz] = f.path[0]; }
      else { if (f.type === 'pirate') { f.path = roamPath(f); if (!f.path.length) removeAI(f); } else removeAI(f); continue; }
    }
    steer(f, tx, tz, dt * W.timeScale, 1.2);
    const rel = angDiff(f.heading, W.wind.dir);
    const v = fleetSpeed(f.ships) * Math.max(.42, polar(rel, fleetRig(f.ships))) * W.wind.str * HOURS_PER_SEC * .667 * 1.25 * (f.chasing ? 1.05 : .9);
    const step = v * dt * W.timeScale, nx = f.x + Math.sin(f.heading) * step, nz = f.z + Math.cos(f.heading) * step;
    if (!blocked(nx, nz)) { f.x = nx; f.z = nz; } else if (!f.chasing) { const d = f.path[f.path.length - 1]; f.path = d ? (findPath(f.x, f.z, d[0], d[1]) || []) : []; } else { f.heading += 1.5 * dt; }
    if (f.path.length && Math.hypot(f.path[0][0] - f.x, f.path[0][1] - f.z) < 4) f.path.shift();
    f.models.forEach((m, i) => {
      const off = i * 9; m.position.set(f.x - Math.sin(f.heading) * off + (i % 2 ? 3 : -3) * (i > 0), Math.sin(t * 1.2 + i + f.x) * .08, f.z - Math.cos(f.heading) * off); m.rotation.y = f.heading; m.rotation.z = Math.sin(t + f.z) * .03;
      if (Math.abs(m.position.x - W.target.x) < 500 && Math.abs(m.position.z - W.target.z) < 500) animateShip(m, t, rel, 1);
    });
    f.label.pos.set(f.x, 9, f.z);
    // Spieler verfolgt diese Flotte
    if (P.goal && P.goal.type === 'fleet' && P.goal.fleet === f && dP < 7 && G.mode === 'world') { openEncounter(f, false); return; }
  }
  const want = 26;
  if (W.ai.length < want && Math.random() < dt * W.timeScale * .5) spawnAI(false);
}

// ---------- Zeit & Tageswechsel ----------
function dailyTick() {
  const wages = Math.round(S.fleet.reduce((a, s) => a + s.crew, 0) * .35);
  S.gold -= wages;
  if (S.gold < 0) { S.gold = 0; for (const s of S.fleet) s.crew = Math.max(5, Math.round(s.crew * .93)); toast('Kein Geld für die Heuer – Matrosen desertieren!', 'warn'); }
  for (const p of PORTS) for (const g of GOODS) { const m = S.markets[p.id]; const n = goodNorm(p, g.id); m[g.id] = Math.max(0, Math.round(m[g.id] + (n - m[g.id]) * .07 + rnd(-3, 3))); }
  if (Math.random() < .3) { const n = pick(NATION_IDS); if (S.rep[n] < 0 && S.career !== 'pirate') S.rep[n] = Math.min(0, S.rep[n] + 1); }
}
function updateTime(dt) {
  const dh = dt * W.timeScale * HOURS_PER_SEC;
  const before = Math.floor(S.time / 24);
  S.time += dh;
  if (Math.floor(S.time / 24) > before) dailyTick();
  const tt = S.time / 24;
  W.wind.dir = Math.PI / 2 + .3 + Math.sin(tt * .7) * .45 + Math.sin(tt * 2.3 + 1) * .2;
  W.wind.str = .8 + Math.sin(tt * 1.3) * .15 + Math.sin(tt * 5.1) * .05;
}
function applyLighting(scene, lightD, hemi, center) {
  lightD.position.copy(center).addScaledVector(ENV.light, 500); lightD.target.position.copy(center);
  lightD.color.copy(ENV.lightCol); lightD.intensity = 1.05;
  hemi.color.copy(ENV.amb).multiplyScalar(1.6); hemi.groundColor.copy(ENV.amb).multiplyScalar(.6); hemi.intensity = 1;
  scene.fog.color.copy(ENV.hor).lerp(ENV.top, .25);
}

// ---------- Kamera & Eingabe (Welt) ----------
function updateWorldCamera(dt) {
  const goal = new THREE.Vector3(P.x, 0, P.z).add(W.pan);
  W.target.lerp(goal, 1 - Math.pow(.02, dt));
  const d = W.dist, cp = Math.cos(W.pitch), sp = Math.sin(W.pitch);
  W.cam.position.set(W.target.x + Math.sin(W.yaw) * cp * d, sp * d + 2, W.target.z + Math.cos(W.yaw) * cp * d);
  W.cam.lookAt(W.target);
  W.scene.fog.density = .00055 * clamp(260 / W.dist, .25, 1.4);
}
function worldPick(mx, my) {
  // Klick auf Flotte?
  let best = null, bd = 30;
  for (const f of W.ai) { _v.set(f.x, 2, f.z).project(W.cam); const sx = (_v.x * .5 + .5) * innerWidth, sy = (-_v.y * .5 + .5) * innerHeight; const d = Math.hypot(sx - mx, sy - my); if (d < bd && _v.z < 1) { bd = d; best = f; } }
  if (best) { P.goal = { type: 'fleet', fleet: best }; P.path = [[best.x, best.z]]; W.marker.visible = true; toast(`Verfolge ${best.type === 'merchant' ? 'Handelsschiff' : best.type === 'navy' ? 'Kriegsschiff' : 'Piraten'} (${NATIONS[best.nat].name})`); return; }
  const ray = new THREE.Raycaster(); ray.setFromCamera(new THREE.Vector2(mx / innerWidth * 2 - 1, -my / innerHeight * 2 + 1), W.cam);
  const t = -ray.ray.origin.y / ray.ray.direction.y; if (t < 0) return;
  const p = ray.ray.origin.clone().addScaledVector(ray.ray.direction, t);
  // Hafen in der Nähe?
  for (const port of PORTS) if (Math.hypot(port.x - p.x, port.z - p.z) < 14) { setCourseToPort(port); return; }
  setCourse(p.x, p.z);
}
function nearPort() { for (const p of PORTS) if (Math.hypot(p.dx - P.x, p.dz - P.z) < 16) return p; return null; }
function tryEnterPort(p) {
  if (S.career === 'pirate' && !isOpenPort(p) && S.rep[p.nat] < -10) { toast(`${p.name}: Die Festung eröffnet das Feuer! Piraten sind hier nicht willkommen.`, 'warn'); return; }
  if (S.career !== 'pirate' && !isOpenPort(p) && S.rep[p.nat] < -30) { toast(`${p.name} verweigert euch die Einfahrt (Ansehen zu niedrig).`, 'warn'); return; }
  openPort(p);
}

function updateClouds(dt, cam) {
  const wx = -Math.sin(W.wind.dir) * 2.2 * dt * W.timeScale, wz = -Math.cos(W.wind.dir) * 2.2 * dt * W.timeScale;
  const col = new THREE.Color().copy(ENV.lightCol).multiplyScalar(.75).add(new THREE.Color().copy(ENV.amb).multiplyScalar(1.1));
  for (const c of W.clouds) {
    c.position.x += wx; c.position.z += wz;
    if (c.position.x < W_MINX) c.position.x += W_MAXX - W_MINX; if (c.position.x > W_MAXX) c.position.x -= W_MAXX - W_MINX;
    if (c.position.z < W_MINZ) c.position.z += W_MAXZ - W_MINZ; if (c.position.z > W_MAXZ) c.position.z -= W_MAXZ - W_MINZ;
    const d = c.position.distanceTo(cam.position);
    c.material.opacity = c.userData.o * smooth(35, 160, d) * (.35 + .65 * ENV.day); c.material.color.copy(col);
  }
}
