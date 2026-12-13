# Antillia – War in the Caribbean (Unreal Engine 5)

Segeln, Handeln und Flottengefechte in der Karibik, anno 1715. Umsetzung des Browser-Prototyps in Unreal Engine 5.8 mit C++.

## Stand: Grundgerüst (Schritt 1)

- **Segelphysik** (`AAntilliaShip`): Wind, Segelstellung (gerefft, Gefechtssegel, volle Segel), Ruder,
  Kurs zum Wind (Polardiagramm für Rah- und Schratsegler), Krängung und Seegang. Werte kommen aus
  Schiffsklasse plus Spanten- und Plankenholz wie im Prototyp.
- **Wind** (`UAntilliaWindSubsystem`): Passat aus Ost bis Nordost, dreht langsam, mit Böen.
- **Tag und Nacht** (`AAntilliaTimeOfDay`): Sonne, Mond, Kalender ab 1. März 1715, Zeitraffer.
- **Spieldaten** als CSV in `Content/Data`: 50 Häfen, 14 Schiffsklassen, 10 Hölzer, 10 Waren, 6 Nationen.

## Einrichten auf deinem PC

1. **Unreal Engine 5.8** über den Epic Games Launcher installieren.
2. **Visual Studio 2022** (Community reicht) mit dem Workload „Spieleentwicklung mit C++“ installieren.
3. **Git und Git LFS** installieren, dann das Repo klonen: `git clone https://github.com/Jioo18/antillia-ue5.git`, danach `git lfs install`.
4. Rechtsklick auf `Antillia.uproject` und **„Generate Visual Studio project files“** wählen.
5. `Antillia.uproject` doppelklicken. Der Editor fragt, ob das Modul gebaut werden soll: **Ja**.
   Falls das scheitert: `Antillia.sln` in Visual Studio öffnen, Konfiguration **Development Editor**, **Build**.
   Bei Fehlern das **Output-Fenster kopieren und mir schicken**, dann korrigiere ich den Code.

## Erste Testkarte bauen (ca. 15 Minuten)

1. **Datei > Neues Level > Basic**.
2. Den vorhandenen Boden löschen.
3. **Water Body Ocean** in die Karte ziehen (Fenster „Platzieren“, nach „Water“ suchen). Höhe Z = 0.
4. Die Directional Light als **Sonne** behalten („Atmosphere Sun Light“ an, Index 0).
   Eine zweite Directional Light als **Mond** hinzufügen (Index 1, Intensität klein, Farbe hellblau).
5. **Volumetric Cloud** hinzufügen. Beim **Sky Light** „Real Time Capture“ anhaken.
6. **AntilliaTimeOfDay** in die Karte ziehen und Sonne, Mond und Sky Light zuweisen.
7. **DataTables importieren:** die fünf CSV-Dateien aus `Content/Data` in den Content Browser ziehen
   und jeweils die Struktur wählen: `DT_Ships` → *ShipClassRow*, `DT_Woods` → *WoodRow*,
   `DT_Ports` → *PortRow*, `DT_Goods` → *GoodRow*, `DT_Nations` → *NationRow*.
8. **Schiff:** Rechtsklick auf `AntilliaShip` > „Blueprint-Klasse erstellen“ (`BP_Schooner`).
   Darin `ShipTable` = DT_Ships, `WoodTable` = DT_Woods, `ShipClass` = `schooner`, `HullMesh` = dein Modell.
   Zeigt der Bug nicht nach vorne (+X), `MeshOffset` drehen. Blueprint in die Karte ziehen.
9. **Play** drücken.

**Steuerung:** A/D Ruder · W/S Segel · 1/2/3 Zeitraffer · rechte Maustaste halten: Kamera · Mausrad: Zoom.

## Nächste Schritte

1. Segel-Meshes, die je nach Segelstellung gesetzt oder eingeholt sind und im Wind arbeiten.
2. Karibik-Karte aus den Hafendaten (Landmass-Plugin), Häfen als Orte zum Anlegen.
3. Handel, Werft mit Hölzern, Flotte, Flaggen-Designer, Speichern.
4. Flottengefecht: Breitseiten, Schadensmodell (Rumpf, Masten, Segel, Crew, Moral, Lecks, Feuer), Niagara-Rauch.

Modelle und Lizenzen: siehe `Docs/Assets.md`.
