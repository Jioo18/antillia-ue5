# Referenz: erste spielbare Version (Browser, Three.js)

Fabis Vorgabe (18.12.2026): Die UE5-Fassung soll sich spielen und bedienen wie diese Version,
nur mit neuer Grafik und den seither gebauten Neuerungen. Aufbau, Bildschirme, Abläufe und
Tastenbelegung hier nachsehen. Abweichung auf Fabis Wunsch: Rechtsklick setzt Kurs, Karte immer nach Norden.

- main.js   Titelbildschirm, Spielmodi (title/world/port/battle), Eingabe, HUD
- ui.js     Hafenbildschirm mit Reitern (Markt, Werft, Flotte & Design, Taverne, Gouverneur/Hafenamt/Bruderschaft), Inventar
- world.js  Weltkarte: Spielerflotte, KI-Flotten, Begegnungen, Ansehen
- battle.js Gefecht im Stil einer Flottenschlacht: Auswahl, Befehle, Karten, Detailpanel
- chart.js  Seekarte (M)
- data.js   Nationen, Häfen, Schiffsklassen, Hölzer, Waren
- gfx.js    Grafik (wird in UE5 ersetzt)
