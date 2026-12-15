# Règles de travail pour KICK Lab

Ce fichier s'adresse à tout assistant de code (Codex, Claude…) qui modifie ce dépôt.
Il est lu avant chaque tâche. Le propriétaire du projet n'est pas développeur :
il teste à l'oreille et à la main, avec une Maschine+ et un Akai LPD8.

## 1. Règles absolues

1. **Ne modifier que ce qui est demandé.** Pour corriger un bug ou faire une amélioration,
   ne changer que les lignes nécessaires. Ne jamais réécrire, déplacer ou reformater
   une fonction entière, ni un fichier entier, pour un détail.
2. **Rester dans le fichier du thème.** Une demande sur le Browser se traite dans
   `ui_browser.inc` (et `library_ui.inc` pour la gestion de bibliothèque). Une demande
   sur le mixer dans `ui_mixer.inc`, etc. (carte ci-dessous). Si un autre thème doit
   vraiment être touché, le dire avant de le faire.
3. **Ne jamais toucher au MIDI, au moteur audio ou aux formats de fichiers**
   (`.kicklab`, `.kickkit`, `.kickmidi`) si la demande ne les concerne pas.
   Le MIDI et le moteur ont été validés sur le matériel.
4. **Une instruction par ligne**, lignes de 110 caractères au plus. Le style est fixé par
   `experiments/kicklab/source/.clang-format`. Ne jamais remettre plusieurs instructions
   sur une même ligne.
5. **Pas de fonction géante.** Une nouvelle fonction de plus de 40 lignes doit être découpée.
   Un écran = ses propres fonctions (`paintXxxDisplay`, `clickXxxDisplay`, `turnXxxKnob`,
   `setXxxKnob`, `activateXxxSoft`, `moveXxxMenu`…), rangées dans le fichier de son thème.
6. **Ne pas effacer une correction précédente.** Avant de modifier un bloc, vérifier qu'il ne
   contient pas une correction récente (voir `git log -p` sur le fichier).

## 2. Méthode pour une liste de bugs

Le propriétaire envoie souvent plusieurs bugs d'un coup. Pour toute la liste :

1. **Diagnostiquer avant de corriger** : pour chaque bug, indiquer la cause et l'endroit du code.
2. **Regrouper** les bugs qui ont la même cause ou qui touchent le même bloc, et corriger
   chaque cause **une seule fois** en tenant compte de tous les bugs du groupe.
3. **Un test par bug** : écrire d'abord un test qui reproduit le bug et échoue, puis corriger
   jusqu'à ce qu'il passe. Tous les anciens tests doivent encore passer.
4. **Compte rendu en mots simples**, sans jargon : pour chaque numéro de bug, ce qui a changé
   et dans quels fichiers. Signaler tout fichier touché hors du thème demandé.

Ne livrer une version que lorsque tous les tests passent.

## 3. Carte du programme

Tout le code est dans `experiments/kicklab/source/`.

### Moteur (son, séquenceur, sauvegarde) — validé, ne pas toucher sans demande explicite

| Fichier | Contenu |
|---|---|
| `src/engine.hpp`, `src/engine.cpp` | Moteur audio, patterns, Programs, mixage, sauvegarde |
| `src/qlink.inc` | Q-Links et macros côté moteur |
| `src/sample_edit.inc`, `src/context_edit.inc`, `src/block_slide.inc` | Édition de samples, copier/coller/effacer, Slide |
| `src/pad_voice.hpp`, `src/master_fx.hpp` | Voix des pads, effets Master |
| `src/sample_library.cpp`, `src/kick_project_import.cpp` | Bibliothèque de WAV, import des projets KICK d'origine |
| `src/airwindows_*` | Les 200 effets Airwindows (ne pas modifier) |

### Application Windows (et éditeur du VST3)

Tous ces fichiers `.inc` sont inclus **dans la classe `App`** de `src/windows.cpp`.
Ils ne contiennent que des fonctions membres ; les variables de `App` restent dans
`windows.cpp`, `surface_ui.inc`, `editor_ui.inc`, `library_ui.inc` et `lpd_pages.inc`.

| Thème | Fichier |
|---|---|
| Fenêtre, démarrage, lecture, pads joués, clavier, peinture générale | `src/windows.cpp` |
| Les deux écrans A/B : aiguillage vers chaque écran, menu, potards P1–P8, soft keys | `src/surface_ui.inc` |
| MIDI : entrées/sorties Windows, Maschine+, profils KICKMIDI, MIDI Learn, routage des messages | `src/midi_input.inc` |
| MIDI : Akai LPD8 (profil, pads, potentiomètres) | `src/midi_lpd8.inc` |
| Pages LPD8 à l'écran, effets Master | `src/lpd_pages.inc` |
| Écran MIDI CONTROL | `src/ui_midi_control.inc` |
| Écran BROWSER | `src/ui_browser.inc` |
| Gestion de la bibliothèque (importer, renommer, déplacer des WAV) | `src/library_ui.inc` |
| TRACK MIXER, PAD MIXER, MUTE/SOLO, VOLUME, ROUTING (retours FX), vumètre Master | `src/ui_mixer.inc` |
| PERFORM / FX : inserts des pads, catalogue d'effets | `src/ui_effects.inc` |
| Macros M1–M8, Macro Motion, Q-Links personnalisés | `src/ui_macros.inc` |
| PROGRAM MANAGER, Program MIDI externe, Program Audio | `src/ui_programs.inc` |
| PAD EDIT / SAMPLE / KIT, enveloppes, Keygroups, couleurs, édition finale | `src/ui_pad_edit.inc` |
| STEP / SÉQ / PATTERN / SONG, Events, List Edit, boucle, métronome, tempo, Variation | `src/ui_sequencer.inc` |
| PAD PERFORM, KEYBOARD, CHORDS, NOTE REPEAT, FIXED VEL, SWING, LOOPER, SAMPLER | `src/ui_performance.inc` |
| SETTINGS, apparence, menus Réglages/Audio | `src/ui_settings.inc` |
| Façade virtuelle de la Maschine (boutons, pads, transport, colonne KICK) | `src/ui_maschine_panel.inc` |
| Ruban Slide | `src/ribbon_ui.inc` |
| Onglet éditeur détaillé (Sampling) | `src/editor_ui.inc` |
| Choix du pattern/bloc en cours d'édition | `src/workspace_ui.inc` |
| Fichiers : projets, kits, export WAV, menu FILE | `src/app_project.inc` |
| Décodage MIDI et liaisons des écrans (commun app + VST3) | `src/control_surface.hpp` |
| Plug-in VST3 | `src/vst3.cpp`, `src/host_audio.cpp` |

### Tests

| Test | Fichier | Où il tourne |
|---|---|---|
| Moteur audio, séquenceur, sauvegarde | `tests/engine_test.cpp` | partout (`ctest`) |
| Décodage MIDI, boutons, liaisons des écrans | `tests/control_surface_test.cpp` | partout (`ctest`) |
| Interface Windows (clics, Maschine, LPD8, Browser…) | `src/app_smoke_tests.inc` | Windows (`KickLab.exe --smoke-test`) |
| Plug-in VST3 | `tests/vst3_host_test.cpp` | Windows |

Pour une correction de l'interface ou du MIDI, ajouter le test dans
`tests/control_surface_test.cpp` si la logique est dans `control_surface.hpp`, sinon un
`smokeTest…` dans `src/app_smoke_tests.inc`.

## 4. Versions et publication

- Numérotation : 1.x = version stable déclarée par le propriétaire. Le troisième chiffre
  (1.1.12 → 1.1.13) pour une correction ou un ajout ; le chiffre du milieu seulement pour un
  changement du moteur. Ne jamais changer de version majeure de soi-même.
- Pour publier : mettre à jour la version dans `experiments/kicklab/source/CMakeLists.txt`,
  ajouter `docs/releases/<version>.md` en français et en anglais, puis lancer le workflow
  « KICK Lab official Windows release ».
- Les téléchargements se font par les Releases GitHub (zip numérotés), pas par les artefacts
  Actions.
