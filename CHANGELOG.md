# LoudMix - historique des modifications

## 1.3.1 (25 déc. 2026)
- Une taille de fenêtre changée à la main (menu Plugin Size ou coin tiré à la souris) vaut tant que la session est ouverte, même si la fenêtre est fermée puis rouverte. Elle n'est plus enregistrée : à la réouverture du projet, la fenêtre est à la taille par défaut.

## 1.3.0 (25 déc. 2026)
- La fenêtre s'ouvre tout de suite à la bonne taille : la taille par défaut choisie, jamais une autre avant.
- Une taille changée dans une fenêtre (menu Plugin Size ou coin tiré à la souris) est gardée, à la taille exacte, et enregistrée avec le projet.
- Default Size : une taille par défaut pour ce plugin (This Plugin) ou pour tous les plugins NINE HANDS | DSP (All My Plugins). Le dernier choix gagne : il s'applique à toutes les fenêtres, dans tous les projets.
- Un preset rappelé ou une annulation ne change jamais la taille d'une fenêtre.

## 1.2.1 (25 déc. 2026)
- Barre de presets : les flèches ◀ ▶ restent toujours affichées, même pendant un réglage, et un clic agit aussi à ce moment-là.
- Le menu des presets s'ouvre centré sur la barre.
- L'écran des presets n'est plus jamais vide.
- Taille par défaut de la fenêtre : elle est gardée dans tous les cas (projet rouvert, chaîne ou preset rappelé), et les fenêtres déjà ouvertes la suivent.
- Changer de cible affiche directement son nom.
- Menus communs avec une majuscule à chaque mot.

## 1.2.0 (25 déc. 2026)
- Maximums momentané et court terme exacts, même sur des sons très courts (ils pouvaient être sous-estimés de plus de 0,5 dB).
- True peak conforme à la norme EBU par défaut ; le mode haute précision reste au choix (clic droit > True Peak) et l'en-tête indique quand on sort du mode EBU.
- Unité LU (0 LU = cible) en plus des LUFS : bouton LU au-dessus de l'historique ou clic droit > Units.
- Nouvelle échelle EBU +18 (clic droit > Display Range).
- Nouveau tableau PLATFORMS : gain appliqué à la lecture par les principales plateformes de streaming, crête après normalisation et résultat pour chacune.
- PSR (marge dynamique des 3 dernières secondes) affiché sous le PLR.
- Durée de la mesure affichée au-dessus de l'historique.
- LRA indiqué « Stabilizing » pendant la première minute de mesure.
- True peak en rouge dès -2 dBTP quand le morceau est plus fort que la cible de streaming qui le recommande.
- Clic droit > Copy Measurements : copie toutes les mesures dans le presse-papiers.
- Ligne d'état : elle remplace aussitôt le nom de la cible, sans fondu croisé.
- Barres de niveau sans à-coups entre deux paquets audio de REAPER.
- Interface sans cadres autour des boutons et des zones ; menus avec une majuscule à chaque mot.
- Interface plus légère pour le processeur (vectorscope et panneau des valeurs redessinés seulement quand ils changent).

## 1.1.3 (20 déc. 2026)
- Nom de fabricant « Nine Hands DSP » au lieu de « NINE HANDS | DSP » : REAPER range désormais le plugin dans le dossier « Nine Hands DSP » (il coupait l'ancien nom au « | » et affichait « NINE HANDS »). Les projets existants retrouvent le plugin normalement.

## 1.1.2 (18 déc. 2026)
- Repris du NAS : à chaque ouverture d'un projet, d'une chaîne ou d'un preset, la fenêtre s'ouvre à la taille par défaut choisie ; une taille choisie pour une seule fenêtre reste valable jusqu'à la fermeture de REAPER.

## 1.1.1 (30 nov. 2026)
- Taille de la fenetre : a chaque ouverture d'un projet, d'une chaine ou d'un preset, la fenetre s'ouvre a la taille par defaut choisie (clic droit > Plugin size > Default size). Une taille choisie pour une seule fenetre reste valable jusqu'a la fermeture de REAPER.

