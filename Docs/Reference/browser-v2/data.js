// ================= ANTILLIA – Spieldaten =================
'use strict';
const DEG = 40;               // Welt-Einheiten pro Längen-/Breitengrad
const LON0 = -78.5, LAT0 = 19;
const W_MINX = (-98.5 - LON0) * DEG, W_MAXX = (-58 - LON0) * DEG;
const W_MINZ = (LAT0 - 31.6) * DEG, W_MAXZ = (LAT0 - 7.2) * DEG;
function geo(lon, lat) { return [(lon - LON0) * DEG, (LAT0 - lat) * DEG]; }

const NATIONS = {
  ENG: { name: 'England', adj: 'englisch', color: '#c8102e' },
  ESP: { name: 'Spanien', adj: 'spanisch', color: '#f1bf00' },
  FRA: { name: 'Frankreich', adj: 'französisch', color: '#e9e4d4' },
  NED: { name: 'Niederlande', adj: 'niederländisch', color: '#f07c00' },
  PIR: { name: 'Bruderschaft der Küste', adj: 'piratisch', color: '#222' },
  DAN: { name: 'Dänemark', adj: 'dänisch', color: '#c60c30' }
};
const NATION_IDS = ['ENG', 'ESP', 'FRA', 'NED'];
const WARS = [['ENG', 'ESP'], ['ENG', 'FRA'], ['ESP', 'NED'], ['FRA', 'NED']];
function atWar(a, b) { return WARS.some(w => (w[0] === a && w[1] === b) || (w[0] === b && w[1] === a)); }

// Waren (Grundpreis je Last)
const GOODS = [
  { id: 'sugar', name: 'Zucker', base: 22 },
  { id: 'rum', name: 'Rum', base: 48 },
  { id: 'tobacco', name: 'Tabak', base: 60 },
  { id: 'coffee', name: 'Kaffee', base: 72 },
  { id: 'cocoa', name: 'Kakao', base: 85 },
  { id: 'cotton', name: 'Baumwolle', base: 38 },
  { id: 'cloth', name: 'Tuch', base: 95 },
  { id: 'iron', name: 'Eisenwaren', base: 70 },
  { id: 'wine', name: 'Wein', base: 115 },
  { id: 'silver', name: 'Silber', base: 320 }
];

// Hölzer – historische Schiffbauhölzer des 17./18. Jahrhunderts
const WOODS = {
  pine:   { name: 'Kiefer', hp: .85, armor: .85, speed: 1.04, turn: 1.02, cost: .7, crew: 1.1, note: 'Leicht und billig, aber wenig widerstandsfähig.' },
  fir:    { name: 'Tanne', hp: .8, armor: .8, speed: 1.06, turn: 1.03, cost: .75, crew: 1.1, note: 'Sehr leichtes Nadelholz. Für schnelle Notbauten.' },
  cedar:  { name: 'Bermuda-Zeder', hp: .95, armor: .9, speed: 1.05, turn: 1.05, cost: 1.0, crew: 1.0, note: 'Leicht und fäulnisfest – das Holz der Bermuda-Schaluppen.' },
  larch:  { name: 'Lärche', hp: .95, armor: .95, speed: 1.02, turn: 1.0, cost: .9, crew: 1.0, note: 'Harziges Nadelholz, ordentlicher Kompromiss.' },
  mahog:  { name: 'Mahagoni', hp: 1.05, armor: 1.05, speed: 1.0, turn: 1.0, cost: 1.3, crew: .8, note: 'Karibisches Hartholz. Splittert kaum – weniger Verluste an Bord.' },
  oak:    { name: 'Europ. Eiche', hp: 1.1, armor: 1.1, speed: .98, turn: .98, cost: 1.4, crew: 1.0, note: 'Standard der großen Flotten. Zäh und schwer.' },
  woak:   { name: 'Weißeiche', hp: 1.05, armor: 1.1, speed: .99, turn: .99, cost: 1.2, crew: 1.0, note: 'Amerikanische Eiche, etwas leichter als europäische.' },
  teak:   { name: 'Teak', hp: 1.15, armor: 1.1, speed: .99, turn: 1.0, cost: 1.8, crew: .9, note: 'Indisches Holz, ölig und extrem langlebig.' },
  sabicu: { name: 'Sabicú', hp: 1.2, armor: 1.15, speed: .96, turn: .98, cost: 1.7, crew: .95, note: 'Kubanisches Hartholz der Werft von Havanna.' },
  live:   { name: 'Lebenseiche', hp: 1.25, armor: 1.25, speed: .94, turn: .96, cost: 2.0, crew: .9, note: 'Extrem dichtes Holz aus Florida – Kugeln prallen ab.' }
};

// Schiffsklassen (an historische Typen angelehnt)
// rig: 'gaff' (Gaffel), 'square' (Rahsegel), 'brigantine', 'lateen', 'galleon'
const SHIPS = [
  { id: 'cutter', name: 'Kutter', L: 20, B: 6.5, D: 2.6, F: 2.2, guns: 10, cal: 4, crew: 60, cargo: 40, hp: 600, armor: 55, spd: 11.5, turn: 10, rig: 'gaff', masts: 1, decks: 1, price: 3200, castle: 0 },
  { id: 'sloop', name: 'Bermuda-Schaluppe', L: 23, B: 7, D: 2.8, F: 2.4, guns: 12, cal: 6, crew: 75, cargo: 60, hp: 750, armor: 60, spd: 12, turn: 9, rig: 'gaff', masts: 1, decks: 1, price: 4200, castle: 0 },
  { id: 'schooner', name: 'Schoner', L: 27, B: 7.5, D: 3, F: 2.6, guns: 12, cal: 6, crew: 80, cargo: 90, hp: 850, armor: 62, spd: 12.5, turn: 8.5, rig: 'gaff', masts: 2, decks: 1, price: 5600, castle: 0 },
  { id: 'brigantine', name: 'Brigantine', L: 29, B: 8, D: 3.2, F: 2.8, guns: 14, cal: 6, crew: 100, cargo: 120, hp: 1000, armor: 66, spd: 11, turn: 8, rig: 'brigantine', masts: 2, decks: 1, price: 7200, castle: .3 },
  { id: 'brig', name: 'Brigg', L: 31, B: 9, D: 3.5, F: 3, guns: 18, cal: 9, crew: 120, cargo: 140, hp: 1300, armor: 75, spd: 10.5, turn: 7.5, rig: 'square', masts: 2, decks: 1, price: 9800, castle: .3 },
  { id: 'fluyt', name: 'Fleute', L: 34, B: 8.5, D: 3.8, F: 3.4, guns: 10, cal: 6, crew: 60, cargo: 380, hp: 1400, armor: 70, spd: 8, turn: 6, rig: 'square', masts: 3, decks: 1, price: 9200, castle: .8 },
  { id: 'xebec', name: 'Schebecke', L: 36, B: 8.5, D: 3.3, F: 3, guns: 24, cal: 9, crew: 200, cargo: 110, hp: 1500, armor: 72, spd: 12, turn: 8, rig: 'lateen', masts: 3, decks: 1, price: 15500, castle: .2 },
  { id: 'corvette', name: 'Korvette (6. Rang)', L: 37, B: 10, D: 4, F: 3.4, guns: 22, cal: 9, crew: 160, cargo: 160, hp: 1900, armor: 90, spd: 11, turn: 7, rig: 'square', masts: 3, decks: 1, price: 16500, castle: .4 },
  { id: 'indiaman', name: 'Ostindienfahrer', L: 45, B: 12, D: 5, F: 4.5, guns: 30, cal: 12, crew: 140, cargo: 700, hp: 2800, armor: 110, spd: 8.5, turn: 5, rig: 'square', masts: 3, decks: 2, price: 31000, castle: .9 },
  { id: 'frigate', name: 'Fregatte (5. Rang)', L: 43, B: 11.5, D: 4.6, F: 4, guns: 32, cal: 12, crew: 220, cargo: 220, hp: 3000, armor: 110, spd: 11, turn: 6.5, rig: 'square', masts: 3, decks: 1, price: 33000, castle: .5 },
  { id: 'galleon', name: 'Galeone', L: 46, B: 12.5, D: 5, F: 5, guns: 40, cal: 12, crew: 300, cargo: 600, hp: 3800, armor: 150, spd: 7.5, turn: 4.5, rig: 'galleon', masts: 4, decks: 2, price: 41000, castle: 2.2 },
  { id: 'fourth', name: 'Schwere Fregatte (4. Rang)', L: 47, B: 13, D: 5.2, F: 5, guns: 50, cal: 18, crew: 350, cargo: 260, hp: 4500, armor: 140, spd: 10, turn: 5.5, rig: 'square', masts: 3, decks: 2, price: 56000, castle: .7 },
  { id: 'third', name: 'Linienschiff 3. Rang (74)', L: 54, B: 14.5, D: 6, F: 5.8, guns: 74, cal: 24, crew: 600, cargo: 300, hp: 7000, armor: 170, spd: 9, turn: 4.5, rig: 'square', masts: 3, decks: 2, price: 112000, castle: .9 },
  { id: 'first', name: 'Linienschiff 1. Rang', L: 62, B: 16, D: 6.8, F: 7.6, guns: 100, cal: 32, crew: 850, cargo: 400, hp: 9500, armor: 190, spd: 8, turn: 3.8, rig: 'square', masts: 3, decks: 3, price: 195000, castle: 1.1 }
];
const SHIP_BY_ID = Object.fromEntries(SHIPS.map((s, i) => [s.id, i]));

// Häfen: lon, lat, Nation, Erzeugnisse (billig), Bedarf (teuer), Werft-Hölzer, Werftgröße (max. Klassenindex)
const PORTS = [
  // England
  { id: 'portroyal', name: 'Port Royal', lon: -76.84, lat: 17.94, nat: 'ENG', prod: ['sugar', 'rum'], dem: ['cloth', 'wine', 'iron'], woods: ['mahog', 'cedar', 'oak', 'pine'], yard: 13 },
  { id: 'montego', name: 'Montego Bay', lon: -77.92, lat: 18.47, nat: 'ENG', prod: ['sugar', 'coffee'], dem: ['iron'], woods: ['cedar'], yard: 3 },
  { id: 'bridgetown', name: 'Bridgetown', lon: -59.62, lat: 13.1, nat: 'ENG', prod: ['sugar', 'rum', 'cotton'], dem: ['iron', 'cloth'], woods: ['oak', 'pine', 'fir', 'cedar'], yard: 9 },
  { id: 'stjohns', name: "St. John's", lon: -61.85, lat: 17.12, nat: 'ENG', prod: ['sugar'], dem: ['wine', 'tobacco'], woods: ['cedar', 'pine'], yard: 7 },
  { id: 'charlestown', name: 'Charlestown', lon: -62.62, lat: 17.14, nat: 'ENG', prod: ['sugar', 'cotton'], dem: ['cloth'], woods: ['cedar'], yard: 3 },
  { id: 'basseterreK', name: 'Basseterre', lon: -62.72, lat: 17.3, nat: 'ENG', prod: ['sugar', 'tobacco'], dem: ['iron', 'wine'], woods: ['cedar', 'pine'], yard: 4 },
  { id: 'plymouth', name: 'Plymouth', lon: -62.22, lat: 16.7, nat: 'ENG', prod: ['cotton', 'sugar'], dem: ['cloth'], woods: ['cedar'], yard: 2 },
  { id: 'roadtown', name: 'Road Town', lon: -64.62, lat: 18.42, nat: 'ENG', prod: ['cotton'], dem: ['rum', 'iron'], woods: ['cedar'], yard: 3 },
  { id: 'belize', name: 'Belize', lon: -88.19, lat: 17.5, nat: 'ENG', prod: ['cocoa'], dem: ['rum', 'iron', 'cloth'], woods: ['mahog', 'cedar'], yard: 7 },
  // Spanien
  { id: 'havana', name: 'Havanna', lon: -82.36, lat: 23.14, nat: 'ESP', prod: ['tobacco', 'sugar'], dem: ['cloth', 'iron'], woods: ['sabicu', 'mahog', 'cedar', 'live', 'pine'], yard: 13 },
  { id: 'matanzas', name: 'Matanzas', lon: -81.58, lat: 23.05, nat: 'ESP', prod: ['sugar', 'tobacco'], dem: ['wine'], woods: ['cedar'], yard: 4 },
  { id: 'trinidadcuba', name: 'Trinidad de Cuba', lon: -79.98, lat: 21.78, nat: 'ESP', prod: ['sugar', 'tobacco'], dem: ['cloth', 'iron'], woods: ['mahog', 'cedar'], yard: 5 },
  { id: 'santiago', name: 'Santiago de Cuba', lon: -75.83, lat: 20.0, nat: 'ESP', prod: ['tobacco', 'coffee'], dem: ['wine', 'iron'], woods: ['mahog', 'cedar'], yard: 7 },
  { id: 'baracoa', name: 'Baracoa', lon: -74.5, lat: 20.35, nat: 'ESP', prod: ['cocoa'], dem: ['cloth'], woods: ['cedar'], yard: 2 },
  { id: 'santodomingo', name: 'Santo Domingo', lon: -69.9, lat: 18.47, nat: 'ESP', prod: ['cocoa', 'sugar'], dem: ['cloth', 'wine'], woods: ['mahog', 'pine'], yard: 7 },
  { id: 'puertoplata', name: 'Puerto Plata', lon: -70.69, lat: 19.8, nat: 'ESP', prod: ['tobacco'], dem: ['iron'], woods: ['mahog'], yard: 3 },
  { id: 'sanjuan', name: 'San Juan', lon: -66.1, lat: 18.47, nat: 'ESP', prod: ['coffee', 'sugar'], dem: ['iron', 'cloth'], woods: ['mahog', 'cedar'], yard: 9 },
  { id: 'cartagena', name: 'Cartagena', lon: -75.55, lat: 10.4, nat: 'ESP', prod: ['silver', 'cocoa'], dem: ['wine', 'cloth', 'iron'], woods: ['mahog', 'cedar', 'pine'], yard: 13 },
  { id: 'santamarta', name: 'Santa Marta', lon: -74.2, lat: 11.24, nat: 'ESP', prod: ['cocoa', 'tobacco'], dem: ['wine'], woods: ['mahog'], yard: 4 },
  { id: 'riohacha', name: 'Riohacha', lon: -72.9, lat: 11.55, nat: 'ESP', prod: ['silver'], dem: ['rum', 'cloth'], woods: ['cedar'], yard: 2 },
  { id: 'maracaibo', name: 'Maracaibo', lon: -71.6, lat: 10.98, nat: 'ESP', prod: ['cocoa', 'tobacco'], dem: ['iron', 'wine'], woods: ['mahog', 'cedar'], yard: 7 },
  { id: 'puertocabello', name: 'Puerto Cabello', lon: -68.01, lat: 10.47, nat: 'ESP', prod: ['cocoa'], dem: ['cloth'], woods: ['cedar'], yard: 4 },
  { id: 'laguaira', name: 'La Guaira', lon: -66.93, lat: 10.6, nat: 'ESP', prod: ['cocoa', 'tobacco'], dem: ['cloth', 'rum'], woods: ['cedar'], yard: 4 },
  { id: 'cumana', name: 'Cumaná', lon: -64.17, lat: 10.47, nat: 'ESP', prod: ['cocoa', 'tobacco'], dem: ['iron'], woods: ['cedar'], yard: 3 },
  { id: 'pampatar', name: 'Pampatar', lon: -63.79, lat: 11.0, nat: 'ESP', prod: ['silver'], dem: ['wine', 'rum'], woods: ['cedar'], yard: 3 },
  { id: 'portofspain', name: 'Puerto de España', lon: -61.52, lat: 10.66, nat: 'ESP', prod: ['cocoa', 'tobacco'], dem: ['cloth', 'iron'], woods: ['mahog', 'cedar'], yard: 4 },
  { id: 'portobelo', name: 'Portobelo', lon: -79.67, lat: 9.55, nat: 'ESP', prod: ['silver'], dem: ['wine', 'cloth', 'rum'], woods: ['mahog'], yard: 4 },
  { id: 'trujillo', name: 'Trujillo', lon: -85.95, lat: 15.92, nat: 'ESP', prod: ['cocoa', 'silver'], dem: ['cloth', 'wine'], woods: ['mahog', 'cedar'], yard: 4 },
  { id: 'campeche', name: 'Campeche', lon: -90.53, lat: 19.85, nat: 'ESP', prod: ['cocoa', 'cotton'], dem: ['iron', 'wine'], woods: ['mahog', 'cedar'], yard: 7 },
  { id: 'veracruz', name: 'Veracruz', lon: -96.13, lat: 19.2, nat: 'ESP', prod: ['silver', 'cocoa'], dem: ['wine', 'iron', 'cloth'], woods: ['mahog', 'cedar'], yard: 9 },
  { id: 'tampico', name: 'Tampico', lon: -97.86, lat: 22.25, nat: 'ESP', prod: ['silver', 'cotton'], dem: ['cloth'], woods: ['cedar'], yard: 3 },
  { id: 'pensacola', name: 'Pensacola', lon: -87.2, lat: 30.38, nat: 'ESP', prod: ['cotton'], dem: ['rum', 'wine', 'iron'], woods: ['live', 'pine'], yard: 5 },
  { id: 'staugustine', name: 'San Agustín', lon: -81.29, lat: 29.9, nat: 'ESP', prod: ['cotton'], dem: ['wine', 'cloth', 'rum'], woods: ['live', 'pine', 'woak'], yard: 7 },
  // Frankreich
  { id: 'fortroyal', name: 'Fort-Royal', lon: -61.07, lat: 14.6, nat: 'FRA', prod: ['sugar', 'coffee'], dem: ['iron', 'cloth'], woods: ['oak', 'mahog', 'cedar', 'pine'], yard: 13 },
  { id: 'basseterre', name: 'Basse-Terre', lon: -61.73, lat: 16.0, nat: 'FRA', prod: ['coffee', 'cotton'], dem: ['wine'], woods: ['cedar', 'pine'], yard: 7 },
  { id: 'capfrancais', name: 'Cap-Français', lon: -72.2, lat: 19.76, nat: 'FRA', prod: ['sugar', 'coffee', 'cotton'], dem: ['wine', 'cloth', 'iron'], woods: ['mahog', 'oak', 'pine'], yard: 11 },
  { id: 'petitgoave', name: 'Petit-Goâve', lon: -72.86, lat: 18.43, nat: 'FRA', prod: ['sugar', 'cotton'], dem: ['iron', 'wine'], woods: ['mahog', 'pine'], yard: 7 },
  { id: 'leogane', name: 'Léogâne', lon: -72.63, lat: 18.51, nat: 'FRA', prod: ['sugar', 'cocoa'], dem: ['cloth'], woods: ['mahog'], yard: 3 },
  { id: 'castries', name: 'Le Carénage', lon: -60.99, lat: 14.01, nat: 'FRA', prod: ['cocoa', 'coffee'], dem: ['iron'], woods: ['mahog', 'cedar'], yard: 4 },
  { id: 'grenada', name: 'Fort-Royal de Grenade', lon: -61.75, lat: 12.05, nat: 'FRA', prod: ['cocoa', 'sugar'], dem: ['wine', 'cloth'], woods: ['mahog', 'cedar'], yard: 5 },
  { id: 'mobile', name: 'Mobile', lon: -88.06, lat: 30.45, nat: 'FRA', prod: ['cotton'], dem: ['wine', 'iron', 'cloth'], woods: ['live', 'pine', 'woak'], yard: 5 },
  // Niederlande
  { id: 'willemstad', name: 'Willemstad', lon: -68.93, lat: 12.1, nat: 'NED', prod: ['cloth', 'iron'], dem: ['cocoa', 'tobacco', 'sugar'], woods: ['teak', 'oak', 'larch', 'fir', 'pine'], yard: 13 },
  { id: 'oranjestad', name: 'Oranjestad', lon: -62.98, lat: 17.48, nat: 'NED', prod: ['wine', 'cloth', 'iron'], dem: ['sugar', 'cotton'], woods: ['larch', 'fir', 'woak'], yard: 7 },
  { id: 'kralendijk', name: 'Kralendijk', lon: -68.27, lat: 12.15, nat: 'NED', prod: ['cloth'], dem: ['rum'], woods: ['larch'], yard: 3 },
  { id: 'aruba', name: 'Aruba', lon: -70.03, lat: 12.52, nat: 'NED', prod: ['iron'], dem: ['sugar', 'rum'], woods: ['fir'], yard: 2 },
  { id: 'philipsburg', name: 'Philipsburg', lon: -63.05, lat: 18.02, nat: 'NED', prod: ['cloth', 'wine'], dem: ['sugar'], woods: ['larch', 'fir'], yard: 4 },
  // Dänemark (neutraler Freihafen)
  { id: 'stthomas', name: 'Charlotte Amalie', lon: -64.93, lat: 18.34, nat: 'DAN', prod: ['cloth', 'iron', 'wine'], dem: ['sugar', 'tobacco', 'silver'], woods: ['oak', 'fir', 'larch'], yard: 7, free: true },
  // Piraten
  { id: 'tortuga', name: 'Tortuga', lon: -72.78, lat: 20.06, nat: 'PIR', prod: ['rum'], dem: ['iron', 'wine', 'cloth'], woods: ['pine', 'cedar', 'mahog'], yard: 7, haven: true },
  { id: 'nassau', name: 'Nassau', lon: -77.35, lat: 25.06, nat: 'PIR', prod: ['rum', 'cotton'], dem: ['iron', 'cloth', 'wine'], woods: ['pine', 'cedar', 'woak'], yard: 7, haven: true },
  { id: 'roatan', name: 'Roatán', lon: -86.53, lat: 16.33, nat: 'PIR', prod: ['rum', 'cocoa'], dem: ['iron', 'cloth'], woods: ['mahog', 'cedar'], yard: 4, haven: true }
];
const isOpenPort = p => !!(p.haven || p.free);

// ---------- Landmassen (vereinfachte Küstenlinien, lon/lat) ----------
const LAND = [
  // Nordamerika, Golfküste, Mexiko, Mittel- und Südamerika als ein Festland
  [[-81.0, 32.5], [-81.2, 31.4], [-81.45, 30.7], [-81.3, 29.9], [-80.95, 29.1], [-80.6, 28.4], [-80.45, 27.6], [-80.05, 26.7], [-80.1, 25.8], [-80.4, 25.2], [-80.9, 25.1], [-81.2, 25.4], [-81.8, 26.0], [-82.1, 26.7], [-82.65, 27.5], [-82.8, 28.2], [-82.7, 29.0], [-83.4, 29.6], [-84.2, 30.05], [-85.0, 29.65], [-85.4, 29.7], [-86.2, 30.35], [-87.2, 30.3], [-87.9, 30.2], [-88.0, 30.65], [-88.15, 30.3], [-88.6, 30.35], [-89.4, 30.25], [-89.7, 30.0], [-89.3, 29.6], [-89.0, 29.15], [-89.4, 28.95], [-90.2, 29.1], [-91.2, 29.25], [-92.3, 29.55], [-93.8, 29.7], [-94.8, 29.3], [-95.6, 28.75], [-96.6, 28.3], [-97.2, 27.6], [-97.4, 26.9], [-97.2, 25.9], [-97.5, 25.0], [-97.7, 24.0], [-97.75, 22.5], [-97.4, 21.5], [-97.2, 20.6], [-96.5, 19.8], [-96.1, 19.1], [-95.2, 18.7], [-94.5, 18.15], [-93.5, 18.4], [-92.5, 18.65], [-91.8, 18.6], [-91.3, 18.45], [-90.95, 18.75], [-90.75, 19.3], [-90.5, 19.9], [-90.4, 20.5], [-90.35, 21.0], [-89.8, 21.3], [-88.8, 21.45], [-88.0, 21.6], [-87.1, 21.55], [-86.8, 21.2], [-86.9, 20.8], [-87.3, 20.3], [-87.5, 19.8], [-87.7, 19.2], [-87.85, 18.6], [-88.1, 18.5], [-88.2, 18.0], [-88.25, 17.4], [-88.3, 16.8], [-88.6, 16.3], [-88.3, 15.75], [-87.7, 15.9], [-86.9, 15.75], [-86.0, 15.95], [-85.2, 15.95], [-84.5, 15.8], [-83.6, 15.3], [-83.2, 15.0], [-83.4, 14.2], [-83.5, 13.0], [-83.65, 11.8], [-83.75, 11.0], [-83.4, 10.6], [-83.0, 10.0], [-82.5, 9.55], [-82.2, 9.2], [-81.6, 8.95], [-81.0, 8.85], [-80.4, 9.1], [-79.9, 9.35], [-79.5, 9.6], [-78.9, 9.45], [-78.3, 9.3], [-77.6, 8.7], [-77.3, 8.4], [-76.9, 8.1], [-76.75, 8.6], [-76.3, 9.0], [-75.9, 9.4], [-75.6, 9.6], [-75.55, 10.25], [-75.4, 10.6], [-74.9, 11.0], [-74.25, 11.25], [-73.6, 11.3], [-73.0, 11.4], [-72.4, 11.75], [-72.0, 12.2], [-71.65, 12.45], [-71.2, 12.2], [-71.1, 11.8], [-71.4, 11.5], [-71.55, 10.9], [-71.2, 11.0], [-70.5, 11.3], [-70.2, 11.6], [-70.25, 12.0], [-69.9, 12.2], [-69.75, 11.7], [-69.3, 11.5], [-68.8, 11.4], [-68.4, 11.1], [-68.2, 10.6], [-67.6, 10.55], [-66.9, 10.65], [-66.1, 10.6], [-65.5, 10.15], [-64.7, 10.2], [-64.2, 10.5], [-63.6, 10.65], [-62.6, 10.7], [-61.9, 10.7], [-62.3, 10.5], [-62.0, 10.0], [-61.6, 9.8], [-61.0, 9.3], [-60.5, 8.7], [-60.0, 8.5], [-59.3, 8.0], [-58.6, 7.4], [-57.5, 6.6], [-56, 4], [-100, 4], [-100, 32.5]],
  // Kuba
  [[-84.95, 21.85], [-84.4, 22.2], [-84.0, 22.65], [-83.3, 22.95], [-82.7, 23.05], [-82.35, 23.15], [-81.7, 23.12], [-81.2, 23.1], [-80.6, 23.05], [-80.0, 22.95], [-79.4, 22.6], [-78.8, 22.45], [-78.2, 22.3], [-77.6, 21.95], [-77.1, 21.6], [-76.5, 21.25], [-75.8, 21.15], [-75.6, 20.75], [-75.0, 20.7], [-74.5, 20.35], [-74.15, 20.25], [-74.3, 20.05], [-74.8, 19.95], [-75.2, 19.92], [-75.8, 19.98], [-76.5, 19.95], [-77.1, 19.9], [-77.7, 19.85], [-77.4, 20.15], [-77.12, 20.4], [-77.5, 20.7], [-78.0, 20.75], [-78.5, 21.4], [-78.8, 21.55], [-79.5, 21.65], [-80.0, 21.75], [-80.45, 22.0], [-81.0, 22.05], [-81.5, 22.15], [-81.85, 22.2], [-82.2, 22.55], [-82.6, 22.7], [-83.0, 22.45], [-83.5, 22.2], [-84.0, 21.95], [-84.5, 21.75]],
  // Hispaniola
  [[-73.45, 19.85], [-72.2, 19.8], [-71.6, 19.9], [-70.7, 19.8], [-69.95, 19.65], [-69.3, 19.35], [-69.6, 19.1], [-68.35, 18.6], [-68.7, 18.2], [-69.9, 18.42], [-70.5, 18.2], [-71.1, 18.05], [-71.4, 17.6], [-71.7, 18.0], [-72.8, 18.15], [-73.8, 18.05], [-74.45, 18.45], [-73.8, 18.62], [-73.0, 18.5], [-72.35, 18.62], [-72.6, 19.0], [-72.8, 19.45], [-73.4, 19.6]],
  // Jamaika
  [[-78.35, 18.45], [-77.9, 18.52], [-77.0, 18.45], [-76.35, 18.2], [-76.2, 17.95], [-76.8, 17.97], [-77.2, 17.75], [-77.7, 17.85], [-78.2, 18.2]],
  // Puerto Rico
  [[-67.25, 18.45], [-66.1, 18.5], [-65.6, 18.35], [-65.65, 18.0], [-66.5, 17.92], [-67.2, 17.95]],
  // Trinidad
  [[-61.65, 10.7], [-60.95, 10.85], [-61.0, 10.1], [-61.95, 10.05]]
];
// Kleine Inseln als Ellipsen: lon, lat, rx, ry (Grad), Drehung
const ISLES = [
  [-82.85, 21.7, .35, .2, 0], [-81.25, 19.32, .22, .06, .2], [-80.05, 19.7, .1, .03, .3], [-86.92, 20.42, .1, .2, -.4], [-86.5, 16.35, .25, .05, .1], [-81.7, 12.55, .04, .07, 0],
  [-77.95, 24.45, .22, .5, -.2], [-77.38, 25.04, .13, .05, 0], [-78.4, 26.62, .5, .09, .1], [-77.2, 26.4, .12, .45, -.3], [-76.25, 25.2, .07, .42, -.45], [-76.3, 23.8, .05, .35, -.6],
  [-75.5, 24.4, .06, .35, -.3], [-75.15, 23.3, .05, .4, -.5], [-73.35, 21.05, .3, .14, .2], [-73.9, 22.35, .2, .18, .4], [-72.95, 22.4, .2, .06, .2], [-71.8, 21.75, .35, .1, 0], [-74.5, 24.05, .04, .1, 0], [-79.25, 25.7, .03, .08, 0],
  [-72.78, 20.04, .19, .05, 0], [-73.05, 18.83, .3, .08, .3], [-73.55, 18.08, .06, .03, 0],
  [-64.93, 18.34, .1, .03, 0], [-64.75, 18.34, .05, .03, 0], [-64.62, 18.43, .08, .03, 0], [-64.4, 18.48, .06, .04, 0], [-64.75, 17.73, .18, .05, 0], [-65.42, 18.12, .18, .04, 0], [-67.9, 18.08, .04, .04, 0],
  [-63.05, 18.22, .1, .03, .5], [-63.05, 18.06, .08, .06, 0], [-62.83, 17.9, .05, .03, 0], [-63.23, 17.63, .02, .02, 0], [-62.98, 17.49, .04, .04, 0], [-62.75, 17.3, .12, .06, .65], [-62.6, 17.15, .05, .05, 0],
  [-61.8, 17.07, .1, .09, 0], [-61.8, 17.62, .08, .1, 0], [-62.2, 16.74, .04, .06, 0], [-61.68, 16.15, .12, .2, 0], [-61.4, 16.32, .15, .13, 0], [-61.27, 15.93, .08, .07, 0],
  [-61.35, 15.42, .1, .22, .1], [-61.02, 14.65, .14, .3, -.4], [-60.97, 13.9, .08, .2, .1], [-61.2, 13.25, .07, .13, 0], [-61.4, 12.7, .04, .15, .4], [-61.67, 12.12, .09, .13, 0],
  [-59.55, 13.17, .1, .15, .2], [-60.68, 11.23, .16, .06, .45], [-63.95, 11.0, .4, .12, 0], [-68.95, 12.18, .27, .07, -.55], [-70.0, 12.52, .13, .04, -.6], [-68.27, 12.17, .12, .1, -.6],
  [-80.4, 13.4, .05, .04, 0], [-84.0, 16.4, .08, .04, 0], [-83.75, 15.9, .1, .03, 0], [-80.0, 16.0, .05, .05, 0], [-82.0, 9.35, .12, .06, .2]
];

const FIRST_NAMES = ['Fortuna', 'Esperanza', 'Seeadler', 'Windsbraut', 'Aurora', 'Neptun', 'Triton', 'Sturmvogel', 'Morgenrot', 'Albatros', 'Delphin', 'Meerjungfrau', 'Silberpfeil', 'Graue Möwe', 'Rache', 'Glückauf', 'Pelikan', 'Hoffnung', 'Orkan', 'Nordstern'];
const NAT_SHIPNAMES = {
  ENG: ['HMS Swiftsure', 'HMS Bristol', 'HMS Gloucester', 'HMS Falmouth', 'HMS Ruby', 'HMS Kingfisher', 'HMS Weymouth', 'HMS Dover', 'HMS Pearl', 'HMS Tyger'],
  ESP: ['San Felipe', 'Nuestra Señora', 'San José', 'Santa Rosa', 'San Carlos', 'Princesa', 'Santa Teresa', 'San Juan', 'Fénix', 'Galga'],
  FRA: ['Le Téméraire', 'La Gloire', 'Le Fier', "L'Aigle", 'La Sirène', 'Le Dauphin', 'La Fée', 'Le Hardi', 'La Belle', 'Le Vengeur'],
  NED: ['Amsterdam', 'Zeelandia', 'Gouden Leeuw', 'Hollandia', 'De Ruyter', 'Walcheren', 'Oranje', 'Prins Willem', 'Delft', 'Haarlem'],
  PIR: ['Schwarze Rache', 'Blutiger Hund', 'Teufelsbraut', 'Seeschlange', 'Totenkopf', 'Höllenfeuer', 'Krake', 'Galgenvogel', 'Haifisch', 'Schwarzer Mond']
};
const NAT_PAINT = {
  ENG: { hull: '#2a2420', stripe: '#c79a3a', sail: '#efe6d2', bottom: '#b8733d' },
  ESP: { hull: '#5a2418', stripe: '#1a1410', sail: '#f2ead8', bottom: '#d9d2bf' },
  FRA: { hull: '#1f2633', stripe: '#a8402f', sail: '#f5f0e2', bottom: '#d9d2bf' },
  NED: { hull: '#3b2b1c', stripe: '#d6b13a', sail: '#ebe1c8', bottom: '#d9d2bf' },
  PIR: { hull: '#151515', stripe: '#5d1e1a', sail: '#7d776c', bottom: '#3a3128' },
  MER: { hull: '#5b4128', stripe: '#3a2a1a', sail: '#e6dcc4', bottom: '#d9d2bf' }
};
