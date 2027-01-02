# OpenBF1942-Plus

<p align="center"><img src="docs/banner.svg" alt="OpenBF1942-Plus" width="100%"></p>

![Status: alpha](https://img.shields.io/badge/status-alpha-orange)
![License: AGPL-3.0](https://img.shields.io/badge/license-AGPL--3.0-blue)
![Platform: Linux | Windows | Android (experimental)](https://img.shields.io/badge/platform-Linux%20%7C%20Windows%20%7C%20Android%20(experimental)-lightgrey)
![C++17 | OpenGL 3.3](https://img.shields.io/badge/C%2B%2B17-OpenGL%203.3-lightgrey)
![Battlefield 1942](https://img.shields.io/badge/Battlefield-1942-8a7a52)
[![Docs](https://img.shields.io/badge/docs-online-f2b766)](https://opengameplus.github.io/OpenBF1942-Plus/)

[Español](README.es.md) · [English](README.md) · [Português](README.pt.md) · [Français](README.fr.md) · **Deutsch** · [Русский](README.ru.md)

**Battlefield 1942 auf einer neuen Engine.** OpenBF1942-Plus ist eine unabhängige Neuimplementierung von Refractor 1, der Engine von Battlefield 1942, von Grund auf neu geschrieben: Sie liest die Dateien des Spiels aus deiner Installation und führt sie auf modernen Systemen aus. Das Ziel ist, mit und gegen das Originalspiel zu spielen: Originalclients auf unserem Server, unser Client auf Originalservern.

<p align="center"><img src="docs/images/original_client.jpg" alt="Der Originalclient von Battlefield 1942 auf unserem Server: eine Straße in Berlin mit Bots und einem T-34" width="100%"></p>
<p align="center"><sub>Das unveränderte Originalspiel auf unserem Server: Die Soldaten und Panzer ringsum bewegt OpenBF1942-Plus.</sub></p>

<table>
  <tr>
    <td><img src="docs/images/first_person.jpg" alt="El Alamein in der Ego-Ansicht, Waffenwahl in der Leiste unten"></td>
    <td><img src="docs/images/landing.jpg" alt="Soldaten waten am Omaha Beach an Land, ein Sherman im Sand"></td>
  </tr>
  <tr>
    <td><img src="docs/images/aircraft.jpg" alt="Eine Spitfire über El Alamein mit eingefahrenem Fahrwerk"></td>
    <td><img src="docs/images/tanks.jpg" alt="Ein Tiger bei Kursk, von Bots bemannt"></td>
  </tr>
  <tr>
    <td><img src="docs/images/stalingrad.jpg" alt="Ein von Bots besetzter T-34 in Stalingrad"></td>
    <td><img src="docs/images/menu.jpg" alt="Das originale Menü für das Sofortgefecht, von unserer Engine gezeichnet"></td>
  </tr>
  <tr>
    <td><img src="docs/images/spawn.jpg" alt="Der originale Einstiegsbildschirm: Kits, große Karte und Einstiegspunkte"></td>
    <td><img src="docs/images/scoreboard.jpg" alt="Die originale Punktetafel in Berlin"></td>
  </tr>
</table>
<p align="center"><sub>El Alamein, Omaha Beach, Stalingrad und das Originalmenü, von OpenBF1942-Plus aus den Dateien der Verkaufsversion gezeichnet. Fahrzeuge und Kameraden werden von seinen Bots gesteuert.</sub></p>

## Was heute funktioniert

- **Alle 78 Level von Battlefield 1942, Road to Rome und Secret Weapons of WWII laden und werden gerendert**: Gelände, Gebäude, Bäume, Wasser, Himmel, Nebel und Beleuchtung nach den Einstellungen des jeweiligen Levels.
- **Fünf Spielmodi gegen Bots**: Conquest, Capture the Flag, Team Deathmatch, Koop und Objective, jeweils auf den Leveln, die ihn mitbringen, mit Tickets, Zeitlimit, Runden und Kartenrotation. Die Teams werden gleichmäßig auf bis zu 64 Spieler gefüllt, und Gefallene kehren in Wellen zurück.
- **Infanterie**: die fünf Kits mit Magazinen und Nachladen, Pistolen, Granaten, Minen, Sprengladungen und Medipacks, Versorgungsdepots, Hocken und Liegen, Leitern, Schwimmen und Fallschirme, in der Ego-Ansicht, mit den Animationen des Spiels.
- **Fahrzeuge**: Autos, Panzer, Flugzeuge und Boote zum Steuern, mit Plätzen für Schützen und Passagiere, Fahrwerk, Waffen mit begrenzter Munition, die an Fahrzeugdepots aufgefüllt wird, Reparatur mit dem Schraubenschlüssel des Pioniers oder an Reparaturpunkten, und Wracks. Zerstörte kehren zurück, und der Spieler kann ein Boot voller Bots anlanden, indem er die Rampe senkt.
- **Bots mit einem Plan**: Jedes Team wählt eine Strategie aus den KI-Skripten des Levels und schickt seine Bots los, um Gebiete anzugreifen oder zu verteidigen, eine vereinfachte Fassung der strategischen KI des Originals (Conquest und Koop). Sie folgen den Navigationskarten jedes Levels, besetzen Panzer und Landungsboote, bedienen Schiffsgeschütze, fliegen und bombardieren, gehen in Deckung, werfen Granaten, legen Minen, heilen Verwundete, reparieren beschädigte Fahrzeuge, verlassen brennende und greifen zur Pistole.
- **Aus dem Originalserver gelesene Regeln**: Eroberungs- und Ticketraten, Spawnwellen, Eigenbeschuss, Waffenstreuung zu Fuß und auf Fahrzeugen, Wiederkehr der Fahrzeuge und Schwerkraft; was nicht gelesen werden konnte, ist in der Dokumentation als Vermutung markiert.
- **Das originale Hauptmenü**, aus den Menüdateien des Spiels gezeichnet, mit ihren Schriften, Überblendungen, Animationen und Sounds: SINGLEPLAY → INSTANT BATTLE → eine Karte → START startet sie, und das Profilfenster verwendet, erstellt und löscht die Profile deines Spiels. CREATE GAME öffnet einen Server für Freunde im lokalen Netzwerk, CUSTOM GAME wechselt die Mod und OPTIONS ändert Tasten, Video und Sound, mit Maus oder Tastatur.
- **Deine eigene Steuerung**: Tasten, Mausachsen, Empfindlichkeit und Umkehrung stammen aus deinem Battlefield-1942-Profil; die Maus fliegt Flugzeuge, wie im Original.
- **Effekte, Sound und HUD aus den Daten des Spiels**: Mündungsfeuer, Explosionen, Einschläge, Rauch und Feuer an beschädigten Fahrzeugen, brennende Wracks, Staub, Abgase und Kielwasser; Waffen, Motoren, Schritte, Stimmen, Funk und Umgebungsgeräusche; ein HUD, angeordnet wie das Original (Gesundheit und Magazin, Tickets, Minikarte, Abschussmeldungen, Funktasten, Fahrzeuganzeigen).
- **Verglichen mit dem Originalclient** an denselben Stellen in Berlin und El Alamein: Gebäude, Dunst, Himmel, Fahrzeuge und Sand innerhalb von etwa 15 %; das HUD an Aufnahmen des Originals vermessen.
- **Netzwerkforschung**: zwei Sitzungen zwischen Originalclient und -server aufgezeichnet; Transport, Serverabfrage, Masterserver, 51 Spielereignisse und alle aufgezeichneten Objektaktualisierungen entschlüsselt ([network.md](docs/formats/network.md)); unser eigener Server, `obf_server`, führt ein Level mit seinen Bots aus und mehrere Personen können aus dem Spielfenster (`--connect`) über das Protokoll des Originals beitreten (ein Originalclient tritt bei und spielt auf Berlin, El Alamein, Midway und Kursk; früher Stand mit bekannten Lücken).

> [!NOTE]
> **Alpha.** Es lässt sich von Anfang bis Ende spielen, gegen Bots und im Netzwerk, aber nur eine Person hat es ausprobiert, auf wenigen Karten, und viele Werte sind noch Vermutungen. Das originale Hauptmenü funktioniert bis auf die Kampagne; seine Internetliste zeigt die Server der Community, und mit dem CD-Key des installierten Spiels kann man ihnen beitreten (auf einem ausprobiert); Höchstgeschwindigkeit und Gänge der Panzer sowie das Laufen des Soldaten sind an einer Aufnahme des Originals kalibriert, Autos noch nicht. Das Originalspiel läuft auf unserem Server (von einer Person auf Berlin, El Alamein, Midway und Kursk ausprobiert), aber nicht mit zwei seiner Spieler gleichzeitig; unseres war von einem PC und einem Telefon zugleich darauf, auf Berlin. Bots bleiben stellenweise noch stecken.

> [!IMPORTANT]
> **Es sind keine Spielinhalte enthalten — bring deine eigenen Daten mit.** Dieses Repository enthält nur Quellcode: keine ausführbaren Dateien, Archive, Karten, Modelle, Texturen oder Sounds. Die Engine liest sie aus einer Kopie von Battlefield 1942, die **du rechtmäßig besitzt**, hier als `<BF1942_DIR>` bezeichnet.

## Wie man spielt

**Windows:** Lade das Zip unter [Releases](https://github.com/OpenGamePlus/OpenBF1942-Plus/releases) herunter, entpacke es und starte `play.bat`; beim ersten Mal fragt es nach deinem Battlefield-1942-Ordner, dem mit `Mods/`. Es öffnet das originale Hauptmenü: SINGLEPLAY → INSTANT BATTLE → eine Karte → START. Ab v0.8.0 fragt das Menü, wenn es eine neuere Version gibt, und installiert sie bei YES, hier und unter Linux; auf Android sagt es nur Bescheid. Die `README.txt` im Zip zeigt, wie man eine Karte direkt startet. Probleme: [Öffne ein Issue](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose) mit der `play.log`, die es schreibt.

**Linux** (x86-64; ab v0.5.1): Entpacke das `linux-x86_64.tar.gz`, installiere SDL2 und libepoxy aus deiner Distribution (`sudo apt install libsdl2-2.0-0 libepoxy0`) und starte `./play.sh` oder `./server.sh` für den Server; der Rest ist wie unter Windows. Auf einem Linux-Desktop hat es noch niemand ausprobiert: Erzähl uns davon.

**Android** (experimentell; 64-Bit-ARM, Android 8 oder neuer; ab v0.7.0): Kopiere deinen Battlefield-1942-Ordner auf das Telefon, installiere die `.apk` von [Releases](https://github.com/OpenGamePlus/OpenBF1942-Plus/releases) (Android fragt, ob Apps von außerhalb des Stores erlaubt sind) und wähle beim ersten Mal diesen Ordner. Die App legt eine eigene Kopie von `Mods` an und braucht dafür noch einmal so viel Platz; danach kannst du deine löschen. Sie öffnet dasselbe Menü und wird mit Tasten auf dem Bildschirm gespielt, die sich mit EDIT verschieben lassen. Auf einem einzigen Telefon ausprobiert: [Erzähl uns von deinem](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose).

**Das Originalspiel auf unserem Server** (Tester gesucht): Starte `server.bat` aus dem Zip und dann in einer Eingabeaufforderung in deinem Battlefield-1942-Ordner `BF1942.exe +restart 1 +game bf1942 +joinServer 127.0.0.1:14567 +isInternet 0` (von einem anderen PC aus die Adresse des Server-PCs). Nur zu Hause oder mit Leuten verwenden, denen du vertraust, nicht als öffentlichen Server. Eine Person hat es auf Berlin, El Alamein, Midway und Kursk gespielt, mit Flugzeugen und Schiffen; andere Karten und mehrere Spieler gleichzeitig sind noch nicht ausprobiert: [Sag uns, wie es läuft](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose), mit der `server.log`, die es schreibt.

**Aus dem Quellcode** (Linux, Windows): Kompiliere die Engine (siehe [Kompilieren](#kompilieren)) und gib ihr diesen Ordner an:

```sh
build/obf_mapview "<BF1942_DIR>" bf1942 --menu                   # das originale Hauptmenü
build/obf_mapview "<BF1942_DIR>" bf1942 El_Alamein --play 2      # Conquest in Team 2, Sturm-Kit
build/obf_mapview "<BF1942_DIR>" bf1942 Omaha_Beach --play 2 --mode coop   # Koop mit der strategischen KI
build/obf_mapview "<BF1942_DIR>" bf1942 Wake                     # freie Kamera
build/obf_mapview "<BF1942_DIR>" bf1942 El_Alamein --drive Willy  # ein Fahrzeug vor der Kamera
build/obf_sim "<BF1942_DIR>" bf1942 El_Alamein --play 2 --sim 600 # ohne Fenster: 10 Minuten Conquest, ausgegeben
```

| Steuerung | |
|---|---|
| Bewegen, umsehen | WASD, Maus (gefangen; F10 gibt sie frei), Shift geht, Leertaste springt, 9 öffnet im Fall den Fallschirm |
| Waffen | linke Maustaste feuert, rechte Maustaste zoomt, R lädt nach, 1–9 Kit-Waffen (oder das Mausrad: Feuern nimmt die in der Leiste hervorgehobene), mit Sprengladungen nimmt die rechte Maustaste den Zünder, Feuern sprengt sie; Granaten fliegen mit der linken Taste mit voller Kraft, mit der rechten umso weiter, je länger sie gehalten wird; im Fahrzeug wirft die rechte Maustaste (oder Ziffernblock 0) Bomben ab oder feuert das Koaxial-MG |
| Haltung, Ansicht | linke Strg-Taste duckt, Z legt hin, C oder V im Fahrzeug: von innen oder außen |
| Einstieg, Karte | Einstiegspunkt auf der Karte und Klasse wählen (Maus oder 1–5), dann DONE; Enter öffnet diesen Bildschirm jederzeit, M zeigt die große Karte, gedrücktes Tab die Punktetafel |
| Fahrzeuge | E steigt ein / aus, 1–8 wechseln den Platz, WASD fährt, die Maus richtet Geschütztürme aus |
| Funk | F1–F7 öffnet ein Menü, dann sendet F1–F7 eine Nachricht; F8 blendet die Funktasten ein oder aus |
| Flugzeuge | W / S Schub, Maus oder Pfeiltasten Nicken und Rollen, A / D Seitenruder |
| Landungsboote | Pfeil hoch senkt die Rampe (am Ufer steigen die Bots aus), Pfeil runter hebt sie |
| Freie Kamera | rechte Maustaste sieht sich um, WASD / QE bewegen, Shift schnell; C zeigt Kollisionsmeshes; Esc beendet |

Das sind die Vorgaben; zu Fuß, in Fahrzeugen und in Flugzeugen gelten die Tasten deines Spielprofils.

## Roadmap

Die Reihenfolge, mit den Begründungen und Abschlusskriterien, steht in [docs/roadmap/roadmap.md](docs/roadmap/roadmap.md):

1. **Konsolidieren** (erledigt): das Spiel als Bibliothek, ein Renderer und schlanke ausführbare Dateien; CI.
2. **Erforschung des Netzwerkprotokolls** (zwei Sitzungen aufgezeichnet, der Großteil des Verkehrs entschlüsselt): parallel zu den folgenden Schritten.
3. **KI** (Navigation und strategische KI vorhanden; Bots bleiben stellenweise noch stecken), **Audio** (fast alle Sounds), **HUD** (wie das Original angeordnet; einige Teile offen).
4. **Vollständige Soldaten und Waffen** (größtenteils erledigt), **Fahrzeugbesatzungen** (Land, See und Piloten erledigt), **Effekte** (Partikel und brennende Wracks erledigt).
5. **Originaltreue**: das Original messen und kalibrieren (Geschwindigkeiten von Panzern und Soldaten erledigt).
6. **Spielmodi** (erledigt: die fünf Modi, Zeitlimit, Rotation), **Menüs** (das Hauptmenü funktioniert bis auf die Kampagne).
7. **Netzwerk**: eigener Server und Client (das Originalspiel tritt unserem Server bei und spielt auf vier Karten), dann unser Client auf Originalservern (er tritt bei und spielt auf sechs Karten, zu Fuß und mit Panzern, Flugzeugen und Booten; über das Internet kam er auf einen Server, mit dem CD-Key des installierten Spiels; bisher nur Server ohne Inhaltsprüfung).
8. **Rendering**, **Verteilung** (Pakete für Windows, Linux und experimentell Android zu jedem Release; Breitbild, Mods).

## Für Mitwirkende

Jede Art von Hilfe zählt: es ausprobieren und melden, was nicht stimmt, mit dem Originalspiel vergleichen, oder Code. Die [Issues](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues) tragen Labels nach Bereich (rendering, vehicles, bots, menus, network, platform); `good first issue` markiert einen guten Einstieg. Die technische Dokumentation, auf Englisch, beginnt bei [docs/README.md](docs/README.md): Dateiformate, Architekturentscheidungen und bekannte Schulden. [AGENTS.md](AGENTS.md) ist der Einstiegspunkt für KI-Programmieragenten.

## Kompilieren

C++17, CMake, SDL2, OpenGL 3.3 (libepoxy) und Jolt Physics, das CMake beim ersten Konfigurieren herunterlädt. Unter Debian oder Ubuntu:

```sh
sudo apt install cmake g++ git libsdl2-dev libepoxy-dev
cmake -S . -B build && cmake --build build -j
ctest --test-dir build
# -> build/obf_mapview (Fenster), build/obf_sim (ohne Fenster), build/obf_server (Server)
```

Unter Windows: MSVC (Visual Studio 2019 Build Tools oder neuer) mit vcpkg; die genauen Befehle stehen in [SYSTEM_SUMMARY](docs/ai/SYSTEM_SUMMARY.md#commands). Die Android-App baut `android/build.sh`; was es dafür braucht, steht ebenfalls dort.

<details>
<summary><b>Python-Werkzeuge</b></summary>

Leser für die Formate des Spiels, nur mit der Standardbibliothek von Python 3.

```sh
python3 tools/rfa.py list    "<BF1942_DIR>/Mods/bf1942/Archives/ai.rfa"
python3 tools/rfa.py extract "<BF1942_DIR>/Mods/bf1942/Archives/ai.rfa" out/
python3 tools/conscript.py "<BF1942_DIR>" bf1942 Wake    # ein Level laden, eine Zusammenfassung ausgeben
python3 tools/sm.py "<BF1942_DIR>" bf1942 standardMesh/willy_hul_m1 out/jeep   # OBJ + Texturen
python3 -m unittest discover tools     # Tests
python3 tools/check_docs.py            # Dokumentationsprüfungen
```

</details>

<details>
<summary><b>Was wo liegt</b></summary>

| Pfad | Inhalt |
|---|---|
| `engine` | Die C++-Engine: Archive, Skripte, Meshes, Gelände, Animation, Physik, Spielregeln, KI, Audio, HUD, Renderer und die ausführbaren Dateien |
| `android` | Die Android-App: ihre Bildschirme in Java und das Skript, das sie baut |
| `tools` | Python-Leser für die Formate, der Dokumentationsprüfer und ihre Tests |
| `docs/formats` | Die Spezifikationen der Datei- und Netzwerkformate |
| `docs/architecture` | Schichten, Grenzen und die Architekturentscheidungen (ADRs) |
| `docs/roadmap` | Die Roadmap und die bekannten Schulden |
| `docs/ai` | Die Gedächtnisschicht für KI-Agenten |

</details>

## Transparenz

- **Wer das pflegt:** OpenGamePlus. Ich mag alte Spiele und möchte Battlefield 1942 weiterhin mit Freunden auf heutigen Systemen spielen, mit einer offenen Engine, die die Community am Leben halten kann.
- **Wie die Arbeit gemacht wird:** Ich arbeite mit [Claude Code](https://claude.com/claude-code), dem Programmierassistenten von Anthropic. Code und Dokumentation, einschließlich dieser README und ihrer Übersetzungen, werden mit seiner Hilfe geschrieben. Auf diese Weise erstellte Commits tragen eine Zeile `Co-Authored-By: Claude` in ihrer Nachricht, sodass sie in der Historie mit `git log` erkennbar sind.
- **Originalcode:** Es wird kein Code der Original-Engine in dieses Repository kopiert. Die Engine entsteht aus den Datendateien des Spiels, aus der Beobachtung des laufenden Originalspiels und aus Fakten aus Forschung Dritter, darunter veröffentlichte Dekompilierungen des Linux-Dedicated-Servers und des Mac-Clients, die nur für Fakten gelesen und nie kopiert werden ([Referenzen](docs/references.md)).
- **Was es nicht ist:** Es ist kein offizielles Projekt und steht in keiner Verbindung zu Electronic Arts oder DICE. Es enthält keine Spieldateien.

## Hinweis

Dies ist eine unabhängige Neuimplementierung der Engine Refractor 1. Sie steht in keiner Verbindung zu Electronic Arts Inc., EA Digital Illusions CE (DICE) oder einem ihrer verbundenen Unternehmen und wird von diesen weder autorisiert, gesponsert noch unterstützt.

„Battlefield“ und „Battlefield 1942“ sind Marken von Electronic Arts Inc. Sie werden in diesem Repository nur zur Identifikation und Interoperabilität verwendet, um zu beschreiben, was die Engine ausführt. Es wird kein Anspruch auf diese Marken erhoben.

Dieses Projekt stellt keine urheberrechtlich geschützten Spieldaten bereit und hilft nicht, sie zu beschaffen. Um es mit echten Spielinhalten zu nutzen, musst du die Datendateien aus einer Kopie von Battlefield 1942 bereitstellen, die du rechtmäßig besitzt.

Wenn du Rechteinhaber bist und der Meinung bist, dass etwas hier nicht verbreitet werden sollte, öffne bitte ein Issue oder kontaktiere den Maintainer, und es wird umgehend bearbeitet.

Die Screenshots zeigen Inhalte von Battlefield 1942, Eigentum von Electronic Arts Inc., nur zur Identifikation.

## Lizenz

[GNU Affero General Public License v3.0](LICENSE). Wer die Engine verbreitet oder eine veränderte Version als Netzwerkserver für andere betreibt, muss ihren Quellcode unter derselben Lizenz anbieten. Bibliotheken von Drittanbietern behalten ihre eigene: SDL2 (zlib), libepoxy (MIT) und Jolt Physics (MIT).

## Danksagungen

- [Jolt Physics](https://github.com/jrouwe/JoltPhysics), [SDL](https://www.libsdl.org/) und [libepoxy](https://github.com/anholt/libepoxy)
- Electronic Arts / DICE, für das Spiel
