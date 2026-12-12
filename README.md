# KICK Lab

**Sampler, boîte à rythmes et séquenceur pour Windows · ANKS Labs**

**Sampler, drum machine and sequencer for Windows · ANKS Labs**

[![Dernière version / Latest release](https://img.shields.io/github/v/release/olivershadd-star/KICK?label=KICK%20Lab&color=127f81)](https://github.com/olivershadd-star/KICK/releases/latest)

[**Windows portable**](https://github.com/olivershadd-star/KICK/releases/latest/download/KICK-Windows-x64.zip) · [**VST3 Windows x64**](https://github.com/olivershadd-star/KICK/releases/latest/download/KICK-VST3-Windows-x64.zip) · [**Guide PDF FR–EN**](https://github.com/olivershadd-star/KICK/releases/latest/download/KICK-Guide-FR-EN.pdf) · [Toutes les versions / All releases](https://github.com/olivershadd-star/KICK/releases)

![Capture du build officiel KICK Lab, avec les écrans du Browser et de l’édition de pad, les seize pads et la colonne de macros](docs/media/kick-surface.png)

[Français](#français) · [English](#english) · [Contrôleurs / Controllers](#contrôleurs--controllers) · [Compiler / Build](#compiler--build)

<!-- release-summary:start -->
## Version 1.1.3

### Français

- KICK libère la surface MIDI précédente avant de basculer entre les ports **Maschine+ MIDI** et **Maschine+ Virtual**. Si le pilote refuse le mode de réception habituel, KICK essaie la livraison MIDI par la fenêtre Windows. Les erreurs indiquent le port, l’étape et le code WinMM.
- Un ancien profil portable vide ne masque plus un profil renseigné dans AppData. La réception MIDI et la fermeture du logiciel ne réécrivent plus les mappings. Les nouveaux enregistrements conservent une copie `.bak` des assignations précédentes.
- **SETTINGS → Récupérer les profils MIDI** recherche les profils manquants de Maschine+ et LPD8 dans les sauvegardes, les anciens dossiers KICK et la Corbeille de l’utilisateur. Le message indique les fichiers retrouvés.

### English

- KICK releases the previous surface before switching between **Maschine+ MIDI** and **Maschine+ Virtual**. If the driver rejects standard MIDI callbacks, KICK tries WinMM window-message delivery. Errors include the port, the failing stage and the WinMM code.
- A legacy empty portable profile can no longer hide a populated AppData profile. Receiving MIDI and closing KICK do not rewrite mappings. Saving keeps a `.bak` copy of the previous assignments.
- **SETTINGS → Récupérer les profils MIDI** searches for missing Maschine+ and LPD8 profiles in backups, older KICK folders and the current user's Recycle Bin. The result shows the files it found.
<!-- release-summary:end -->

## Français

KICK Lab est un portage Windows indépendant fondé sur les sources publiées de **Behringer KICK (Music Tribe)**. Le projet a progressé du moteur AudIO aux pads jouables, à l’édition des samples, au séquenceur et au VST3. Ce dépôt accueille les versions officielles d’ANKS Labs. L’historique des essais, des builds et des guides précédents reste dans le [dépôt de développement](https://github.com/olivershadd-star/Berhinger-Kick).

### Jouer en une minute

1. **Portable**. Extrais le ZIP dans un dossier où tu peux écrire. Lance `KickLab.exe` et garde le dossier `demo-kit` à côté. En **PAD MODE**, joue les seize pads avec le kit de démonstration.
2. **Séquenceur**. Ouvre **SÉQ** pour afficher la grille ou **STEP** pour éditer les seize pas d’une piste sur les pads. Place quatre kicks aux pas 1, 5, 9 et 13, puis lance **PLAY**. En **KEYBOARD** et **CHORDS**, joue les hauteurs et accords du Program sélectionné.
3. **Sons**. Ouvre **BROWSER**, sélectionne le pad de destination et double-clique sur un WAV. Les dossiers et sous-dossiers s’ouvrent aussi au double-clic. Ta banque portable vit dans `samples` à côté de l’exécutable. Le Browser peut aussi parcourir un dossier externe.
4. **Enregistrer**. **FILE** permet de sauvegarder un projet `.kicklab`, d’importer un projet source `.kickPrj` et d’exporter le pattern ou le Song en WAV. Les kits sauvegardent les sons des pads. Les projets et les Sets VST3 conservent les chemins vers les WAV.

### Copier un pad complet de A vers B

1. Ouvre **MENU → KICK → PAD MODE** si l’un des écrans affiche le mixeur ou les commandes de pattern. Clique sur **A**, puis sur le pad source.
2. À droite des pads, clique sur **COPY PAD**. Clique sur **B** et choisis le pad de destination. Si B porte l’indication **NEXT**, attends son activation à la fin de la boucle.
3. Clique sur **PASTE PAD**. Le son de destination est remplacé avec ses couches, sa découpe, son pitch, son enveloppe, son niveau, son panoramique et ses FX. Les pas de B restent en place. Si deux patterns partagent le même **Program**, ils utilisent le même kit et voient tous les deux ce changement.

### Utiliser le VST3 dans Ableton Live

Copie le dossier entier `KICK Lab.vst3` dans `C:\Program Files\Common Files\VST3` ou dans le dossier personnalisé VST3 de Live. Active ce dossier dans **Préférences → Plug-ins**, relance l’analyse et glisse KICK Lab sur une piste MIDI.

En **PAD MODE**, les notes MIDI **36–51** jouent les seize pads. **SETTINGS → Suivre le transport hôte** relie le pattern actif au tempo et au transport de Live. Décoche cette option pour jouer un **Song** depuis KICK. Le paramètre **Master** est automatisable. Pour retrouver les sons d’un Set, garde leurs fichiers WAV accessibles. La banque par défaut du VST3 se trouve dans `%LOCALAPPDATA%\KICKLab\samples`.

## English

KICK Lab is an independent Windows port based on the published **Behringer KICK (Music Tribe)** source. The project grew from the AudIO engine to playable pads, sample editing, sequencing and VST3. This repository hosts official ANKS Labs releases. Earlier builds, guides and development work are available in the [development archive](https://github.com/olivershadd-star/Berhinger-Kick).

### Play your first pattern

1. **Portable**. Extract the ZIP to a writable folder and run `KickLab.exe`. Keep `demo-kit` next to it. In **PAD MODE**, use the sixteen pads to play the bundled demo kit.
2. **Sequencer**. Choose **SÉQ** for the grid or **STEP** to edit sixteen steps of one track on the pads. Put kicks on steps 1, 5, 9 and 13, then press **PLAY**. **KEYBOARD** and **CHORDS** play pitches and chords on the selected Program.
3. **Sounds**. Open **BROWSER**, choose the destination pad and double-click a WAV. Double-click to enter folders and subfolders. The portable library uses the `samples` folder next to the executable. Browser can also open a folder elsewhere on your computer.
4. **Save**. Use **FILE** to save a `.kicklab` project, import a native `.kickPrj` or export a pattern or Song to WAV. Kits store pad sounds. Projects and VST3 sessions retain the paths to their WAV files.

### Copy a complete pad from A to B

1. Use **MENU → KICK → PAD MODE** if the displays are showing the mixer or pattern controls. Select **A** and the source pad.
2. Click **COPY PAD** to the right of the pads. Select **B** and the destination pad. If B shows **NEXT**, wait for the loop boundary.
3. Click **PASTE PAD** to replace the destination sound, including its layers, trim, pitch, envelopes, level, pan and effects. The notes in B remain in place. Patterns that share a **Program** also share its kit and reflect the edit together.

### Use the VST3 in Ableton Live

Copy the whole `KICK Lab.vst3` folder to `C:\Program Files\Common Files\VST3` or Live’s custom VST3 folder. Enable that folder in **Preferences → Plug-ins**, rescan, and drag KICK Lab onto a MIDI track.

In **PAD MODE**, MIDI notes **36–51** play the sixteen pads. **SETTINGS → Suivre le transport hôte** links the active pattern to Live’s transport and tempo. Clear it to run a **Song** from KICK. The host can automate **Master**. Keep the referenced WAV files available when reopening a Set. The VST3 library defaults to `%LOCALAPPDATA%\KICKLab\samples`.

## Contrôleurs / Controllers

![Schéma repéré de la façade. Les deux écrans et P1–P8 sont en haut. Les groupes et le transport sont à gauche, les pads et les raccourcis au centre droit, les macros et les groupes Akai à droite.](docs/media/kick-surface-map.svg)

| Contrôleur / Controller | Windows portable |
| --- | --- |
| **Maschine+** | **SHIFT + CHANNEL (MIDI)** active le mode MIDI. Dans **MIDI CONTROL**, sélectionne le port qui émet, souvent **Maschine+ Virtual**, puis apprends les pads, le 4D et les CC. <br> **SHIFT + CHANNEL (MIDI)** enters MIDI mode. In **MIDI CONTROL**, select the active port, often **Maschine+ Virtual**, then learn the pads, 4D encoder and CCs. |
| **Akai LPD8** | Ajoute le LPD8 dans **SETTINGS → Entrées MIDI / contrôleurs**. Ses huit pads sélectionnent **A–H** et ses huit potentiomètres pilotent **M1–M8**. Add the LPD8 as a separate MIDI input. Its pads select **A–H**, while its knobs control **M1–M8**. |
| **Akai MPK mini** | Choisis son entrée clavier pour jouer les notes de **KEYBOARD** ou d’un Program mélodique. Select it as the keyboard input to play **KEYBOARD** or a melodic Program. |
| **VST3** | Le DAW fournit l’entrée MIDI. Les notes MIDI et l’automation du Master sont disponibles dans l’hôte. The DAW supplies MIDI notes and Master automation. Full MIDI Learn for the hardware surface is available in the portable application. |

![Capture réelle du séquenceur KICK Lab en vue grille, avec le pattern de batterie affiché](docs/media/kick-sequencer.png)

## Compiler / Build

Le build utilise **CMake 3.25+** et **Visual Studio x64**. Use CMake 3.25+ and the Visual Studio x64 C++ toolchain. The VST3 build fetches the pinned Steinberg SDK.

```powershell
cmake -S . -B build -A x64 -DKICK_BUILD_VST3=ON
cmake --build build --config Release --target KickLab KickLabVST3 KickLab-Test KickLab-VST3-Host-Test validator
ctest --test-dir build -C Release --output-on-failure
```

| Dossier / Directory | Contenu / Contents |
| --- | --- |
| [`experiments/kicklab/source/`](experiments/kicklab/source/) | Moteur, surface Windows, VST3 et tests / Engine, Windows surface, VST3 and tests |
| [`upstream/`](upstream/) · [`port/`](port/) | Sources de référence et adaptations Windows / Reference sources and Windows adapters |
| [`docs/`](docs/) · [`docs/releases/`](docs/releases/) | Guides, schéma et notes bilingues par version / Guides, diagram and bilingual release notes |

Pour publier une version, mets à jour la version CMake et ajoute `docs/releases/<version>.md` en français et en anglais. Le workflow teste les deux builds, publie les archives et met à jour le résumé de ce README à partir des notes. To publish, update the CMake version and add bilingual release notes. The workflow tests both builds, publishes the downloads and refreshes the README summary. [Workflow de publication / Release workflow](.github/workflows/kicklab-release.yml)

Code sous **AGPL-3.0-or-later**. Source code is **AGPL-3.0-or-later**. [Licence](LICENSE) · [Notices tierces / Third-party notices](experiments/kicklab/NOTICES.txt)
