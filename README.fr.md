# OpenBF1942-Plus

<p align="center"><img src="docs/banner.svg" alt="OpenBF1942-Plus" width="100%"></p>

![Status: alpha](https://img.shields.io/badge/status-alpha-orange)
![License: AGPL-3.0](https://img.shields.io/badge/license-AGPL--3.0-blue)
![Platform: Linux | Windows | Android (experimental)](https://img.shields.io/badge/platform-Linux%20%7C%20Windows%20%7C%20Android%20(experimental)-lightgrey)
![C++17 | OpenGL 3.3](https://img.shields.io/badge/C%2B%2B17-OpenGL%203.3-lightgrey)
![Battlefield 1942](https://img.shields.io/badge/Battlefield-1942-8a7a52)
[![Docs](https://img.shields.io/badge/docs-online-f2b766)](https://opengameplus.github.io/OpenBF1942-Plus/)

[Español](README.es.md) · [English](README.md) · [Português](README.pt.md) · **Français** · [Deutsch](README.de.md) · [Русский](README.ru.md)

**Battlefield 1942 sur un nouveau moteur.** OpenBF1942-Plus est une réimplémentation indépendante de Refractor 1, le moteur de Battlefield 1942, écrite de zéro : elle lit les fichiers du jeu depuis votre installation et les exécute sur des systèmes modernes. L'objectif est de jouer avec et contre le jeu original : des clients originaux sur notre serveur, notre client sur des serveurs originaux.

<p align="center"><img src="docs/images/original_client.jpg" alt="Le client original de Battlefield 1942 sur notre serveur : une rue de Berlin avec des bots et un T-34" width="100%"></p>
<p align="center"><sub>Le jeu original, non modifié, sur notre serveur : les soldats et les chars alentour sont animés par OpenBF1942-Plus.</sub></p>

<table>
  <tr>
    <td><img src="docs/images/first_person.jpg" alt="El Alamein à la première personne, choix d'une arme dans la barre du bas"></td>
    <td><img src="docs/images/landing.jpg" alt="Des soldats sortant de l'eau à Omaha Beach, un Sherman sur le sable"></td>
  </tr>
  <tr>
    <td><img src="docs/images/aircraft.jpg" alt="Un Spitfire au-dessus d'El Alamein, train d'atterrissage rentré"></td>
    <td><img src="docs/images/tanks.jpg" alt="Un Tiger à Koursk, conduit par des bots"></td>
  </tr>
  <tr>
    <td><img src="docs/images/stalingrad.jpg" alt="Un T-34 occupé par des bots à Stalingrad"></td>
    <td><img src="docs/images/menu.jpg" alt="Le menu original de bataille instantanée, rendu par notre moteur"></td>
  </tr>
  <tr>
    <td><img src="docs/images/spawn.jpg" alt="L'écran d'apparition original : kits, grande carte et points d'apparition"></td>
    <td><img src="docs/images/scoreboard.jpg" alt="Le tableau des scores original à Berlin"></td>
  </tr>
</table>
<p align="center"><sub>El Alamein, Omaha Beach, Stalingrad et le menu original, rendus par OpenBF1942-Plus à partir des fichiers du jeu commercial. Les véhicules et les coéquipiers sont menés par ses bots.</sub></p>

## Ce qui fonctionne aujourd'hui

- **Les 78 niveaux de Battlefield 1942, Road to Rome et Secret Weapons of WWII se chargent et s'affichent** : terrain, bâtiments, arbres, eau, ciel, brouillard et éclairage selon les réglages de chaque niveau.
- **Cinq modes de jeu contre des bots** : conquête, capture du drapeau, match à mort par équipes, coopération et objectifs, chacun sur les niveaux qui le proposent, avec tickets, limite de temps, manches et rotation des cartes. Les équipes sont remplies à égalité jusqu'à 64 joueurs, et les morts reviennent par vagues.
- **Infanterie** : les cinq kits avec chargeurs et rechargements, pistolets, grenades, mines, charges explosives et trousses de soin, dépôts de ravitaillement, accroupi et couché, échelles, nage et parachutes, à la première personne, avec les animations du jeu.
- **Véhicules** : voitures, chars, avions et bateaux à conduire, avec des places pour artilleurs et passagers, train d'atterrissage, armes à munitions limitées réapprovisionnées aux dépôts de véhicules, réparation avec la clé de l'ingénieur ou aux points de réparation, et épaves. Les véhicules détruits réapparaissent, et le joueur peut débarquer une péniche pleine de bots en abaissant la rampe.
- **Des bots qui ont un plan** : chaque équipe choisit une stratégie dans les scripts d'IA du niveau et envoie ses bots attaquer ou défendre des zones, une version simplifiée de l'IA stratégique de l'original (conquête et coopération). Ils suivent les cartes de navigation de chaque niveau, équipent chars et péniches de débarquement, servent les canons des navires, volent et bombardent, se mettent à couvert, lancent des grenades, posent des mines, soignent les blessés, réparent les véhicules endommagés, quittent ceux qui brûlent et se rabattent sur leur pistolet.
- **Des règles lues dans le serveur original** : rythme de capture et des tickets, vagues de réapparition, tir allié, dispersion des armes à pied et sur les véhicules, délais de retour des véhicules et gravité ; ce qui n'a pas pu être lu est signalé comme supposition dans la documentation.
- **Le menu principal original**, dessiné à partir des fichiers de menu du jeu avec leurs polices, fondus, animations et sons : SINGLEPLAY → INSTANT BATTLE → une carte → START la lance, et le panneau des profils utilise, crée et supprime les profils de votre jeu. CREATE GAME ouvre un serveur pour vos amis sur le réseau local, CUSTOM GAME change de mod et OPTIONS modifie touches, vidéo et son, à la souris ou au clavier.
- **Vos propres commandes** : touches, axes de la souris, sensibilité et inversion viennent de votre profil Battlefield 1942 ; la souris pilote les avions, comme dans l'original.
- **Effets, son et HUD tirés des données du jeu** : flammes de bouche, explosions, impacts, fumée et feu sur les véhicules endommagés, épaves en flammes, poussière, échappement et sillages ; armes, moteurs, pas, voix, radio et ambiance sonore ; un HUD disposé comme l'original (santé et chargeur, tickets, mini-carte, messages de victimes, boutons radio, panneaux de véhicule).
- **Comparé au client original** aux mêmes endroits de Berlin et d'El Alamein : bâtiments, brume, ciel, véhicules et sable à environ 15 % près ; le HUD mesuré sur des captures de l'original.
- **Recherche réseau** : deux sessions entre un client et un serveur originaux enregistrées ; transport, requête serveur, serveur maître, 51 événements de jeu et toutes les mises à jour d'objets enregistrées décodés ([network.md](docs/formats/network.md)) ; notre propre serveur, `obf_server`, exécute un niveau avec ses bots et plusieurs personnes peuvent le rejoindre depuis la fenêtre du jeu (`--connect`) avec le protocole de l'original (un client original le rejoint et joue sur Berlin, El Alamein, Midway et Kursk ; débuts, avec des lacunes connues).

> [!NOTE]
> **Alpha.** On peut y jouer du début à la fin, contre des bots et en réseau, mais une seule personne l'a essayé, sur quelques cartes, et beaucoup de valeurs restent des suppositions. Le menu principal d'origine fonctionne, sauf la campagne ; sa liste internet montre les serveurs de la communauté, et la clé de votre jeu installé permet de les rejoindre (essayé sur un seul) ; la vitesse maximale et les rapports des chars ainsi que la course du soldat sont calibrés sur un enregistrement de l'original, les voitures pas encore. Le jeu original fonctionne sur notre serveur (essayé par une personne sur Berlin, El Alamein, Midway et Kursk), mais pas avec deux de ses joueurs à la fois ; le nôtre y est entré d'un PC et d'un téléphone en même temps, sur Berlin. Les bots se bloquent encore par endroits.

> [!IMPORTANT]
> **Aucun contenu du jeu n'est inclus — apportez vos propres données.** Ce dépôt ne contient que du code source : pas d'exécutables, d'archives, de cartes, de modèles, de textures ni de sons. Le moteur les lit depuis une copie de Battlefield 1942 que **vous possédez légalement**, désignée ici par `<BF1942_DIR>`.

## Comment jouer

**Windows :** téléchargez le zip depuis [Releases](https://github.com/OpenGamePlus/OpenBF1942-Plus/releases), décompressez-le et lancez `play.bat` ; la première fois, il demande votre dossier Battlefield 1942, celui qui contient `Mods/`. Il ouvre le menu principal original : SINGLEPLAY → INSTANT BATTLE → une carte → START. À partir de la v0.8.0, quand une version plus récente est sortie, le menu vous le demande et, sur YES, l'installe, ici et sous Linux ; sur Android il ne fait que vous prévenir. Le `README.txt` du zip explique comment lancer directement une carte. En cas de problème : [ouvrez une issue](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose) avec le `play.log` qu'il écrit.

**Linux** (x86-64 ; à partir de la v0.5.1) : décompressez le `linux-x86_64.tar.gz`, installez SDL2 et libepoxy depuis votre distribution (`sudo apt install libsdl2-2.0-0 libepoxy0`) et lancez `./play.sh`, ou `./server.sh` pour le serveur ; le reste est comme sous Windows. Personne ne l'a encore essayé sur un bureau Linux : dites-nous.

**Android** (expérimental ; ARM 64 bits, Android 8 ou plus récent ; à partir de la v0.7.0) : copiez votre dossier Battlefield 1942 sur le téléphone, installez le `.apk` depuis [Releases](https://github.com/OpenGamePlus/OpenBF1942-Plus/releases) (Android demande d'autoriser les applications hors de sa boutique) et, la première fois, choisissez ce dossier. L'application fait sa propre copie de `Mods` : il faut donc autant de place une seconde fois ; vous pouvez ensuite supprimer la vôtre. Elle ouvre le même menu et se joue avec des boutons à l'écran, que EDIT permet de déplacer. Essayé sur un seul téléphone : [dites-nous ce qu'il en est sur le vôtre](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose).

**Le jeu original sur notre serveur** (testeurs bienvenus) : lancez `server.bat` depuis le zip puis, dans une invite de commandes ouverte dans votre dossier Battlefield 1942, `BF1942.exe +restart 1 +game bf1942 +joinServer 127.0.0.1:14567 +isInternet 0` (depuis un autre PC, l'adresse du PC serveur). À utiliser chez vous ou avec des gens de confiance, pas comme serveur public. Une personne y a joué sur Berlin, El Alamein, Midway et Kursk, avec avions et navires ; les autres cartes et plusieurs joueurs à la fois n'ont pas été essayés : [dites-nous ce que ça donne](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose), avec le `server.log` qu'il écrit.

**Depuis les sources** (Linux, Windows) : compilez le moteur (voir [Compilation](#compilation)) et indiquez-lui ce dossier :

```sh
build/obf_mapview "<BF1942_DIR>" bf1942 --menu                   # le menu principal original
build/obf_mapview "<BF1942_DIR>" bf1942 El_Alamein --play 2      # conquête dans l'équipe 2, kit d'assaut
build/obf_mapview "<BF1942_DIR>" bf1942 Omaha_Beach --play 2 --mode coop   # coopération avec l'IA stratégique
build/obf_mapview "<BF1942_DIR>" bf1942 Wake                     # caméra libre
build/obf_mapview "<BF1942_DIR>" bf1942 El_Alamein --drive Willy  # un véhicule devant la caméra
build/obf_sim "<BF1942_DIR>" bf1942 El_Alamein --play 2 --sim 600 # sans affichage : 10 minutes de conquête, imprimées
```

| Commandes | |
|---|---|
| Se déplacer, regarder | WASD, souris (capturée ; F10 la libère), shift pour marcher, espace pour sauter, 9 ouvre le parachute en chute |
| Armes | clic gauche pour tirer, clic droit pour zoomer, R pour recharger, 1–9 armes du kit (ou la molette : tirer prend celle en surbrillance dans la barre), avec les charges explosives, le clic droit prend le détonateur et tirer les fait exploser ; les grenades partent à pleine force au clic gauche et, au clic droit, d'autant plus fort qu'il est maintenu ; en véhicule, le clic droit (ou le 0 du pavé numérique) largue les bombes ou tire avec la mitrailleuse coaxiale |
| Posture, vue | ctrl gauche pour s'accroupir, Z pour se coucher, C ou V dans un véhicule : de l'intérieur ou de l'extérieur |
| Apparition, carte | choisissez un point d'apparition sur la carte et une classe (souris ou 1–5), puis DONE ; Entrée ouvre cet écran à tout moment, M affiche la grande carte, Tab maintenu le tableau des scores |
| Véhicules | E pour monter / descendre, 1–8 changent de place, WASD pour conduire, la souris vise avec les tourelles |
| Radio | F1–F7 ouvre un menu, puis F1–F7 envoie un message ; F8 affiche ou masque les boutons radio |
| Avions | W / S gaz, souris ou flèches tangage et roulis, A / D gouvernail |
| Péniches de débarquement | flèche haut abaisse la rampe (au rivage, les bots descendent), flèche bas la relève |
| Caméra libre | clic droit pour regarder, WASD / QE pour se déplacer, shift rapide ; C affiche les maillages de collision ; Esc quitte |

Ce sont les valeurs par défaut ; à pied, en véhicule et en avion, les touches de votre profil du jeu sont utilisées.

## Feuille de route

L'ordre, avec les raisons et les critères de sortie, se trouve dans [docs/roadmap/roadmap.md](docs/roadmap/roadmap.md) :

1. **Consolider** (fait) : le jeu sous forme de bibliothèque, un moteur de rendu et des exécutables légers ; CI.
2. **Recherche sur le protocole réseau** (deux sessions enregistrées, l'essentiel du trafic décodé) : en parallèle des étapes ci-dessous.
3. **IA** (navigation et IA stratégique en place ; les bots se bloquent encore par endroits), **audio** (presque tous les sons), **HUD** (disposé comme l'original ; quelques éléments restent).
4. **Soldats et armes complets** (en grande partie fait), **équipages de véhicules** (terre, mer et pilotes faits), **effets** (particules et épaves en flammes faites).
5. **Fidélité** : mesurer l'original et calibrer (vitesses des chars et des soldats faites).
6. **Modes de jeu** (fait : les cinq modes, limite de temps, rotation), **menus** (le menu principal fonctionne, sauf la campagne).
7. **Réseau** : notre propre serveur et client (le jeu original rejoint notre serveur et joue sur quatre cartes), puis notre client sur des serveurs originaux (il rejoint et joue sur six cartes, à pied et avec des chars, des avions et des bateaux ; par internet il est entré sur un serveur, avec la clé du jeu installé ; pour l'instant seulement les serveurs sans contrôle du contenu).
8. **Rendu**, **distribution** (des paquets Windows, Linux et, à titre expérimental, Android à chaque version ; écran large, mods).

## Pour les contributeurs

Toute forme d'aide compte : l'essayer et signaler ce qui ne va pas, comparer avec le jeu original, ou du code. Les [issues](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues) sont étiquetées par domaine (rendering, vehicles, bots, menus, network, platform) ; `good first issue` indique un bon point de départ. La documentation technique, en anglais, commence à [docs/README.md](docs/README.md) : formats de fichiers, décisions d'architecture et dette connue. [AGENTS.md](AGENTS.md) est le point d'entrée pour les agents de programmation IA.

## Compilation

C++17, CMake, SDL2, OpenGL 3.3 (libepoxy) et Jolt Physics, que CMake télécharge lors de la première configuration. Sur Debian ou Ubuntu :

```sh
sudo apt install cmake g++ git libsdl2-dev libepoxy-dev
cmake -S . -B build && cmake --build build -j
ctest --test-dir build
# -> build/obf_mapview (fenêtre), build/obf_sim (sans affichage), build/obf_server (serveur)
```

Sous Windows : MSVC (Visual Studio 2019 Build Tools ou plus récent) avec vcpkg ; les commandes exactes sont dans [SYSTEM_SUMMARY](docs/ai/SYSTEM_SUMMARY.md#commands). L'application Android se compile avec `android/build.sh` ; ce qu'il lui faut y est aussi.

<details>
<summary><b>Outils Python</b></summary>

Lecteurs pour les formats du jeu, uniquement avec la bibliothèque standard de Python 3.

```sh
python3 tools/rfa.py list    "<BF1942_DIR>/Mods/bf1942/Archives/ai.rfa"
python3 tools/rfa.py extract "<BF1942_DIR>/Mods/bf1942/Archives/ai.rfa" out/
python3 tools/conscript.py "<BF1942_DIR>" bf1942 Wake    # charger un niveau, afficher un résumé
python3 tools/sm.py "<BF1942_DIR>" bf1942 standardMesh/willy_hul_m1 out/jeep   # OBJ + textures
python3 -m unittest discover tools     # tests
python3 tools/check_docs.py            # vérifications de la documentation
```

</details>

<details>
<summary><b>Où se trouve quoi</b></summary>

| Chemin | Contenu |
|---|---|
| `engine` | Le moteur C++ : archives, scripts, maillages, terrain, animation, physique, règles du jeu, IA, audio, HUD, moteur de rendu, et les exécutables |
| `android` | L'application Android : ses écrans en Java et le script qui la compile |
| `tools` | Lecteurs Python pour les formats, le vérificateur de documentation et leurs tests |
| `docs/formats` | Les spécifications des formats de fichiers et de réseau |
| `docs/architecture` | Couches, frontières et décisions d'architecture (ADR) |
| `docs/roadmap` | La feuille de route et la dette connue |
| `docs/ai` | La couche de mémoire pour les agents IA |

</details>

## Transparence

- **Qui maintient ce projet :** OpenGamePlus. J'aime les vieux jeux, et je veux continuer à jouer à Battlefield 1942 avec des amis sur les systèmes actuels, avec un moteur ouvert que la communauté peut faire vivre.
- **Comment le travail est fait :** je travaille avec [Claude Code](https://claude.com/claude-code), l'assistant de programmation d'Anthropic. Le code et la documentation, y compris ce README et ses traductions, sont écrits avec son aide. Les commits faits de cette façon portent une ligne `Co-Authored-By: Claude` dans leur message, ce qui permet de les identifier dans l'historique avec `git log`.
- **Code original :** aucun code du moteur original n'est copié dans ce dépôt. Le moteur est écrit à partir des fichiers de données du jeu, de l'observation du jeu original en fonctionnement et de faits lus dans des recherches de tiers, dont les décompilations publiées du serveur dédié Linux et du client Mac, lues pour en tirer des faits et jamais copiées ([références](docs/references.md)).
- **Ce que ce n'est pas :** ce n'est pas un projet officiel et il n'est pas affilié à Electronic Arts ni à DICE. Il ne contient aucun fichier du jeu.

## Avis

Ceci est une réimplémentation indépendante du moteur Refractor 1. Elle n'est pas affiliée à, autorisée par, sponsorisée par ni approuvée par Electronic Arts Inc., EA Digital Illusions CE (DICE) ou l'une de leurs sociétés affiliées.

« Battlefield » et « Battlefield 1942 » sont des marques d'Electronic Arts Inc. Elles ne sont utilisées dans ce dépôt qu'à des fins d'identification et d'interopérabilité, pour décrire ce que le moteur exécute. Aucun droit n'est revendiqué sur ces marques.

Ce projet ne fournit pas de données de jeu protégées par le droit d'auteur et n'aide pas à en obtenir. Pour l'utiliser avec du vrai contenu de jeu, vous devez fournir les fichiers de données d'une copie de Battlefield 1942 que vous possédez légalement.

Si vous êtes titulaire de droits et pensez que quelque chose ici ne devrait pas être distribué, veuillez ouvrir une issue ou contacter le mainteneur, et le problème sera traité rapidement.

Les captures d'écran montrent du contenu de Battlefield 1942, propriété d'Electronic Arts Inc., à des fins d'identification uniquement.

## Licence

[GNU Affero General Public License v3.0](LICENSE). Quiconque distribue le moteur, ou exécute une version modifiée comme serveur réseau pour d'autres, doit en proposer le code source sous la même licence. Les bibliothèques tierces conservent la leur : SDL2 (zlib), libepoxy (MIT) et Jolt Physics (MIT).

## Crédits

- [Jolt Physics](https://github.com/jrouwe/JoltPhysics), [SDL](https://www.libsdl.org/) et [libepoxy](https://github.com/anholt/libepoxy)
- Electronic Arts / DICE, pour le jeu
