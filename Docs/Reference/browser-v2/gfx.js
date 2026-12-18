// ================= Grafik: Rauschen, Himmel, Wasser, Gelände, Schiffe, Flaggen, Partikel, Ton =================
'use strict';
function hash2(x, y) { let h = Math.imul(x | 0, 374761393) + Math.imul(y | 0, 668265263); h = Math.imul(h ^ (h >>> 13), 1274126177); h ^= h >>> 16; return (h >>> 0) / 4294967295; }
function vnoise(x, y) { const xi = Math.floor(x), yi = Math.floor(y), xf = x - xi, yf = y - yi; const u = xf * xf * (3 - 2 * xf), v = yf * yf * (3 - 2 * yf); const a = hash2(xi, yi), b = hash2(xi + 1, yi), c = hash2(xi, yi + 1), d = hash2(xi + 1, yi + 1); return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v; }
function fbm(x, y, o = 4) { let s = 0, a = .5, f = 1, n = 0; for (let i = 0; i < o; i++) { s += a * vnoise(x * f + i * 17.3, y * f - i * 9.1); n += a; f *= 2; a *= .5; } return s / n; }
const clamp = (v, a, b) => v < a ? a : v > b ? b : v;
const lerp = (a, b, t) => a + (b - a) * t;
const smooth = (a, b, x) => { const t = clamp((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); };
function angDiff(a, b) { let d = b - a; while (d > Math.PI) d -= 2 * Math.PI; while (d < -Math.PI) d += 2 * Math.PI; return d; }
const rnd = (a, b) => a + Math.random() * (b - a);
const pick = a => a[Math.floor(Math.random() * a.length)];

const GLSL_NOISE = `
float hsh(vec2 p){return fract(sin(dot(p,vec2(127.1,311.7)))*43758.5453);}
float vn(vec2 p){vec2 i=floor(p),f=fract(p);f=f*f*(3.-2.*f);return mix(mix(hsh(i),hsh(i+vec2(1,0)),f.x),mix(hsh(i+vec2(0,1)),hsh(i+vec2(1,1)),f.x),f.y);}
`;

// ---------- gemeinsame Licht-/Umgebungsparameter ----------
const ENV = {
  sun: new THREE.Vector3(0, 1, 0), light: new THREE.Vector3(0, 1, 0),
  lightCol: new THREE.Color(1, 1, 1), amb: new THREE.Color(.4, .4, .45),
  top: new THREE.Color(), hor: new THREE.Color(), deep: new THREE.Color(), shallow: new THREE.Color(),
  day: 1, night: 0, time: 0
};
const C3 = (r, g, b) => new THREE.Color(r, g, b);
const SKY_KEYS = [ // [elev, top, horizon, light, amb]
  [-.35, C3(.008, .015, .045), C3(.03, .05, .1), C3(.25, .3, .45), C3(.05, .07, .12)],
  [-.08, C3(.04, .07, .18), C3(.25, .2, .3), C3(.35, .3, .4), C3(.1, .1, .16)],
  [.03, C3(.2, .3, .55), C3(1, .55, .3), C3(1, .55, .3), C3(.3, .25, .3)],
  [.2, C3(.25, .48, .8), C3(.85, .75, .62), C3(1, .85, .65), C3(.38, .4, .45)],
  [.6, C3(.2, .47, .85), C3(.7, .84, .95), C3(1, .97, .9), C3(.42, .46, .52)]
];
function updateEnv(hour) {
  const a = (hour - 6) / 24 * Math.PI * 2;
  ENV.sun.set(Math.cos(a) * .85, Math.sin(a), .38).normalize();
  const e = ENV.sun.y;
  let i = 0; while (i < SKY_KEYS.length - 2 && e > SKY_KEYS[i + 1][0]) i++;
  const k0 = SKY_KEYS[i], k1 = SKY_KEYS[i + 1], t = clamp((e - k0[0]) / (k1[0] - k0[0]), 0, 1);
  ENV.top.copy(k0[1]).lerp(k1[1], t); ENV.hor.copy(k0[2]).lerp(k1[2], t);
  ENV.lightCol.copy(k0[3]).lerp(k1[3], t); ENV.amb.copy(k0[4]).lerp(k1[4], t);
  ENV.day = smooth(-.12, .15, e); ENV.night = 1 - ENV.day;
  if (e > -.05) ENV.light.copy(ENV.sun); else ENV.light.set(-ENV.sun.x, Math.max(.3, -ENV.sun.y), -ENV.sun.z).normalize();
  if (e > -.05) ENV.lightCol.multiplyScalar(smooth(-.05, .12, e) * .9 + .1);
  const dl = .38 + .62 * ENV.day;
  ENV.deep.setRGB(.015, .11, .21).multiplyScalar(dl);
  ENV.shallow.setRGB(.08, .6, .58).multiplyScalar(dl);
}

// ---------- Himmel ----------
function makeSky() {
  const mat = new THREE.ShaderMaterial({
    uniforms: { uSun: { value: ENV.sun }, uTop: { value: ENV.top }, uHor: { value: ENV.hor }, uDay: { value: 1 }, uT: { value: 0 }, uLC: { value: ENV.lightCol }, uAmb: { value: ENV.amb } },
    vertexShader: `varying vec3 vD;void main(){vD=position;vec4 p=projectionMatrix*modelViewMatrix*vec4(position,1.);gl_Position=p.xyww;}`,
    fragmentShader: `uniform vec3 uSun,uTop,uHor,uLC,uAmb;uniform float uDay,uT;varying vec3 vD;
    float h3(vec3 p){return fract(sin(dot(p,vec3(12.9898,78.233,45.164)))*43758.5453);}
    ${GLSL_NOISE}
    float cfbm(vec2 p){float s=0.,a=.5;for(int i=0;i<5;i++){s+=a*vn(p);p=p*2.03+vec2(1.7,9.2);a*=.5;}return s;}
    void main(){vec3 d=normalize(vD);float y=d.y;
      vec3 c=mix(uHor,uTop,pow(clamp(y,0.,1.),.5));
      float sd=max(dot(d,uSun),0.);float low=1.-smoothstep(0.,.35,uSun.y);
      c+=vec3(1.,.5,.2)*pow(sd,6.)*.55*low*smoothstep(-.25,.05,uSun.y);
      c+=vec3(1.,.9,.7)*pow(sd,64.)*.5*smoothstep(-.1,.05,uSun.y);
      c+=vec3(1.,.97,.85)*smoothstep(.9993,.9996,sd)*2.;
      float md=max(dot(d,-uSun),0.);c+=vec3(.85,.9,1.)*smoothstep(.99955,.9998,md)*(1.-uDay);
      c+=vec3(.5,.6,.8)*pow(md,200.)*.25*(1.-uDay);
      vec3 q=floor(d*420.);float s=h3(q);c+=vec3(.9,.92,1.)*step(.9982,s)*(1.-uDay)*smoothstep(.02,.25,y)*(.5+.5*h3(q+1.));
      if(y>0.){vec2 cp=d.xz/(y+.12)*1.6+vec2(uT*.012,uT*.004);float n=cfbm(cp);float cov=smoothstep(.48,.78,n)*smoothstep(0.,.18,y);
        float sh=cfbm(cp+uSun.xz*.08);vec3 lit=uLC*1.1+uAmb*1.2;vec3 cc=mix(lit,uAmb*1.4+uLC*.3,clamp((sh-n)*3.+.35,0.,1.));
        cc=mix(cc,uHor*.9,smoothstep(.25,0.,y)*.6);c=mix(c,cc,cov*.9);}
      c=mix(c,uHor*.8,smoothstep(0.,-.08,y));
      gl_FragColor=vec4(c,1.);}`,
    side: THREE.BackSide, depthWrite: false, fog: false
  });
  const m = new THREE.Mesh(new THREE.SphereGeometry(5000, 32, 16), mat);
  m.renderOrder = -10; m.frustumCulled = false;
  m.onBeforeRender = (r, s, cam) => { m.position.copy(cam.position); mat.uniforms.uDay.value = ENV.day; mat.uniforms.uT.value = performance.now() / 1000; };
  return m;
}

// ---------- Wasser ----------
function linkU(m, o) { for (const k in o) m.uniforms[k].value = o[k]; return m; }
function makeWaterMaterial(opts) {
  return linkU(new THREE.ShaderMaterial({
    uniforms: THREE.UniformsUtils.merge([THREE.UniformsLib.fog, {
      uTime: { value: 0 }, uAmp: { value: opts.amp || 0 }, uLight: { value: ENV.light }, uLightCol: { value: ENV.lightCol },
      uTop: { value: ENV.top }, uHor: { value: ENV.hor }, uDeep: { value: ENV.deep }, uShallow: { value: ENV.shallow },
      uMap: { value: opts.map || null }, uUseMap: { value: opts.map ? 1 : 0 }, uRect: { value: opts.rect || new THREE.Vector4(0, 0, 1, 1) },
      uScale: { value: opts.scale || 1 }, uDay: { value: 1 }
    }]),
    vertexShader: `uniform float uTime,uAmp;varying vec3 vW;
    #include <fog_pars_vertex>
    float wv(vec2 p){return sin(dot(p,vec2(.071,.031))+uTime*1.05)*.55+sin(dot(p,vec2(-.042,.083))+uTime*.83)*.4+sin(dot(p,vec2(.12,-.1))+uTime*1.6)*.22;}
    void main(){vec4 w=modelMatrix*vec4(position,1.);w.y+=wv(w.xz)*uAmp;vW=w.xyz;vec4 mvPosition=viewMatrix*w;gl_Position=projectionMatrix*mvPosition;
    #include <fog_vertex>
    }`,
    fragmentShader: `uniform float uTime,uAmp,uUseMap,uScale,uDay;uniform vec3 uLight,uLightCol,uTop,uHor,uDeep,uShallow;uniform sampler2D uMap;uniform vec4 uRect;varying vec3 vW;
    #include <fog_pars_fragment>
    ${GLSL_NOISE}
    void main(){vec2 p=vW.xz*uScale;vec2 g=vec2(0.);float t=uTime;float cd=length(cameraPosition-vW);float fd=1.-smoothstep(60.,700.,cd*uScale);
      g+=uAmp*(.55*cos(dot(vW.xz,vec2(.071,.031))+t*1.05)*vec2(.071,.031)+.4*cos(dot(vW.xz,vec2(-.042,.083))+t*.83)*vec2(-.042,.083)+.22*cos(dot(vW.xz,vec2(.12,-.1))+t*1.6)*vec2(.12,-.1));
      for(int i=0;i<9;i++){float fi=float(i);float a=fi*2.39996+.3;vec2 k=vec2(cos(a),sin(a))*(.32+fi*.26);float am=.11/(1.+fi*.45)*mix(.15,1.,fd)*(fi>4.?fd:1.);g+=am*cos(dot(p,k)+t*(1.1+fi*.41))*k;}
      float rn=vn(p*1.7+vec2(t*.3,t*.2))-.5;g+=vec2(rn)*.06*fd;g+=(vec2(vn(p*.05+t*.02),vn(p*.05+9.-t*.02))-.5)*.12;
      vec3 N=normalize(vec3(-g.x,1.,-g.y));vec3 V=normalize(cameraPosition-vW);
      float fr=.02+.98*pow(1.-max(dot(N,V),0.),5.);
      vec3 R=reflect(-V,N);R.y=abs(R.y);
      vec3 sky=mix(uHor,uTop,pow(R.y,.5));
      float depth=40.;
      if(uUseMap>.5){vec2 uv=(vW.xz-uRect.xy)/uRect.zw;depth=-(texture2D(uMap,uv).r*50.-25.);}
      vec3 base=mix(uShallow,uDeep,smoothstep(.3,11.,depth));
      base+=uDeep*.35*max(dot(N,vec3(.3,.6,.2)),0.);
      vec3 c=mix(base,sky,fr*.85);
      float sp=max(dot(R,uLight),0.);
      c+=uLightCol*(pow(sp,350.)*4.+pow(sp,30.)*.12)*mix(.18,1.,uDay);
      if(uUseMap>.5){float f=smoothstep(1.4,.15,depth)*(.55+.45*sin(depth*9.-t*1.8+rn*6.));c=mix(c,vec3(.92)*(uLightCol*.6+.25),clamp(f,0.,1.)*.75);}
      gl_FragColor=vec4(c,1.);
      #include <fog_fragment>
    }`,
    fog: true
  }), { uLight: ENV.light, uLightCol: ENV.lightCol, uTop: ENV.top, uHor: ENV.hor, uDeep: ENV.deep, uShallow: ENV.shallow, uMap: opts.map || null });
}

// ---------- Gelände ----------
function makeTerrainMaterial() {
  return linkU(new THREE.ShaderMaterial({
    uniforms: THREE.UniformsUtils.merge([THREE.UniformsLib.fog, { uLight: { value: ENV.light }, uLightCol: { value: ENV.lightCol }, uAmb: { value: ENV.amb } }]),
    vertexShader: `varying vec3 vW;varying vec3 vN;
    #include <fog_pars_vertex>
    void main(){vec4 w=modelMatrix*vec4(position,1.);vW=w.xyz;vN=normalize(mat3(modelMatrix)*normal);vec4 mvPosition=viewMatrix*w;gl_Position=projectionMatrix*mvPosition;
    #include <fog_vertex>
    }`,
    fragmentShader: `uniform vec3 uLight,uLightCol,uAmb;varying vec3 vW;varying vec3 vN;
    #include <fog_pars_fragment>
    ${GLSL_NOISE}
    void main(){float h=vW.y;float n=vn(vW.xz*.12)*.6+vn(vW.xz*.55)*.4;vec3 N=normalize(vN);
      vec3 sand=vec3(.86,.78,.57),grass=vec3(.36,.55,.2),jungle=vec3(.12,.31,.11),rock=vec3(.46,.42,.36),wet=vec3(.5,.46,.34);
      vec3 c=mix(jungle,grass,n*n*1.3);
      c=mix(c,jungle*.8,smoothstep(5.,13.,h));
      c=mix(c,rock,smoothstep(.83,.66,N.y));
      c=mix(c,rock*1.15,smoothstep(20.,30.,h+n*5.));
      c=mix(sand,c,smoothstep(.7,1.9,h+n*.9));
      c=mix(wet*.6,c,smoothstep(-.6,.3,h));
      float d=max(dot(N,uLight),0.);
      vec3 col=c*(uAmb*1.1+uLightCol*d*1.05);
      gl_FragColor=vec4(col,1.);
      #include <fog_fragment>
    }`,
    fog: true
  }), { uLight: ENV.light, uLightCol: ENV.lightCol, uAmb: ENV.amb });
}

// ---------- Flaggen ----------
const FLAG_EMBLEMS = { none: 'Keins', skull: 'Totenkopf', swords: 'Gekreuzte Säbel', hourglass: 'Stundenglas', star: 'Stern', anchor: 'Anker', crown: 'Krone', heart: 'Herz', bones: 'Skelett mit Speer' };
const FLAG_PATTERNS = { plain: 'Einfarbig', hsplit: 'Waagrecht geteilt', vsplit: 'Senkrecht geteilt', cross: 'Kreuz', saltire: 'Andreaskreuz', quarter: 'Geviertelt', border: 'Bord', diag: 'Schräg geteilt', stripes: 'Streifen' };
function drawEmblem(g, kind, cx, cy, s, col) {
  g.fillStyle = col; g.strokeStyle = col; g.lineCap = 'round'; g.lineJoin = 'round';
  const bg = g.__bg || '#000';
  if (kind === 'skull' || kind === 'bones') {
    g.lineWidth = s * .16;
    if (kind === 'skull') { g.beginPath(); g.moveTo(cx - s * .62, cy + s * .2); g.lineTo(cx + s * .62, cy + s * .95); g.moveTo(cx + s * .62, cy + s * .2); g.lineTo(cx - s * .62, cy + s * .95); g.stroke(); }
    g.beginPath(); g.arc(cx, cy - s * .12, s * .42, 0, Math.PI * 2); g.fill();
    g.fillRect(cx - s * .24, cy + s * .1, s * .48, s * .32);
    g.fillStyle = bg; g.beginPath(); g.arc(cx - s * .16, cy - s * .1, s * .11, 0, 7); g.arc(cx + s * .16, cy - s * .1, s * .11, 0, 7); g.fill();
    g.beginPath(); g.moveTo(cx, cy + s * .02); g.lineTo(cx - s * .05, cy + s * .14); g.lineTo(cx + s * .05, cy + s * .14); g.fill();
    if (kind === 'bones') { g.strokeStyle = col; g.lineWidth = s * .08; g.beginPath(); g.moveTo(cx + s * .7, cy - s * .9); g.lineTo(cx + s * .7, cy + s); g.stroke(); g.fillStyle = col; g.beginPath(); g.moveTo(cx + s * .55, cy - s * .7); g.lineTo(cx + s * .7, cy - s * 1.05); g.lineTo(cx + s * .85, cy - s * .7); g.fill(); g.lineWidth = s * .12; g.beginPath(); g.moveTo(cx, cy + s * .45); g.lineTo(cx, cy + s * 1.0); g.moveTo(cx - s * .4, cy + s * .6); g.lineTo(cx + s * .4, cy + s * .6); g.stroke(); }
  } else if (kind === 'swords') {
    g.lineWidth = s * .12;
    for (const sg of [-1, 1]) { g.beginPath(); g.moveTo(cx - sg * s * .75, cy + s * .75); g.quadraticCurveTo(cx + sg * s * .1, cy - s * .1, cx + sg * s * .75, cy - s * .8); g.stroke(); g.beginPath(); g.moveTo(cx - sg * s * .8, cy + s * .45); g.lineTo(cx - sg * s * .4, cy + s * .85); g.stroke(); }
  } else if (kind === 'hourglass') {
    g.beginPath(); g.moveTo(cx - s * .45, cy - s * .7); g.lineTo(cx + s * .45, cy - s * .7); g.lineTo(cx, cy); g.lineTo(cx + s * .45, cy + s * .7); g.lineTo(cx - s * .45, cy + s * .7); g.lineTo(cx, cy); g.closePath(); g.fill();
    g.fillRect(cx - s * .6, cy - s * .82, s * 1.2, s * .12); g.fillRect(cx - s * .6, cy + s * .7, s * 1.2, s * .12);
  } else if (kind === 'star') {
    g.beginPath(); for (let i = 0; i < 10; i++) { const r = i % 2 ? s * .32 : s * .78, a = i * Math.PI / 5 - Math.PI / 2; g.lineTo(cx + Math.cos(a) * r, cy + Math.sin(a) * r); } g.closePath(); g.fill();
  } else if (kind === 'anchor') {
    g.lineWidth = s * .13; g.beginPath(); g.moveTo(cx, cy - s * .6); g.lineTo(cx, cy + s * .75); g.moveTo(cx - s * .35, cy - s * .3); g.lineTo(cx + s * .35, cy - s * .3); g.stroke();
    g.beginPath(); g.arc(cx, cy + s * .2, s * .55, .25, Math.PI - .25); g.stroke(); g.beginPath(); g.arc(cx, cy - s * .75, s * .16, 0, 7); g.stroke();
  } else if (kind === 'crown') {
    g.beginPath(); g.moveTo(cx - s * .7, cy + s * .45); g.lineTo(cx - s * .75, cy - s * .4); g.lineTo(cx - s * .35, cy); g.lineTo(cx, cy - s * .6); g.lineTo(cx + s * .35, cy); g.lineTo(cx + s * .75, cy - s * .4); g.lineTo(cx + s * .7, cy + s * .45); g.closePath(); g.fill();
  } else if (kind === 'heart') {
    g.beginPath(); g.moveTo(cx, cy + s * .7); g.bezierCurveTo(cx - s * 1.1, cy - s * .1, cx - s * .5, cy - s * .95, cx, cy - s * .35); g.bezierCurveTo(cx + s * .5, cy - s * .95, cx + s * 1.1, cy - s * .1, cx, cy + s * .7); g.fill();
  }
}
function drawFlag(cv, f) {
  const g = cv.getContext('2d'), w = cv.width, h = cv.height;
  g.clearRect(0, 0, w, h);
  if (f.nat) {
    const n = f.nat;
    if (n === 'ENG') { g.fillStyle = '#b3172b'; g.fillRect(0, 0, w, h); g.fillStyle = '#fff'; g.fillRect(0, 0, w * .45, h * .5); g.fillStyle = '#b3172b'; g.fillRect(w * .19, 0, w * .07, h * .5); g.fillRect(0, h * .2, w * .45, h * .1); }
    else if (n === 'ESP') { g.fillStyle = '#f3efe4'; g.fillRect(0, 0, w, h); g.strokeStyle = '#b11a1a'; g.lineWidth = h * .14; g.beginPath(); g.moveTo(w * .15, h * .1); g.lineTo(w * .85, h * .9); g.moveTo(w * .85, h * .1); g.lineTo(w * .15, h * .9); g.stroke(); }
    else if (n === 'FRA') { g.fillStyle = '#f5f2ea'; g.fillRect(0, 0, w, h); g.fillStyle = '#c9a227'; for (const [x, y] of [[.3, .3], [.7, .3], [.5, .7]]) { const cx = x * w, cy = y * h, s = h * .14; g.beginPath(); g.ellipse(cx, cy - s * .3, s * .3, s * .7, 0, 0, 7); g.ellipse(cx - s * .55, cy, s * .25, s * .5, -.8, 0, 7); g.ellipse(cx + s * .55, cy, s * .25, s * .5, .8, 0, 7); g.fill(); g.fillRect(cx - s * .7, cy + s * .25, s * 1.4, s * .2); } }
    else if (n === 'NED') { const c = ['#ae1c28', '#f4f1ea', '#21468b']; c.forEach((cc, i) => { g.fillStyle = cc; g.fillRect(0, i * h / 3, w, h / 3 + 1); }); }
    else if (n === 'DAN') { g.fillStyle = '#c60c30'; g.fillRect(0, 0, w, h); g.fillStyle = '#fff'; g.fillRect(w * .3, 0, w * .12, h); g.fillRect(0, h * .42, w, h * .16); }
    else { g.fillStyle = '#111'; g.fillRect(0, 0, w, h); g.__bg = '#111'; drawEmblem(g, 'skull', w / 2, h * .42, h * .36, '#eee'); }
    return;
  }
  const c1 = f.c1 || '#111', c2 = f.c2 || '#eee';
  g.fillStyle = c1; g.fillRect(0, 0, w, h); g.fillStyle = c2;
  switch (f.bg) {
    case 'hsplit': g.fillRect(0, h / 2, w, h / 2); break;
    case 'vsplit': g.fillRect(w / 2, 0, w / 2, h); break;
    case 'cross': g.fillRect(w * .3, 0, w * .12, h); g.fillRect(0, h * .42, w, h * .16); break;
    case 'saltire': g.strokeStyle = c2; g.lineWidth = h * .15; g.beginPath(); g.moveTo(0, 0); g.lineTo(w, h); g.moveTo(w, 0); g.lineTo(0, h); g.stroke(); break;
    case 'quarter': g.fillRect(w / 2, 0, w / 2, h / 2); g.fillRect(0, h / 2, w / 2, h / 2); break;
    case 'border': g.fillRect(0, 0, w, h); g.fillStyle = c1; g.fillRect(w * .1, h * .14, w * .8, h * .72); break;
    case 'diag': g.beginPath(); g.moveTo(w, 0); g.lineTo(w, h); g.lineTo(0, h); g.fill(); break;
    case 'stripes': for (let i = 1; i < 7; i += 2) g.fillRect(0, i * h / 7, w, h / 7); break;
  }
  g.__bg = c1;
  if (f.emblem && f.emblem !== 'none') drawEmblem(g, f.emblem, w / 2, h * .45, h * .34, f.ec || '#eee');
}
const flagTexCache = {};
function flagTexture(f) {
  const key = JSON.stringify(f);
  if (flagTexCache[key]) return flagTexCache[key];
  const cv = document.createElement('canvas'); cv.width = 160; cv.height = 104; drawFlag(cv, f);
  const t = new THREE.CanvasTexture(cv); t.anisotropy = 4;
  return flagTexCache[key] = t;
}

// ---------- Schiffsmodelle ----------
const matCache = {};
function lambert(col, extra) { const k = col + JSON.stringify(extra || {}); return matCache[k] || (matCache[k] = new THREE.MeshLambertMaterial(Object.assign({ color: col }, extra || {}))); }
const HULL_MAT = new THREE.MeshLambertMaterial({ vertexColors: true });
const DECK_MAT = new THREE.MeshLambertMaterial({ color: '#8a6a48' });
const WOOD_MAT = new THREE.MeshLambertMaterial({ color: '#4a3524' });
const DARK_MAT = new THREE.MeshLambertMaterial({ color: '#141210' });
const IRON_MAT = new THREE.MeshLambertMaterial({ color: '#2a2a2c' });
const ROPE_MAT = new THREE.LineBasicMaterial({ color: '#2b2118', transparent: true, opacity: .75 });
const LAMP_MAT = new THREE.MeshBasicMaterial({ color: '#ffcc66' });
const LID_MAT = new THREE.MeshLambertMaterial({ color: '#7a2a1c' });
const WIN_MAT = new THREE.MeshBasicMaterial({ color: '#2c2418' });

function shipShape(c) {
  const L = c.L, B = c.B, F = c.F, D = c.D, cast = c.castle;
  const w = t => {
    let f = 1;
    if (t > .55) f = Math.pow(Math.max(0, 1 - Math.pow((t - .55) / .45, 2)), .62);
    else if (t < .22) f = .7 + .3 * Math.sin(t / .22 * Math.PI / 2);
    return B / 2 * f;
  };
  const deck = t => F + .55 * Math.pow((t - .5) * 2, 2) + (cast > 0 ? cast * F * .55 * smooth(.2, .05, t) + cast * F * .25 * smooth(.85, .95, t) : 0) + (t < .08 ? .3 : 0);
  const bot = t => -D * (t > .78 ? 1 - Math.pow((t - .78) / .22, 2) * .75 : t < .1 ? .85 + .15 * t / .1 : 1);
  const g = s => { const v = Math.sin(Math.min(s * 1.9, 1) * Math.PI / 2); return s > .7 ? v * (1 - (s - .7) * .28) : v; };
  return { w, deck, bot, g };
}

function buildShip(ci, paint, flag) {
  const c = SHIPS[ci], L = c.L, sh = shipShape(c);
  const grp = new THREE.Group();
  const NS = 34, NP = 26;
  const pos = [], col = [], idx = [];
  const cHull = new THREE.Color(paint.hull), cStripe = new THREE.Color(paint.stripe), cBot = new THREE.Color(paint.bottom || '#d9d2bf'), cRail = new THREE.Color(paint.hull).multiplyScalar(.55);
  const gunY = [];
  for (let k = 0; k < c.decks; k++) gunY.push(c.F * (.42 + k * (.5 / Math.max(1, c.decks))) + (c.decks > 1 ? -c.F * .12 : 0));
  const _cc = new THREE.Color();
  const colorAt = (y, top, j, i) => {
    let c = cHull;
    if (y < .25) c = cBot; else if (y > top - .45) c = cRail;
    else { for (const gy of gunY) if (Math.abs(y - gy) < .55) c = cStripe; if (Math.abs(y - c0wale) < .22) c = cRail; }
    const k = y < .25 ? 1 : (j % 2 ? .9 : 1.04) * (.96 + .08 * hash2(i, j));
    return _cc.copy(c).multiplyScalar(k);
  };
  const c0wale = gunY[0] - c.F * .28;
  for (let i = 0; i <= NS; i++) {
    const t = i / NS, z = (t - .5) * L, wt = sh.w(t), dk = sh.deck(t), bt = sh.bot(t);
    for (let j = 0; j < NP * 2 - 1; j++) {
      const side = j < NP - 1 ? -1 : 1, s = side < 0 ? 1 - j / (NP - 1) : (j - (NP - 1)) / (NP - 1);
      const y = bt + (dk - bt) * s, x = side * wt * sh.g(s);
      pos.push(x, y, z); const cc = colorAt(y, dk, j, i); col.push(cc.r, cc.g, cc.b);
    }
  }
  const R = NP * 2 - 1;
  for (let i = 0; i < NS; i++) for (let j = 0; j < R - 1; j++) { const a = i * R + j, b = a + R; idx.push(a, a + 1, b, a + 1, b + 1, b); }
  // Heckspiegel
  const st = pos.length / 3; const t0 = 0, dk0 = sh.deck(0);
  pos.push(0, dk0 * .5, -L / 2); const cc0 = cHull; col.push(cc0.r, cc0.g, cc0.b);
  for (let j = 0; j < R - 1; j++) idx.push(st, j + 1, j);
  const hg = new THREE.BufferGeometry();
  hg.setAttribute('position', new THREE.Float32BufferAttribute(pos, 3)); hg.setAttribute('color', new THREE.Float32BufferAttribute(col, 3)); hg.setIndex(idx); hg.computeVertexNormals();
  const hull = new THREE.Mesh(hg, HULL_MAT); grp.add(hull);
  // Deck
  const dp = [], di = [];
  for (let i = 0; i <= NS; i++) { const t = i / NS, z = (t - .5) * L, x = sh.w(t) * sh.g(1) * .96, y = sh.deck(t) - .55; dp.push(-x, y, z, x, y, z); }
  for (let i = 0; i < NS; i++) { const a = i * 2; di.push(a, a + 2, a + 1, a + 1, a + 2, a + 3); }
  const dg = new THREE.BufferGeometry(); dg.setAttribute('position', new THREE.Float32BufferAttribute(dp, 3)); dg.setIndex(di); dg.computeVertexNormals();
  grp.add(new THREE.Mesh(dg, DECK_MAT));
  // Stückpforten + Kanonen
  const perSide = Math.ceil(c.guns / 2 / c.decks), ps = .32 + c.cal * .012;
  const portG = new THREE.BoxGeometry(.12, ps * 1.5, ps * 1.5), gunG = new THREE.CylinderGeometry(ps * .28, ps * .34, ps * 2.2, 6); gunG.rotateZ(Math.PI / 2);
  const nP = perSide * 2 * c.decks;
  const ports = new THREE.InstancedMesh(portG, DARK_MAT, nP), guns = new THREE.InstancedMesh(gunG, IRON_MAT, nP), lids = new THREE.InstancedMesh(new THREE.BoxGeometry(.1, ps * 1.45, ps * 1.45), LID_MAT, nP);
  const lq = new THREE.Quaternion(), lv = new THREE.Vector3(), ls = new THREE.Vector3(1, 1, 1);
  const m4 = new THREE.Matrix4(); let n = 0;
  for (let k = 0; k < c.decks; k++) for (let i = 0; i < perSide; i++) for (const sd of [-1, 1]) {
    const t = .2 + .58 * (perSide > 1 ? i / (perSide - 1) : .5), z = (t - .5) * L, y = gunY[k], bt = sh.bot(t), dk = sh.deck(t);
    const s = clamp((y - bt) / (dk - bt), 0, 1), x = sd * sh.w(t) * sh.g(s);
    m4.makeTranslation(x, y, z); ports.setMatrixAt(n, m4); m4.makeTranslation(x + sd * ps * .6, y, z); guns.setMatrixAt(n, m4);
    lq.setFromEuler(new THREE.Euler(0, 0, sd * .95)); m4.compose(lv.set(x + sd * ps * .45, y + ps * 1.15, z), lq, ls); lids.setMatrixAt(n, m4); n++;
  }
  grp.add(ports, guns, lids);
  if (c.decks > 1) { const w2 = new THREE.Mesh(new THREE.PlaneGeometry(c.B * .55, c.F * .25), WIN_MAT); w2.position.set(0, sh.deck(0) - c.F * .95 - c.castle * .3, -L / 2 + .15); w2.rotation.y = Math.PI; grp.add(w2); }
  if (L >= 30) { const boat = new THREE.Mesh(new THREE.BoxGeometry(c.B * .32, .8, L * .11), WOOD_MAT); boat.position.set(0, sh.deck(.6) - .1, (.6 - .5) * L); grp.add(boat); }
  if (L >= 42) for (const sx of [-1, 1]) { const l2 = new THREE.Mesh(new THREE.SphereGeometry(.35 + L * .006, 6, 4), LAMP_MAT); l2.position.set(sx * c.B * .3, sh.deck(0) + 1.2, -L / 2 + .6); grp.add(l2); }
  // Heckfenster
  const wf = new THREE.Mesh(new THREE.PlaneGeometry(c.B * .5, c.F * .35 * (1 + c.castle * .5)), WIN_MAT);
  wf.position.set(0, sh.deck(0) - c.F * .45 - c.castle * .3, -L / 2 - .05); wf.rotation.y = Math.PI; grp.add(wf);
  const lamp = new THREE.Mesh(new THREE.SphereGeometry(.35 + L * .006, 6, 4), LAMP_MAT); lamp.position.set(0, sh.deck(0) + 1.4, -L / 2 + .5); grp.add(lamp);
  // Masten & Segel
  const sailMat = lambert(paint.sail, { side: THREE.DoubleSide, vertexColors: true });
  const seam = (geo, uOf) => { const p = geo.attributes.position, cl = []; for (let v = 0; v < p.count; v++) { const u = uOf(v), k = .86 + .14 * Math.pow(Math.abs(Math.cos(u * Math.PI * 7)), .3); cl.push(k, k, k * .98); } geo.setAttribute('color', new THREE.Float32BufferAttribute(cl, 3)); };
  const ud = { sails: [], levels: [], flag: null, L, ci, lamp, winMat: wf, masts: [], mastParts: [] };
  const mastDef = { 1: [.58], 2: [.66, .4], 3: [.72, .5, .27], 4: [.74, .53, .32, .16] }[c.masts];
  const mastH = { 1: [1.0], 2: [.82, .88], 3: [.82, .9, .68], 4: [.78, .85, .6, .45] }[c.masts];
  const rope = [];
  const bowT = .99, bowZ = (bowT - .5) * L, bowY = sh.deck(bowT);
  const bsLen = L * (c.rig === 'gaff' ? .45 : .32);
  const bsEnd = new THREE.Vector3(0, bowY + bsLen * .35, bowZ + bsLen * .93);
  const bs = new THREE.Mesh(new THREE.CylinderGeometry(L * .005, L * .008, bsLen, 6), WOOD_MAT);
  bs.position.set(0, bowY + bsLen * .17, bowZ + bsLen * .46); bs.rotation.x = Math.PI / 2 - .36; grp.add(bs);
  let mainTop = null;
  mastDef.forEach((mt, mi) => {
    const z = (mt - .5) * L, y0 = sh.deck(mt) - .5, H = L * mastH[mi] * (c.rig === 'gaff' ? 1.05 : 1);
    const m = new THREE.Mesh(new THREE.CylinderGeometry(L * .007, L * .012, H, 7), WOOD_MAT); m.position.set(0, y0 + H / 2, z); grp.add(m); ud.masts.push({ m, sg: null, jibs: [] });
    const top = new THREE.Vector3(0, y0 + H, z);
    if (mi === (c.masts === 1 ? 0 : 1) || (c.masts === 2 && mi === 1)) mainTop = top;
    // Wanten
    const sw = sh.w(mt) * .98, dkY = sh.deck(mt);
    for (const sd of [-1, 1]) {
      for (const dz of [-.06, 0, .06]) rope.push(top.x, top.y * .97, top.z, sd * sw, dkY, z + dz * L * .3);
      const za0 = z - .06 * L * .3, za1 = z + .06 * L * .3;
      for (let k = 1; k < 12; k++) { const t = k / 13 * .85; rope.push(lerp(sd * sw, 0, t), lerp(dkY, top.y * .97, t), lerp(za0, z, t), lerp(sd * sw, 0, t), lerp(dkY, top.y * .97, t), lerp(za1, z, t)); }
    }
    let rig = c.rig;
    if (rig === 'brigantine') rig = mi === 0 ? 'square' : 'gaff';
    if (rig === 'galleon') rig = mi < 2 ? 'square2' : 'lateen';
    const sg = new THREE.Group(); sg.position.set(0, 0, z); grp.add(sg); ud.masts[mi].sg = sg;
    if (rig === 'square' || rig === 'square2') {
      const lv = rig === 'square2' ? [[.25, .58, 2.0], [.62, .9, 1.45]] : [[.22, .47, 2.05], [.5, .74, 1.6], [.76, .92, 1.1]];
      lv.forEach((l, li) => {
        const ya = y0 + H * l[0], yb = y0 + H * l[1], wd = c.B * l[2] * (mi === 2 && c.masts === 3 ? .8 : 1), wt2 = wd * .85;
        const geo = new THREE.PlaneGeometry(1, 1, 14, 6), p = geo.attributes.position; const uu = [];
        for (let v = 0; v < p.count; v++) { const u = p.getX(v) + .5, h = p.getY(v) + .5; uu.push(u); const ww = lerp(wd, wt2, h); p.setXYZ(v, (u - .5) * ww, lerp(ya, yb, h), Math.sin(u * Math.PI) * Math.sin((h * .85 + .1) * Math.PI) * wd * .11); }
        geo.computeVertexNormals(); seam(geo, v => uu[v]);
        const s = new THREE.Mesh(geo, sailMat); sg.add(s);
        if (li < lv.length - 1) { const top = new THREE.Mesh(new THREE.BoxGeometry(c.B * .38, .25, c.B * .28), WOOD_MAT); top.position.set(0, yb + .4, z); grp.add(top); ud.masts[mi].top = ud.masts[mi].top || []; ud.masts[mi].top.push(top); }
        const yard = new THREE.Mesh(new THREE.CylinderGeometry(L * .004, L * .004, wt2 * 1.08, 5), WOOD_MAT); yard.rotation.z = Math.PI / 2; yard.position.set(0, yb, .15); sg.add(yard);
        ud.levels.push({ mesh: s, yard, li, n: lv.length });
      });
      ud.sails.push({ g: sg, type: 'square' });
    } else if (rig === 'gaff') {
      const zb = -L * (c.masts === 1 ? .42 : .26), ya = y0 + H * .1, yb = y0 + H * .66;
      const geo = new THREE.BufferGeometry(), P = [], I = [], N = 8;
      for (let a = 0; a <= N; a++) for (let b = 0; b <= N; b++) {
        const u = a / N, v = b / N; const zz = lerp(0, lerp(zb, zb * .75, v), u), yy = lerp(ya, lerp(yb, yb + H * .14, u), v);
        P.push(Math.sin(u * Math.PI) * Math.sin(v * Math.PI) * L * .035, yy, zz);
      }
      for (let a = 0; a < N; a++) for (let b = 0; b < N; b++) { const q = a * (N + 1) + b; I.push(q, q + N + 1, q + 1, q + 1, q + N + 1, q + N + 2); }
      geo.setAttribute('position', new THREE.Float32BufferAttribute(P, 3)); geo.setIndex(I); geo.computeVertexNormals(); seam(geo, v => Math.floor(v / (N + 1)) / N);
      const s = new THREE.Mesh(geo, sailMat); sg.add(s);
      const boom = new THREE.Mesh(new THREE.CylinderGeometry(L * .004, L * .005, -zb, 5), WOOD_MAT); boom.rotation.x = Math.PI / 2; boom.position.set(0, ya, zb / 2); sg.add(boom);
      // Gaffeltoppsegel
      const tg = new THREE.BufferGeometry(); tg.setAttribute('position', new THREE.Float32BufferAttribute([0, yb + H * .02, 0, 0, y0 + H * .98, 0, 0, yb + H * .13, zb * .7], 3)); tg.computeVertexNormals(); seam(tg, () => .5);
      const ts = new THREE.Mesh(tg, sailMat); sg.add(ts);
      ud.sails.push({ g: sg, type: 'fa' });
      ud.levels.push({ mesh: s, li: 0, n: 2 }, { mesh: ts, li: 1, n: 2 });
    } else if (rig === 'lateen') {
      const yl = y0 + H * .08, yt = y0 + H * 1.05, zf = L * .16, za = -L * .2;
      const geo = new THREE.BufferGeometry(), P = [], I = [], N = 8;
      for (let a = 0; a <= N; a++) for (let b = 0; b <= N - a; b++) {
        const u = a / N, v = b / N; // Dreieck: A=vorn unten, Bv=oben hinten, C=Schothorn
        const A = [0, yl, zf], Bp = [0, yt, za], Cp = [0, yl + H * .02, za * .9];
        const x = A[0] + (Bp[0] - A[0]) * v + (Cp[0] - A[0]) * u, y = A[1] + (Bp[1] - A[1]) * v + (Cp[1] - A[1]) * u, zz = A[2] + (Bp[2] - A[2]) * v + (Cp[2] - A[2]) * u;
        P.push(u * v * (1 - u - v) * L * .45, y, zz);
      }
      let q = 0; const rows = []; for (let a = 0; a <= N; a++) { rows.push(q); q += N - a + 1; }
      for (let a = 0; a < N; a++) for (let b = 0; b < N - a; b++) { const p0 = rows[a] + b, p1 = rows[a + 1] + b; I.push(p0, p1, p0 + 1); if (b < N - a - 1) I.push(p0 + 1, p1, p1 + 1); }
      geo.setAttribute('position', new THREE.Float32BufferAttribute(P, 3)); geo.setIndex(I); geo.computeVertexNormals(); seam(geo, v => (P[v * 3 + 2] - za) / (zf - za));
      const s = new THREE.Mesh(geo, sailMat); sg.add(s);
      const yd = new THREE.Mesh(new THREE.CylinderGeometry(L * .004, L * .006, Math.hypot(yt - yl, za - zf) * 1.05, 5), WOOD_MAT);
      yd.position.set(0, (yl + yt) / 2, (zf + za) / 2); yd.rotation.x = Math.atan2(za - zf, yt - yl); sg.add(yd);
      ud.sails.push({ g: sg, type: 'fa' }); ud.levels.push({ mesh: s, li: 0, n: 1 });
    }
    // Stagsegel / Klüver vom Fockmast zum Bugspriet
    if (mi === 0 && c.rig !== 'lateen') {
      const n2 = c.rig === 'gaff' ? 2 : 2;
      for (let k = 0; k < n2; k++) {
        const ty = y0 + H * (k ? .45 : .62), tip = bsEnd.clone().lerp(new THREE.Vector3(0, bowY + .8, bowZ), k * .45);
        const jg = new THREE.BufferGeometry();
        jg.setAttribute('position', new THREE.Float32BufferAttribute([0, ty, z, tip.x, tip.y, tip.z, 0, lerp(bowY + 1.5, ty, .12), lerp(z, tip.z, .55)], 3)); jg.computeVertexNormals(); seam(jg, () => .5);
        const js = new THREE.Mesh(jg, sailMat); grp.add(js); ud.masts[0].jibs.push(js); ud.levels.push({ mesh: js, li: 1, n: 3, jib: true });
      }
      rope.push(top.x, top.y, top.z, bsEnd.x, bsEnd.y, bsEnd.z);
    }
  });
  // Stage zwischen den Masten
  for (let i = 0; i + 1 < mastDef.length; i++) { const za = (mastDef[i] - .5) * L, zb2 = (mastDef[i + 1] - .5) * L; rope.push(0, sh.deck(mastDef[i]) + L * mastH[i] * .9, za, 0, sh.deck(mastDef[i + 1]) + L * mastH[i + 1] * .55, zb2); }
  const rg = new THREE.BufferGeometry(); rg.setAttribute('position', new THREE.Float32BufferAttribute(rope, 3));
  grp.add(new THREE.LineSegments(rg, ROPE_MAT));
  // Flagge am Großmast
  const fw = Math.max(3.2, L * .12), fh = fw * .65;
  const fg = new THREE.PlaneGeometry(fw, fh, 8, 3); fg.translate(fw / 2, 0, 0);
  const fm = new THREE.Mesh(fg, new THREE.MeshLambertMaterial({ map: flagTexture(flag), side: THREE.DoubleSide }));
  const ft = mainTop || new THREE.Vector3(0, L, 0);
  fm.position.set(0, ft.y - fh * .5, ft.z); fm.rotation.y = -Math.PI / 2;
  grp.add(fm); ud.flag = fm; ud.flagBase = Float32Array.from(fg.attributes.position.array);
  grp.userData = ud;
  grp.traverse(o => { if (o.isMesh && o.material !== WIN_MAT && o.material !== LAMP_MAT) { o.castShadow = true; o.receiveShadow = true; } });
  return grp;
}
function setShipFlag(model, flag) { model.userData.flag.material.map = flagTexture(flag); model.userData.flag.material.needsUpdate = true; }
// Segel trimmen, Flagge flattern lassen; relWind = Windrichtung relativ zum Schiff (rad), sailMode 0..1
function animateShip(model, t, relWind, sailMode) {
  const ud = model.userData;
  const a = clamp(angDiff(0, relWind), -Math.PI, Math.PI);
  for (const s of ud.sails) {
    if (s.type === 'square') s.g.rotation.y = clamp(Math.sign(a) * (Math.PI - Math.abs(a)) * .4, -.65, .65);
    else s.g.rotation.y = clamp(a * .45, -1.3, 1.3);
  }
  if (sailMode !== undefined) for (const l of ud.levels) {
    let vis = 1;
    if (sailMode < .3) vis = 0; else if (sailMode < .8) vis = (l.n === 3 && l.li === 1) || (l.n === 2 && l.li === 1) || l.jib ? 1 : 0;
    l.mesh.visible = vis > 0;
  }
  const p = ud.flag.geometry.attributes.position, b = ud.flagBase;
  for (let i = 0; i < p.count; i++) { const x = b[i * 3]; p.setZ(i, Math.sin(x * 1.3 - t * 7 + model.id) * x * .09); }
  p.needsUpdate = true;
  ud.flag.rotation.y = a + Math.PI / 2;
}

// ---------- Partikel ----------
class Particles {
  constructor(scene, max, additive) {
    this.max = max; this.n = 0;
    const g = new THREE.BufferGeometry();
    this.pos = new Float32Array(max * 3); this.col = new Float32Array(max * 4); this.size = new Float32Array(max);
    this.vel = new Float32Array(max * 3); this.life = new Float32Array(max); this.maxLife = new Float32Array(max); this.grow = new Float32Array(max); this.a0 = new Float32Array(max);
    g.setAttribute('position', new THREE.BufferAttribute(this.pos, 3)); g.setAttribute('color', new THREE.BufferAttribute(this.col, 4)); g.setAttribute('size', new THREE.BufferAttribute(this.size, 1));
    this.mat = new THREE.ShaderMaterial({
      uniforms: { uLight: { value: 1 } },
      vertexShader: `attribute float size;attribute vec4 color;varying vec4 vC;void main(){vC=color;vec4 mv=modelViewMatrix*vec4(position,1.);gl_PointSize=size*600./max(-mv.z,1.);gl_Position=projectionMatrix*mv;}`,
      fragmentShader: `uniform float uLight;varying vec4 vC;void main(){vec2 d=gl_PointCoord-.5;float r=length(d)*2.;if(r>1.)discard;float a=(1.-r*r)*vC.a;gl_FragColor=vec4(vC.rgb*uLight,a);}`,
      transparent: true, depthWrite: false, blending: additive ? THREE.AdditiveBlending : THREE.NormalBlending
    });
    this.pts = new THREE.Points(g, this.mat); this.pts.frustumCulled = false; scene.add(this.pts);
  }
  emit(x, y, z, vx, vy, vz, size, grow, life, r, g, b, a) {
    let i = this.n < this.max ? this.n++ : Math.floor(Math.random() * this.max);
    this.pos.set([x, y, z], i * 3); this.vel.set([vx, vy, vz], i * 3); this.col.set([r, g, b, a], i * 4);
    this.size[i] = size; this.grow[i] = grow; this.life[i] = life; this.maxLife[i] = life; this.a0[i] = a;
  }
  update(dt, wind) {
    for (let i = 0; i < this.n; i++) {
      this.life[i] -= dt;
      if (this.life[i] <= 0) { const j = --this.n; if (i !== j) { this.pos.copyWithin(i * 3, j * 3, j * 3 + 3); this.vel.copyWithin(i * 3, j * 3, j * 3 + 3); this.col.copyWithin(i * 4, j * 4, j * 4 + 4); this.size[i] = this.size[j]; this.grow[i] = this.grow[j]; this.life[i] = this.life[j]; this.maxLife[i] = this.maxLife[j]; this.a0[i] = this.a0[j]; } i--; continue; }
      const k = i * 3, dmp = Math.pow(.5, dt);
      this.vel[k] = this.vel[k] * dmp + (wind ? wind.x * dt * .6 : 0); this.vel[k + 1] -= this.grow[i] < 0 ? 9.8 * dt : 0; this.vel[k + 2] = this.vel[k + 2] * dmp + (wind ? wind.z * dt * .6 : 0);
      this.pos[k] += this.vel[k] * dt; this.pos[k + 1] += this.vel[k + 1] * dt; this.pos[k + 2] += this.vel[k + 2] * dt;
      this.size[i] += Math.abs(this.grow[i]) * dt; this.col[i * 4 + 3] = this.a0[i] * Math.min(1, this.life[i] / this.maxLife[i] * 1.5);
    }
    const g = this.pts.geometry; g.setDrawRange(0, this.n);
    g.attributes.position.needsUpdate = g.attributes.color.needsUpdate = g.attributes.size.needsUpdate = true;
  }
  clear() { this.n = 0; }
}

// ---------- Ton (synthetisch) ----------
const AUDIO = {
  ctx: null, master: null, on: true,
  init() {
    if (this.ctx) return; try { this.ctx = new (window.AudioContext || window.webkitAudioContext)(); } catch (e) { return; }
    this.master = this.ctx.createGain(); this.master.gain.value = .5; this.master.connect(this.ctx.destination);
    const len = this.ctx.sampleRate * 2, buf = this.ctx.createBuffer(1, len, this.ctx.sampleRate), d = buf.getChannelData(0);
    for (let i = 0; i < len; i++) d[i] = Math.random() * 2 - 1; this.noise = buf;
    const src = this.ctx.createBufferSource(); src.buffer = buf; src.loop = true;
    const f = this.ctx.createBiquadFilter(); f.type = 'lowpass'; f.frequency.value = 420;
    this.sea = this.ctx.createGain(); this.sea.gain.value = .06; src.connect(f); f.connect(this.sea); this.sea.connect(this.master); src.start();
    const lfo = this.ctx.createOscillator(), lg = this.ctx.createGain(); lfo.frequency.value = .12; lg.gain.value = .03; lfo.connect(lg); lg.connect(this.sea.gain); lfo.start();
  },
  boom(vol, delay) {
    if (!this.ctx || !this.on || vol < .01) return; const t = this.ctx.currentTime + (delay || 0);
    const s = this.ctx.createBufferSource(); s.buffer = this.noise; s.playbackRate.value = .5 + Math.random() * .3;
    const f = this.ctx.createBiquadFilter(); f.type = 'lowpass'; f.frequency.setValueAtTime(900, t); f.frequency.exponentialRampToValueAtTime(90, t + .9);
    const g = this.ctx.createGain(); g.gain.setValueAtTime(0, t); g.gain.linearRampToValueAtTime(vol, t + .01); g.gain.exponentialRampToValueAtTime(.001, t + 1.4);
    s.connect(f); f.connect(g); g.connect(this.master); s.start(t, Math.random()); s.stop(t + 1.5);
  },
  hit(vol) {
    if (!this.ctx || !this.on) return; const t = this.ctx.currentTime;
    const s = this.ctx.createBufferSource(); s.buffer = this.noise; const f = this.ctx.createBiquadFilter(); f.type = 'bandpass'; f.frequency.value = 1400; f.Q.value = .8;
    const g = this.ctx.createGain(); g.gain.setValueAtTime(vol, t); g.gain.exponentialRampToValueAtTime(.001, t + .25); s.connect(f); f.connect(g); g.connect(this.master); s.start(t, Math.random()); s.stop(t + .3);
  },
  toggle() { this.on = !this.on; if (this.master) this.master.gain.value = this.on ? .5 : 0; return this.on; }
};
