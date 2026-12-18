// ================= Seekarte (Pergament) =================
'use strict';
const CH = { open: false, base: null, s: 1, ox: 0, oy: 0, drag: null, hover: null, cv: null };
function buildChartBase() {
  const k = 2, w = NX * k, h = NZ * k, cv = document.createElement('canvas'); cv.width = w; cv.height = h;
  const g = cv.getContext('2d'), im = g.createImageData(w, h), d = im.data;
  const H = (x, z) => { const ix = clamp(x, 0, NX - 1.001), iz = clamp(z, 0, NZ - 1.001), x0 = Math.floor(ix), z0 = Math.floor(iz), fx = ix - x0, fz = iz - z0, i = z0 * NX + x0; return lerp(lerp(HEIGHT[i], HEIGHT[i + 1], fx), lerp(HEIGHT[i + NX], HEIGHT[i + NX + 1], fx), fz); };
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const gx = x / k, gz = y / k, hh = H(gx, gz), o = (y * w + x) * 4, n = hash2(x, y) * 10 + fbm(x * .02, y * .02, 3) * 22;
    let r, gg, b;
    if (hh > 0) {
      const sl = (H(gx - 1, gz - 1) - H(gx + 1, gz + 1)) * .9;
      const hl = clamp(hh / 30, 0, 1);
      r = 198 - hl * 50 + sl * 14; gg = 178 - hl * 55 + sl * 12; b = 128 - hl * 40 + sl * 8;
      if (hh < 1.2) { r = 214; gg = 196; b = 150; }
    } else {
      const dep = clamp(-hh / 14, 0, 1);
      r = 232 - dep * 40; gg = 220 - dep * 22; b = 190 - dep * 4;
      if (Math.abs(hh + 2.2) < .12 || Math.abs(hh + 7) < .18) { r -= 30; gg -= 26; b -= 18; }
    }
    d[o] = r - n; d[o + 1] = gg - n; d[o + 2] = b - n * .8; d[o + 3] = 255;
  }
  g.putImageData(im, 0, 0);
  // Küstenlinie nachzeichnen
  const edge = g.getImageData(0, 0, w, h);
  g.fillStyle = 'rgba(70,45,25,.85)';
  for (let y = 1; y < h - 1; y += 1) for (let x = 1; x < w - 1; x += 1) { const a = H(x / k, y / k) > 0, b2 = H((x + 1) / k, y / k) > 0, c = H(x / k, (y + 1) / k) > 0; if (a !== b2 || a !== c) g.fillRect(x, y, 1.4, 1.4); }
  CH.base = cv; CH.k = k;
}
function chartOpen(on) {
  CH.open = on === undefined ? !CH.open : on;
  $('#chart').classList.toggle('on', CH.open);
  if (CH.open) {
    if (!CH.base) buildChartBase();
    CH.cv = $('#chartcv'); chartResize();
    const s = Math.min(innerWidth / (W_MAXX - W_MINX), innerHeight / (W_MAXZ - W_MINZ)) * 1.6;
    CH.s = s; CH.ox = innerWidth / 2 - (P.x - W_MINX) * s; CH.oy = innerHeight / 2 - (P.z - W_MINZ) * s;
  }
}
function chartResize() { if (!CH.cv) return; const dpr = Math.min(2, devicePixelRatio); CH.cv.width = innerWidth * dpr; CH.cv.height = innerHeight * dpr; CH.dpr = dpr; }
const w2s = (x, z) => [(x - W_MINX) * CH.s + CH.ox, (z - W_MINZ) * CH.s + CH.oy];
const s2w = (sx, sy) => [(sx - CH.ox) / CH.s + W_MINX, (sy - CH.oy) / CH.s + W_MINZ];
function drawChart() {
  if (!CH.open) return;
  const g = CH.cv.getContext('2d'), dpr = CH.dpr; g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.fillStyle = '#d9c9a0'; g.fillRect(0, 0, innerWidth, innerHeight);
  const [x0, y0] = w2s(W_MINX, W_MINZ), [x1, y1] = w2s(W_MAXX, W_MAXZ);
  g.imageSmoothingEnabled = true; g.drawImage(CH.base, x0, y0, x1 - x0, y1 - y0);
  // Gradnetz
  g.strokeStyle = 'rgba(90,60,30,.25)'; g.lineWidth = 1; g.fillStyle = 'rgba(70,45,25,.7)'; g.font = '12px "IM Fell English SC", Georgia, serif';
  for (let lon = -95; lon <= -60; lon += 5) { const [x] = w2s(geo(lon, 0)[0], 0); g.beginPath(); g.moveTo(x, y0); g.lineTo(x, y1); g.stroke(); g.fillText(`${-lon}° W`, x + 3, Math.max(y0, 0) + 14); }
  for (let lat = 10; lat <= 30; lat += 5) { const [, y] = w2s(0, geo(0, lat)[1]); g.beginPath(); g.moveTo(x0, y); g.lineTo(x1, y); g.stroke(); g.fillText(`${lat}° N`, Math.max(x0, 0) + 4, y - 3); }
  // Kurs
  if (P.path.length) { g.strokeStyle = 'rgba(140,20,20,.8)'; g.setLineDash([6, 5]); g.lineWidth = 2; g.beginPath(); let [a, b] = w2s(P.x, P.z); g.moveTo(a, b); for (const [x, z] of P.path) { [a, b] = w2s(x, z); g.lineTo(a, b); } g.stroke(); g.setLineDash([]); }
  // Häfen
  const big = CH.s > .9;
  for (const p of PORTS) {
    const [x, y] = w2s(p.x, p.z), r = p.yard >= 9 ? 7 : 5;
    g.beginPath(); g.arc(x, y, r, 0, 7); g.fillStyle = p.nat === 'FRA' ? '#f4efe2' : NATIONS[p.nat].color; g.fill(); g.lineWidth = 1.5; g.strokeStyle = '#3a2614'; g.stroke();
    if (S.home === p.id) { g.beginPath(); g.arc(x, y, r + 4, 0, 7); g.strokeStyle = '#8c1414'; g.lineWidth = 2; g.stroke(); }
    if (big || p.yard >= 9 || CH.hover === p) { g.font = `${p.yard >= 9 ? 16 : 13}px "IM Fell English SC", Georgia, serif`; g.fillStyle = '#2a1a0c'; g.strokeStyle = 'rgba(230,218,186,.85)'; g.lineWidth = 3; g.strokeText(p.name, x + r + 4, y + 4); g.fillText(p.name, x + r + 4, y + 4); }
  }
  // Sichtbare Flotten
  for (const f of W.ai) {
    if (Math.hypot(f.x - P.x, f.z - P.z) > (ENV.night > .5 ? 70 : 140)) continue;
    const [x, y] = w2s(f.x, f.z); g.save(); g.translate(x, y); g.rotate(-f.heading + Math.PI);
    g.fillStyle = f.type === 'pirate' ? '#111' : f.type === 'navy' ? '#7a1a1a' : '#6b5a3a'; g.beginPath(); g.moveTo(0, -7); g.lineTo(4, 5); g.lineTo(-4, 5); g.closePath(); g.fill(); g.restore();
  }
  // Spieler
  { const [x, y] = w2s(P.x, P.z); g.save(); g.translate(x, y); g.rotate(-P.heading + Math.PI); g.fillStyle = '#0d6b5c'; g.strokeStyle = '#fff'; g.lineWidth = 2; g.beginPath(); g.moveTo(0, -11); g.lineTo(7, 8); g.lineTo(0, 4); g.lineTo(-7, 8); g.closePath(); g.stroke(); g.fill(); g.restore(); g.beginPath(); g.arc(x, y, (ENV.night > .5 ? 70 : 140) * CH.s, 0, 7); g.strokeStyle = 'rgba(13,107,92,.35)'; g.lineWidth = 1; g.stroke(); }
  // Windrose
  const cx = innerWidth - 80, cy = innerHeight - 90;
  g.save(); g.translate(cx, cy); g.strokeStyle = '#3a2614'; g.fillStyle = 'rgba(58,38,20,.85)'; g.lineWidth = 1.2;
  g.beginPath(); g.arc(0, 0, 44, 0, 7); g.stroke(); for (let i = 0; i < 8; i++) { const a = i * Math.PI / 4, r = i % 2 ? 22 : 40; g.beginPath(); g.moveTo(0, 0); g.lineTo(Math.sin(a) * r, -Math.cos(a) * r); g.stroke(); }
  g.font = '15px "IM Fell English SC", Georgia, serif'; g.fillText('N', -5, -48);
  g.rotate(-W.wind.dir + Math.PI); g.fillStyle = '#8c1414'; g.beginPath(); g.moveTo(0, 34); g.lineTo(6, 14); g.lineTo(-6, 14); g.closePath(); g.fill(); g.restore();
  // Tooltip
  const tt = $('#charttip');
  if (CH.hover) {
    const p = CH.hover, [x, y] = w2s(p.x, p.z);
    tt.style.display = 'block'; tt.style.left = Math.min(innerWidth - 270, x + 14) + 'px'; tt.style.top = Math.min(innerHeight - 160, y + 10) + 'px';
    if (tt.dataset.p !== p.id) { tt.dataset.p = p.id; tt.innerHTML = `<b>${esc(p.name)}</b><span>${NATIONS[p.nat].name}${p.haven ? ' · Piratenhafen' : p.free ? ' · Freihafen' : ''}</span><span>Werft bis: ${SHIPS[p.yard].name}</span><span>Billig: ${p.prod.map(g2 => GOODS.find(x => x.id === g2).name).join(', ')}</span><span>Gefragt: ${p.dem.map(g2 => GOODS.find(x => x.id === g2).name).join(', ')}</span><span>Hölzer: ${p.woods.map(w => WOODS[w].name).join(', ')}</span><small>Klick: Kurs setzen</small>`; }
  } else tt.style.display = 'none';
}
function chartPortAt(mx, my) { let best = null, bd = 14; for (const p of PORTS) { const [x, y] = w2s(p.x, p.z), d = Math.hypot(x - mx, y - my); if (d < bd) { bd = d; best = p; } } return best; }
function setupChart() {
  const cv = $('#chartcv');
  cv.addEventListener('pointerdown', e => { CH.drag = { x: e.clientX, y: e.clientY, ox: CH.ox, oy: CH.oy, moved: false }; cv.setPointerCapture(e.pointerId); });
  cv.addEventListener('pointermove', e => {
    if (CH.drag) { const dx = e.clientX - CH.drag.x, dy = e.clientY - CH.drag.y; if (Math.hypot(dx, dy) > 5) CH.drag.moved = true; if (CH.drag.moved) { CH.ox = CH.drag.ox + dx; CH.oy = CH.drag.oy + dy; } }
    CH.hover = chartPortAt(e.clientX, e.clientY);
  });
  cv.addEventListener('pointerup', e => {
    const d = CH.drag; CH.drag = null; if (!d || d.moved) return;
    const p = chartPortAt(e.clientX, e.clientY);
    if (p) setCourseToPort(p); else { const [x, z] = s2w(e.clientX, e.clientY); setCourse(x, z); }
  });
  cv.addEventListener('wheel', e => { e.preventDefault(); const k = Math.exp(-e.deltaY * .0015), [wx, wz] = s2w(e.clientX, e.clientY); CH.s = clamp(CH.s * k, .25, 6); CH.ox = e.clientX - (wx - W_MINX) * CH.s; CH.oy = e.clientY - (wz - W_MINZ) * CH.s; }, { passive: false });
  $('#chartclose').onclick = () => chartOpen(false);
  $('#chartme').onclick = () => { CH.ox = innerWidth / 2 - (P.x - W_MINX) * CH.s; CH.oy = innerHeight / 2 - (P.z - W_MINZ) * CH.s; };
}

// ================= Inventar =================
function invOpen(on) {
  const el = $('#inv'); const show = on === undefined ? !el.classList.contains('on') : on;
  el.classList.toggle('on', show); if (show) renderInv();
}
function renderInv() {
  const el = $('#inv'); if (!el.classList.contains('on')) return;
  const cap = fleetCapacity(), used = cargoUsed(), crew = S.fleet.reduce((a, s) => a + s.crew, 0), crewMax = S.fleet.reduce((a, s) => a + shipStats(s).crewMax, 0);
  const goods = GOODS.filter(g => S.cargo[g.id] > 0);
  el.innerHTML = `<div class="ihead"><h2>Inventar</h2><button id="invclose" aria-label="Schließen">Schließen</button></div>
  <div class="ikpi"><div><b>${fmt(S.gold)}</b><span>Taler</span></div><div><b>${used}/${cap}</b><span>Lasten im Laderaum</span></div><div><b>${crew}/${crewMax}</b><span>Mann an Bord</span></div><div><b>${fmt(crew * .35)}</b><span>Heuer pro Tag</span></div></div>
  <h3>Laderaum</h3>
  ${goods.length ? `<table class="tbl"><thead><tr><th>Ware</th><th>Menge</th><th>Ø Einkauf</th><th></th></tr></thead><tbody>${goods.map(g => `<tr><td>${g.name}</td><td>${S.cargo[g.id]}</td><td>${S.cost && S.cost[g.id] ? Math.round(S.cost[g.id]) : '—'}</td><td class="tb"><button data-dump="${g.id}" data-n="10">10 über Bord</button></td></tr>`).join('')}</tbody></table>` : '<p class="hint">Der Laderaum ist leer.</p>'}
  <div class="capbar"><b style="width:${cap ? used / cap * 100 : 0}%"></b></div>
  <h3>Flotte und Besatzung</h3>
  ${S.fleet.map((s, i) => { const st = shipStats(s); return `<div class="ishp"><div class="ist"><b>${i === 0 ? 'Flaggschiff · ' : ''}${esc(s.name)}</b><small>${SHIPS[s.ci].name} · ${WOODS[s.frame].name}/${WOODS[s.plank].name}</small></div>
    <div class="igrid"><span>Rumpf</span>${bar(s.hp, st.maxHp, 'hp')}<em>${Math.round(s.hp)}/${st.maxHp}</em>
    <span>Segel</span>${bar(s.sails, 100, 'sl')}<em>${Math.round(s.sails)} %</em>
    <span>Besatzung</span>${bar(s.crew, st.crewMax, 'cr')}<em>${s.crew}/${st.crewMax}</em></div>
    <p class="hint">${st.guns} Kanonen (${st.cal}-Pfünder) · ${st.cargo} Lasten · ${st.spd.toFixed(1)} kn · Panzerung ${st.armor}</p></div>`; }).join('')}`;
  $('#invclose').onclick = () => invOpen(false);
  el.querySelectorAll('[data-dump]').forEach(b => b.onclick = () => { const g = b.dataset.dump; S.cargo[g] = Math.max(0, S.cargo[g] - 10); if (!S.cargo[g]) delete S.cargo[g]; renderInv(); refreshHUD(); });
}
