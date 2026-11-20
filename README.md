# LoudMix — NINE HANDS | DSP

Meter de sonie VST3 (Windows et macOS) pour mixer et masteriser dans Reaper : LUFS intégré, court terme et momentané (EBU R128 / ITU-R BS.1770-4), LRA, true peak, PLR, historique comparé à la cible, analyseur de spectre mid / side et section stéréo (vectorscope, corrélation). Le son traverse le plugin sans aucune modification.

<p align="center">
  <a href="https://github.com/Nine-Hands-Dsp/MMix/releases/latest/download/LoudMix-VST3-Windows.zip"><img alt="Télécharger pour Windows" src="https://img.shields.io/badge/%E2%AC%87%20T%C3%A9l%C3%A9charger-Windows-0078D6?style=for-the-badge"></a>
  <a href="https://github.com/Nine-Hands-Dsp/MMix/releases/latest/download/LoudMix-VST3-macOS.zip"><img alt="Télécharger pour macOS" src="https://img.shields.io/badge/%E2%AC%87%20T%C3%A9l%C3%A9charger-macOS-111111?style=for-the-badge&logo=apple&logoColor=white"></a>
  <br>
  <a href="https://github.com/Nine-Hands-Dsp/MMix/releases/latest/download/LoudMix-Notice.pdf"><img alt="Télécharger la notice (PDF)" src="https://img.shields.io/badge/%F0%9F%93%96%20Notice-PDF-919496?style=for-the-badge"></a>
  <br>
  <a href="https://github.com/Nine-Hands-Dsp/MMix/releases/latest"><img alt="Dernière version" src="https://img.shields.io/github/v/release/Nine-Hands-Dsp/MMix?label=derni%C3%A8re%20version&color=34d399"></a>
</p>

## Fonctions

- **Sonie** (EBU R128 / ITU-R BS.1770-4) : intégrée, court terme (3 s) et momentanée (400 ms), avec leurs maxima. Calcul exact sur tous les blocs mesurés (jusqu'à 12 heures), sans histogramme ni arrondi.
- **LRA** (EBU Tech 3342) et **PLR**.
- **True peak** par canal, en **haute précision** (interpolateur 8x de 512 coefficients + affinage parabolique : erreur < 0,001 dB jusqu'à 20 kHz) ou en mode **ITU-R BS.1770-4** (4x) pour retrouver le chiffre des outils conformes à la norme.
- **10 cibles** : Spotify / Tidal, Apple Music, YouTube, Amazon Music, Deezer, SoundCloud, Podcast, CD / Club, EBU R128, ATSC A/85. Couleurs selon l'écart à la cible : vert à ±1 LU, orange jusqu'à +3 LU, rouge au-delà.
- **Historique** de 10 s à 5 min (50 points par seconde) : court terme, momentané, intégrée, zone de la cible, dépassements du true peak ; FREEZE.
- **Barres** : true peak gauche / droite, momentané et court terme.
- **Spectre** : mid et side, maintien des crêtes.
- **Stéréo** : vectorscope à zoom automatique, corrélation, équilibre, rapport side / mid, état de compatibilité mono.
- **Transport de Reaper** : mesure en pause quand la lecture est arrêtée, remise à zéro au départ de la lecture en option.
- **Pilotage** : MIDI Learn sur Target, Freeze, Reset, Pause When Stopped et Reset On Play (aucun CC par défaut), fenêtre de 60 à 150 %, réglage Glow.

## Précision

Vérifiée avec les signaux de test officiels de l'EBU, à 44,1, 48 et 96 kHz (`tools/render`) :

| Test | Attendu | Mesuré |
|---|---|---|
| Tech 3341 cas 1 à 5 (intégrée) | −23,0 / −33,0 LUFS ± 0,1 | écart maximal 0,02 LU |
| Tech 3342 cas 1 à 4 (LRA) | 10 / 5 / 20 / 15 LU ± 1 | 10,0 / 5,0 / 20,0 / 15,0 |
| True peak haute précision (sinus 50 Hz à 20 kHz, 44,1 / 48 / 96 kHz) | 0,0 dBTP | erreur < 0,001 dB (ITU 4x : jusqu'à 0,29 dB) |
| fs / 50 non entier (11 025, 37 800 Hz) | −23,0 ± 0,1 | −22,95 / −22,99 |
| Pause à −10 dBFS entre deux passages à −23 dBFS | −23,0 | −22,99 |
| Sortie audio | identique à l'entrée | écart 0 (bit à bit) |

## Installation

Les boutons ci-dessus téléchargent toujours la dernière version.

- **Windows** : décompresser et copier `LoudMix.vst3` dans `C:\Program Files\Common Files\VST3`.
- **macOS** : décompresser et copier `LoudMix.vst3` dans `~/Library/Audio/Plug-Ins/VST3` (le plugin est signé ad hoc ; au premier lancement, autoriser si besoin dans Réglages Système > Confidentialité et sécurité).

Dans Reaper, le plugin apparaît sous le nom **LoudMix (NINE HANDS | DSP)**. Placez-le en dernier sur le bus master.

## Compilation

JUCE 8.0.15 (récupéré par CMake) :

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

`tools/render` compile le plugin sous Linux, passe les tests EBU Tech 3341 / 3342 et de true peak, vérifie que le son ressort intact et exporte les captures de la notice (`tools/manual.py`).

## Historique

| Version | Changements |
|---|---|
| 1.1.1 | Menu Plugin size : sous-menu « Default size » pour choisir la taille d'ouverture des nouvelles fenêtres (60 / 75 / 100 %, commune à toutes les instances) ; ligne d'état sans scintillement (son opacité oscillait entre 100 et 89 % à chaque image) ; chiffres à chasse fixe, le texte ne bouge plus quand une valeur change. |
| 1.1.0 | True peak haute précision (8x, 512 coefficients, < 0,001 dB) par défaut, mode ITU-R BS.1770-4 au choix ; limites de fenêtre exactes à toute fréquence d'échantillonnage ; reprise propre après une pause du transport ; corrélation juste avec un canal muet ; envoi des données à l'interface par blocs ; historique vidé à l'ouverture de la fenêtre. |
| 1.0.0 | Première version. |
