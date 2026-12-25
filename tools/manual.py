# LOUDMIX (NINE HANDS | DSP) - notice PDF en français, illustrée avec le rendu réel du plugin (tools/render).
# Usage : python3 tools/manual.py <dossier des captures (sortie de tools/render)> <fichier PDF de sortie>
import os, sys, re, subprocess
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.platypus import (BaseDocTemplate, PageTemplate, NextPageTemplate, Frame, Paragraph, Spacer, Image as RLImage,
                                Table, TableStyle, PageBreak, KeepTogether, CondPageBreak)
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHOTS = sys.argv[1]
OUT = sys.argv[2]
VERSION = re.search(r"project\(LoudMix VERSION ([0-9.]+)\)", open(os.path.join(ROOT, "CMakeLists.txt")).read()).group(1)
TMP = os.path.join(os.path.dirname(os.path.abspath(OUT)), "notice_tmp")
os.makedirs(TMP, exist_ok=True)

FONTS = os.path.join(ROOT, "fonts"); FONTS2 = os.path.join(ROOT, "tools", "fonts_notice")
for n, f, d in (("Pop", "Poppins-Regular", FONTS), ("PopL", "Poppins-Light", FONTS2), ("PopM", "Poppins-Medium", FONTS), ("PopB", "Poppins-Bold", FONTS),
                ("Title", "BarlowCondensed-ExtraBold", FONTS2)):
    pdfmetrics.registerFont(TTFont(n, os.path.join(d, f + ".ttf")))

ACC = colors.HexColor("#1FA97A"); ACC_L = colors.HexColor("#34D399")        # vert d'accent de LoudMix (thème Graphite)
DARK = colors.HexColor("#1A1C22"); GREY = colors.HexColor("#646B76"); LIGHT = colors.HexColor("#E8F7F0")
LOGO_PNG = os.path.join(TMP, "nine_hands_logo_blanc.png")
subprocess.run(["rsvg-convert", "-w", "1200", os.path.join(ROOT, "logo", "NineHandsLogoWhite.svg"), "-o", LOGO_PNG], check=True)

def shot(name): return Image.open(os.path.join(SHOTS, name)).convert("RGB")
src = shot("loudmix_overview.png")
k = src.width / 960.0                                  # repère de l'interface : 960 x 540 unités (taille 60 %)

# ---------- capture annotée ----------
src = shot("loudmix_overview.png")
marks = [(1, 352, 23), (2, 736, 23), (3, 906, 41), (4, 60, 140), (5, 590, 66), (6, 30, 330), (7, 940, 64), (8, 940, 120),
         (9, 940, 230), (10, 100, 378), (11, 300, 470), (12, 455, 378), (13, 607, 400), (14, 744, 420), (15, 940, 512)]
ann = src.copy(); dr = ImageDraw.Draw(ann)
fnt = ImageFont.truetype(os.path.join(FONTS, "Poppins-Bold.ttf"), 22)
for n, x, y in marks:
    cx, cy, r = x * k, y * k, 17
    dr.ellipse((cx - r, cy - r, cx + r, cy + r), fill=(255, 255, 255), outline=(31, 169, 122), width=4)
    dr.text((cx, cy + 1), str(n), font=fnt, fill=(12, 90, 62), anchor="mm")
annotated = os.path.join(TMP, "annotated.png"); ann.save(annotated)

def crop_u(im, box): return im.crop(tuple(int(v * k) for v in box))
bars = os.path.join(TMP, "bars.png")
a = crop_u(src, (350, 6, 610, 40)); b = crop_u(shot("loudmix_status.png"), (350, 6, 610, 40))
st_img = Image.new("RGB", (a.width, a.height * 2 + 12), (255, 255, 255)); st_img.paste(a, (0, 0)); st_img.paste(b, (0, a.height + 12)); st_img.save(bars)
histp = os.path.join(TMP, "hist.png"); crop_u(src, (10, 47, 760, 357)).save(histp)
readp = os.path.join(TMP, "read.png"); crop_u(src, (768, 47, 950, 357)).save(readp)
levp = os.path.join(TMP, "lev.png"); crop_u(src, (10, 365, 175, 530)).save(levp)
specp = os.path.join(TMP, "spec.png"); crop_u(src, (183, 365, 585, 530)).save(specp)
stp = os.path.join(TMP, "stereo.png"); crop_u(src, (593, 365, 950, 530)).save(stp)
pfp = os.path.join(TMP, "platforms.png"); crop_u(shot("loudmix_platforms.png"), (10, 47, 760, 357)).save(pfp)

# ---------- couverture : fenêtre détourée (coins arrondis) sur fond noir, reflet au sol, halo rouge très doux ----------
cutw, cuth = src.size
rmask = Image.new("L", src.size, 0); ImageDraw.Draw(rmask).rounded_rectangle((0, 0, cutw - 1, cuth - 1), radius=int(16 * k), fill=255)
cut = Image.new("RGBA", src.size, (0, 0, 0, 0)); cut.paste(src, (0, 0), rmask)
cw, ch = cut.size
pad = int(cw * 0.10)
canvas = Image.new("RGBA", (cw + 2 * pad, int(ch * 1.30) + pad), (0, 0, 0, 255))
yy, xx = np.mgrid[0:canvas.height, 0:canvas.width].astype(np.float64)
gcx, gcy = canvas.width / 2, pad + ch * 0.45
glow = np.exp(-(((xx - gcx) / (cw * 0.52)) ** 2 + ((yy - gcy) / (ch * 0.48)) ** 2)) * 34
edge = np.clip(np.minimum.reduce([xx, canvas.width - 1 - xx, yy, canvas.height - 1 - yy]) / (pad * 0.9), 0, 1)
glow *= edge ** 2
halo = np.dstack([glow * 0.20, glow * 0.83, glow * 0.60, np.full_like(glow, 255)]).astype(np.uint8)
canvas = Image.alpha_composite(canvas, Image.fromarray(halo, "RGBA"))
refl = cut.transpose(Image.FLIP_TOP_BOTTOM)
ra = np.array(refl).astype(np.float64)
fade = np.clip(1 - np.arange(refl.height) / (refl.height * 0.22), 0, 1) ** 1.6 * 0.22
ra[..., 3] *= fade[:, None]
canvas.alpha_composite(Image.fromarray(ra.astype(np.uint8), "RGBA"), (pad, pad + ch + 6))
canvas.alpha_composite(cut, (pad, pad))
canvas = canvas.crop((0, 0, canvas.width, pad + int(ch * 1.20)))
cover = os.path.join(TMP, "cover_cutout.png"); canvas.convert("RGB").save(cover)
COVER_PAD, COVER_CW, COVER_CH = pad, cw, ch

def img(path, width):
    im = Image.open(path); h = width * im.height / im.width
    return RLImage(path, width=width, height=h)

# ---------- styles ----------
st = {
    "h1": ParagraphStyle("h1", fontName="PopB", fontSize=20, leading=24, textColor=ACC, spaceAfter=8, spaceBefore=4, keepWithNext=1),
    "h2": ParagraphStyle("h2", fontName="PopM", fontSize=13, leading=17, textColor=DARK, spaceAfter=4, spaceBefore=10, keepWithNext=1),
    "p": ParagraphStyle("p", fontName="Pop", fontSize=9.6, leading=14, textColor=DARK, spaceAfter=5),
    "small": ParagraphStyle("small", fontName="Pop", fontSize=8.2, leading=11.5, textColor=GREY, spaceAfter=6),
    "cell": ParagraphStyle("cell", fontName="Pop", fontSize=8.4, leading=11, textColor=DARK),
    "cellb": ParagraphStyle("cellb", fontName="PopM", fontSize=8.4, leading=11, textColor=DARK),
}
def P(t, s="p"): return Paragraph(t, st[s])
def bullets(items): return [P("&bull;&nbsp;&nbsp;" + i) for i in items]
def table(rows, widths, header=True):
    data = [[P(c, "cellb" if (header and r == 0) else "cell") for c in row] for r, row in enumerate(rows)]
    t = Table(data, colWidths=widths, repeatRows=1 if header else 0)
    style = [("VALIGN", (0, 0), (-1, -1), "TOP"), ("LINEBELOW", (0, 0), (-1, -1), 0.3, colors.HexColor("#D5E6DE")),
             ("TOPPADDING", (0, 0), (-1, -1), 3), ("BOTTOMPADDING", (0, 0), (-1, -1), 3)]
    if header: style += [("BACKGROUND", (0, 0), (-1, 0), LIGHT), ("LINEBELOW", (0, 0), (-1, 0), 0.8, ACC)]
    t.setStyle(TableStyle(style)); return t

W = A4[0] - 36 * mm
f = [NextPageTemplate("p"), Spacer(1, 1), PageBreak()]

def side(text_paras, image, iw):
    t = Table([[text_paras, [img(image, iw)]]], colWidths=[W - iw - 4 * mm, iw + 4 * mm])
    t.setStyle(TableStyle([("VALIGN", (0, 0), (-1, -1), "TOP"), ("LEFTPADDING", (0, 0), (0, 0), 0)]))
    return t

# ---------- 1. Présentation ----------
f.append(P("1. Présentation", "h1"))
f += [P("<b>LoudMix</b> est un meter de sonie pour le mixage et le mastering dans Reaper. Il mesure ce que mesurent les plateformes de streaming et la diffusion : sonie intégrée, court terme et momentanée en LUFS, plage de sonie (LRA), true peak, PLR et PSR, selon la norme <b>EBU R128 / ITU-R BS.1770-5</b>."),
      P("Il ajoute ce qu'il faut pour mixer : un historique de la sonie comparé à la cible choisie, des barres de niveau, un analyseur de spectre (mid et side) et une section stéréo (vectorscope, corrélation, équilibre, compatibilité mono)."),
      P("Il suit le « mode EBU » (EBU Tech 3341) et reprend le thème Graphite de la famille QMix, CompMix, PreMix et LMix. <b>Le son traverse LoudMix sans aucune modification</b>, à l'échantillon près : on peut le laisser en permanence sur une piste ou sur le master.")]

# ---------- 2. Installation ----------
f.append(P("2. Installation", "h1"))
f.append(P("Windows", "h2"))
f.append(P("Téléchargez <b>LoudMix-VST3-Windows.zip</b>, décompressez-le et copiez le dossier <b>LoudMix.vst3</b> dans <b>C:\\Program Files\\Common Files\\VST3</b>."))
f.append(P("macOS", "h2"))
f.append(P("Téléchargez <b>LoudMix-VST3-macOS.zip</b>, décompressez-le et copiez <b>LoudMix.vst3</b> dans <b>~/Library/Audio/Plug-Ins/VST3</b> (binaire universel Apple Silicon et Intel). Le plugin est signé ad hoc : au premier lancement, autorisez-le si besoin dans Réglages Système &gt; Confidentialité et sécurité."))
f.append(P("Dans Reaper", "h2"))
f.append(P("Options &gt; Preferences &gt; Plug-ins &gt; VST : <b>Re-scan</b>. LoudMix apparaît sous le nom <b>LoudMix (NINE HANDS | DSP)</b>. Pour mesurer le mix complet, placez-le <b>en dernier sur le bus master</b>, après LMix s'il y en a un. Il accepte une piste mono ou stéréo et n'ajoute aucune latence."))
f.append(PageBreak())

# ---------- 3. Vue d'ensemble ----------
f.append(P("3. Vue d'ensemble", "h1"))
f.append(img(annotated, W)); f.append(Spacer(1, 3 * mm))
ov = [["N°", "Élément", "Rôle"],
      ["1", "Barre de cible", "Flèches : cible précédente / suivante ; clic sur le nom : liste des cibles. Devient la ligne d'état pendant un réglage."],
      ["2", "Norme et état", "EBU MODE · BS.1770-5 (ou TRUE PEAK 8X · NOT EBU MODE en haute précision), puis MEASURING (vert), PAUSED (transport arrêté) ou FROZEN (affichage figé)."],
      ["3", "RESET", "Remet toutes les mesures à zéro (section 10)."],
      ["4", "Historique", "Court terme (vert), momentané (gris), intégrée (blanc), cible en pointillés et zone de ±1 LU (section 5)."],
      ["5", "Boutons de l'historique", "PLATFORMS : normalisation des plateformes (section 6) ; LU : valeurs par rapport à la cible ; 10 s à 5 min : durée affichée ; FREEZE fige l'affichage. À gauche : durée de la mesure."],
      ["6", "Légende", "Rappel de la cible et des couleurs ; traits rouges en haut : dépassements du true peak."],
      ["7", "INTEGRATED", "Sonie intégrée depuis la remise à zéro, colorée selon l'écart à la cible."],
      ["8", "Écart à la cible", "Écart en LU et règle de −6 à +6 LU autour de la cible."],
      ["9", "Mesures", "SHORT-TERM et MOMENTARY (avec leur maximum), RANGE (LRA), TRUE PEAK (L et R), PLR et PSR. Un clic sur ce panneau remet tout à zéro."],
      ["10", "LEVELS", "True peak gauche / droite, momentané et court terme (section 7)."],
      ["11", "SPECTRUM", "Analyseur de spectre du mid et du side, maintien des crêtes (section 8)."],
      ["12", "M + S / MID / HOLD", "Affichage du mid et du side ou du mid seul ; HOLD : courbe de crêtes."],
      ["13", "Vectorscope", "Image stéréo : un son au centre est vertical, un son large s'étale (section 9)."],
      ["14", "Corrélation", "Corrélation de phase de −1 à +1, équilibre gauche / droite, rapport side / mid."],
      ["15", "État mono", "MONO COMPATIBLE, VERY WIDE / CHECK MONO ou PHASE PROBLEM / MONO LOSS."]]
f.append(table(ov, [9 * mm, 36 * mm, W - 45 * mm]))
f.append(PageBreak())

# ---------- 4. Mesures de sonie ----------
f.append(P("4. Les mesures de sonie", "h1"))
f.append(side([P("La sonie (en <b>LUFS</b>, Loudness Units relative to Full Scale) mesure le volume <i>perçu</i>, pas les crêtes. Le signal passe d'abord par le <b>filtre K</b> de la norme (il atténue le grave et relève l'aigu, comme l'oreille), puis l'énergie des deux canaux est additionnée."),
               P("Un écart de 1 LU correspond à 1 dB. Une piste mono est mesurée comme le prévoit la norme : un même signal mesure 3 LU de moins sur une seule voie que sur deux.")], readp, 50 * mm))
f.append(table([["Mesure", "Définition"],
                ["INTEGRATED", "Sonie de tout ce qui a été mesuré depuis la remise à zéro : moyenne des blocs de 400 ms (recouvrement 75 %), sans les blocs sous −70 LUFS ni ceux plus de 10 LU sous la moyenne (silences et passages très calmes). C'est la valeur que comparent les plateformes."],
                ["SHORT-TERM", "Sonie sur les 3 dernières secondes ; MAX : maximum depuis la remise à zéro."],
                ["MOMENTARY", "Sonie sur les 400 dernières millisecondes ; MAX : maximum depuis la remise à zéro."],
                ["RANGE (LRA)", "Plage de sonie (EBU Tech 3342) : écart entre les passages forts et faibles (centiles 10 et 95 du court terme, sans les passages plus de 20 LU sous la moyenne). Pop / rock masterisé : 4 à 8 LU ; film, classique : 15 LU et plus. Pendant la première minute, la valeur n'est pas encore stable : elle est grisée avec la mention STABILIZING."],
                ["TRUE PEAK", "Crête maximale, y compris entre les échantillons, avec le détail L et R. Rouge si elle dépasse le true peak de la cible (ou −2 dBTP sur la cible Spotify quand le morceau dépasse −14 LUFS, comme le recommande la plateforme). Deux modes (clic droit &gt; True Peak), voir ci-dessous."],
                ["PLR", "True peak moins sonie intégrée : la marge dynamique du morceau. Plus elle est petite, plus le master est écrasé (souvent 8 à 12 dB pour un master moderne)."],
                ["PSR", "Sous le PLR : true peak des 3 dernières secondes moins le court terme. La même marge, mais en direct : elle montre les passages les plus compressés."]],
               [28 * mm, W - 28 * mm]))
f.append(P("True peak : deux modes", "h2"))
f += bullets(["<b>ITU-R BS.1770 (4x, EBU Mode)</b> (par défaut) : le filtre officiel de la norme, celui des outils de mesure et des plateformes. Il respecte toutes les tolérances de la norme EBU (cas 15 à 19) ; il peut sous-estimer la vraie crête d'environ 0,3 dB dans l'aigu.",
              "<b>High Precision (8x, &lt; 0.001 dB)</b> : interpolateur 8x de 512 coefficients avec affinage de la crête. En régime établi, erreur inférieure à 0,001 dB de 50 Hz à 20 kHz (44,1, 48 et 96 kHz) : c'est la vraie crête du signal reconstruit, y compris la petite oscillation qui suit une attaque brusque. Comme cette oscillation le fait sortir de la tolérance de la norme, l'en-tête affiche alors NOT EBU MODE."])
f.append(P("Couleurs", "h2"))
f += bullets(["<b>Vert</b> : à ±1 LU de la cible.", "<b>Orange</b> : 1 à 3 LU au-dessus de la cible.", "<b>Rouge</b> : plus de 3 LU au-dessus.", "<b>Blanc</b> : en dessous de la cible."])
f.append(P("Les couleurs s'appliquent à INTEGRATED, à l'écart à la cible et à SHORT-TERM. Les valeurs « −.− » signifient que la mesure n'a pas encore assez de signal (400 ms pour le momentané, 3 s pour le court terme).", "small"))
f.append(KeepTogether([P("Précision vérifiée", "h2"), P("La sonie intégrée et le LRA sont calculés exactement sur tous les blocs mesurés (jusqu'à 12 heures), sans arrondi. LoudMix a été vérifié avec les signaux de test officiels de l'EBU, à 44,1, 48 et 96 kHz :"), table([["Signal de test", "Attendu", "Mesuré"],
                ["Tech 3341 cas 1 : sinus 1 kHz −23 dBFS (I, M, S)", "−23,0 ± 0,1", "−22,99 à −23,01"],
                ["Tech 3341 cas 2 : −33 dBFS", "−33,0 ± 0,1", "−32,99"],
                ["Tech 3341 cas 3 : −36 / −23 / −36 dBFS", "−23,0 ± 0,1", "−23,01"],
                ["Tech 3341 cas 4 : −72 / −36 / −23 / −36 / −72 dBFS", "−23,0 ± 0,1", "−23,01"],
                ["Tech 3341 cas 5 : −26 / −20 / −26 dBFS", "−23,0 ± 0,1", "−22,98"],
                ["Tech 3341 cas 9 et 12 : court terme / momentané constants", "−23,0 ± 0,1", "−22,99 / −22,96"],
                ["Tech 3341 cas 10, 11, 13, 14 : maxima court terme et momentané", "écart ≤ 0,1", "écart maximal 0,007"],
                ["Tech 3341 cas 15 à 19 : true peak (mode ITU)", "−6,0 / +3,0 (+0,2 / −0,4)", "−5,81 à −5,96 / +3,07"],
                ["Tech 3342 LRA cas 1 à 4", "10 / 5 / 20 / 15 LU ± 1", "10,0 / 5,0 / 20,0 / 15,0"],
                ["True peak haute précision : sinus de 50 Hz à 20 kHz, phases au hasard", "0,0 dBTP", "erreur &lt; 0,001 dB"],
                ["Fréquences dont fs / 50 n'est pas entier (11 025, 37 800 Hz)", "−23,0 ± 0,1", "−22,95 / −22,99"],
                ["Pause à −10 dBFS entre deux passages à −23 dBFS", "−23,0", "−22,99"],
                ["Son en sortie", "identique à l'entrée", "écart 0 (bit à bit)"]],
               [W - 70 * mm, 36 * mm, 34 * mm])]))

# ---------- 5. Historique ----------
f.append(P("5. Historique", "h1"))
f.append(img(histp, W)); f.append(Spacer(1, 2 * mm))
f += bullets(["<b>Court terme</b> (vert, avec halo) : la courbe à suivre pendant le mix.",
              "<b>Momentané</b> (gris) : les variations rapides, coup par coup.",
              "<b>Intégrée</b> (blanc) : la valeur intégrée au fil du temps ; elle se stabilise à mesure que le morceau avance.",
              "<b>Cible</b> : pointillés verts et zone de ±1 LU. Échelle de droite en LUFS (ou en LU, 0 = cible, avec le bouton LU) ; la valeur de la cible y est en vert.",
              "<b>Traits rouges</b> en haut : instants où le true peak dépasse celui de la cible.",
              "<b>Zones assombries</b> : moments où la mesure était en pause (transport arrêté, section 10).",
              "50 points par seconde. Durée : 10 s, 30 s, 1 min ou 5 min (boutons ou clic droit &gt; <b>History Length</b>). <b>FREEZE</b> fige l'historique, le spectre et le vectorscope ; les mesures continuent.",
              "À gauche du titre : <b>durée de la mesure</b> depuis la dernière remise à zéro (le temps en pause ne compte pas)."])
f.append(P("Unités : LUFS ou LU", "h2"))
f.append(P("Le bouton <b>LU</b> (ou clic droit &gt; <b>Units</b>) affiche les sonies par rapport à la cible : 0 LU = cible, +2 LU = 2 dB trop fort. C'est la lecture recommandée par la norme EBU, la plus parlante en mixage. Le true peak reste en dBTP."))
f.append(P("Échelle (clic droit &gt; Display Range)", "h2"))
f.append(table([["Choix", "Échelle"],
                ["EBU +9", "de 9 LU au-dessus à 18 LU sous la cible (échelle de la norme EBU) : plus de détail autour de la cible"],
                ["EBU +18", "de 18 LU au-dessus à 36 LU sous la cible (échelle de la norme EBU) : pour les contenus très dynamiques"],
                ["Wide (par défaut)", "de 9 LU au-dessus à 27 LU sous la cible, graduée tous les 3 LU"],
                ["0 To -60 LUFS", "échelle fixe de 0 à −60 LUFS"]],
               [56 * mm, W - 56 * mm]))

# ---------- 6. Cibles ----------
f.append(P("6. Cibles", "h1"))
f.append(P("La cible règle les couleurs, la zone de l'historique, l'écart affiché et la limite de true peak. Flèches de la barre de cible, clic sur son nom ou clic droit &gt; <b>Loudness target</b>. Elle est enregistrée avec le projet et automatisable (paramètre Target)."))
f.append(KeepTogether(table([["Cible", "Sonie", "True peak"],
                ["Spotify / Tidal (par défaut)", "−14 LUFS", "−1 dBTP"], ["Apple Music", "−16 LUFS", "−1 dBTP"], ["YouTube", "−14 LUFS", "−1 dBTP"],
                ["Amazon Music", "−14 LUFS", "−2 dBTP"], ["Deezer", "−15 LUFS", "−1 dBTP"], ["SoundCloud", "−14 LUFS", "−1 dBTP"],
                ["Podcast", "−16 LUFS", "−1 dBTP"], ["CD / Club", "−9 LUFS", "−0,3 dBTP"], ["EBU R128 (diffusion)", "−23 LUFS", "−1 dBTP"], ["ATSC A/85", "−24 LKFS", "−2 dBTP"]],
               [60 * mm, 40 * mm, 40 * mm])))
f.append(P("Les plateformes baissent les morceaux plus forts que leur cible : dépasser la cible ne rend pas le morceau plus fort à l'écoute, il perd seulement de la dynamique.", "small"))
f.append(CondPageBreak(110 * mm))
f.append(P("Normalisation des plateformes (PLATFORMS)", "h2"))
f.append(img(pfp, W)); f.append(Spacer(1, 2 * mm))
f += bullets(["Le bouton <b>PLATFORMS</b> (ou clic droit &gt; <b>Platform Normalization</b>) remplace l'historique par un tableau : pour chaque plateforme, sa cible, le <b>gain appliqué à la lecture</b> de votre morceau, la <b>crête après normalisation</b> et le résultat.",
              "Spotify et Apple Music remontent les morceaux trop faibles, mais sans dépasser −1 dBTP : le tableau indique alors « Limited By Peaks ». YouTube, Tidal, Amazon Music, Deezer et SoundCloud ne font que baisser. Spotify Loud (−11 LUFS) remonte avec un limiteur.",
              "Crête après normalisation en <b>rouge</b> : risque de distorsion après encodage (au-dessus de −1 dBTP, ou −2 dBTP sur Spotify pour un morceau plus fort que −14 LUFS).",
              "C'est une estimation d'après les règles publiées ou observées de chaque plateforme, calculée sur l'intégrée et le true peak mesurés depuis la remise à zéro."])

# ---------- 7. Niveaux ----------
f.append(CondPageBreak(60 * mm))
f.append(P("7. Barres de niveau (LEVELS)", "h1"))
f.append(side([P("<b>L / R</b> : true peak de chaque canal, de −60 à 0 dB, avec maintien de la crête pendant 1,5 s (trait blanc). Le trait rouge marque le true peak de la cible. Valeur maximale dessous."),
               P("<b>M / S</b> : sonie momentanée (gris) et court terme (vert), sur la même échelle. Le trait vert marque la cible. Valeur court terme dessous."),
               P("Un clic sur le panneau efface les maintiens.")], levp, 40 * mm))

# ---------- 8. Spectre ----------
f.append(P("8. Analyseur de spectre", "h1"))
f.append(img(specp, W * 0.85)); f.append(Spacer(1, 2 * mm))
f += bullets(["<b>Mid</b> (vert, rempli) : ce qui est commun aux deux canaux, le cœur du mix.",
              "<b>Side</b> (ligne orange) : ce qui diffère entre gauche et droite, l'information stéréo. Un side fort dans le grave est à surveiller (perte en mono, gravure vinyle).",
              "<b>M + S</b> / <b>MID</b> : affiche les deux courbes ou le mid seul. <b>HOLD</b> : courbe blanche des crêtes, qui redescend lentement. Un clic dans l'analyseur l'efface.",
              "20 Hz à 20 kHz, FFT de 8 192 points (fenêtre de Blackman-Harris), pente de 4,5 dB par octave comme QMix : un mix équilibré paraît à peu près plat."])

# ---------- 9. Stéréo ----------
f.append(P("9. Stéréo", "h1"))
f.append(img(stp, W * 0.85)); f.append(Spacer(1, 2 * mm))
f += bullets(["<b>Vectorscope</b> : chaque point est un échantillon tourné de 45°. Un son mono forme une ligne verticale (M), un son uniquement à gauche ou à droite part en diagonale (L, R), un son en opposition de phase s'étale à l'horizontale (+S / −S). Le zoom s'adapte tout seul au niveau.",
              "<b>CORRELATION</b> (moyenne sur 300 ms) : +1 = mono ; 0 = gauche et droite sans rapport ; sous 0 = opposition de phase, une partie du son disparaît en mono.",
              "<b>BALANCE</b> : écart d'énergie entre gauche et droite (L ou R, en dB). Orange au-delà de 1,5 dB.",
              "<b>SIDE / MID</b> : niveau du side par rapport au mid. MONO si le side est absent ; orange au-delà de −3 dB (image très large).",
              "<b>État mono</b> : MONO COMPATIBLE (corrélation au-dessus de 0,3), VERY WIDE / CHECK MONO (0 à 0,3), PHASE PROBLEM / MONO LOSS (sous 0)."])

# ---------- 10. Transport ----------
f.append(P("10. Remise à zéro et transport", "h1"))
f += bullets([
              "<b>RESET</b> (bouton rond en haut à droite, clic sur le panneau des mesures ou clic droit &gt; <b>Reset Meters</b>) : remet à zéro l'intégrée, le LRA, les maxima, le true peak, la durée, l'historique et les crêtes du spectre.",
              "<b>Pause When Transport Stopped</b> (clic droit, allumé par défaut) : quand la lecture de Reaper est arrêtée, l'intégrée, le LRA, les maxima et le true peak ne bougent plus ; le momentané, le court terme et les barres restent en direct (pratique en monitoring). Les zones en pause sont assombries dans l'historique et l'en-tête affiche PAUSED. À la reprise, les fenêtres de mesure repartent de zéro : rien de ce qui a été écouté transport arrêté n'entre dans l'intégrée.",
              "<b>Reset On Playback Start</b> (clic droit, coupé par défaut) : remet tout à zéro à chaque lancement de la lecture. Pratique pour mesurer un morceau entier à chaque passage.",
              "Pour mesurer un morceau : RESET, lancez la lecture depuis le début et laissez jouer jusqu'à la fin. L'intégrée finale est la valeur à comparer à la cible.",
              "<b>Copy Measurements</b> (clic droit) : copie dans le presse-papiers la durée, la cible, l'intégrée, le LRA, le true peak, le PLR et les maxima, prêts à coller dans un mail ou une note."])

# ---------- 11. MIDI ----------
f.append(P("11. MIDI et automation", "h1"))
f += bullets(["Paramètres automatisables : <b>Target</b>, <b>Freeze</b>, <b>Reset</b> (bouton momentané), <b>Pause When Stopped</b>, <b>Reset On Play</b>.",
              "<b>MIDI Learn</b> : clic droit sur la barre de cible, le bouton RESET ou FREEZE &gt; <b>MIDI Learn</b>, ou clic droit &gt; MIDI &gt; MIDI Learn: …, puis appuyez sur le footswitch ou bougez le contrôleur. Exemple : un footswitch de la Chocolate Plus sur Reset pour relancer la mesure sans toucher la souris.",
              "Aucun CC n'est assigné par défaut. <b>Clear MIDI</b> retire une assignation, <b>Clear All MIDI</b> les retire toutes. Les assignations sont sauvegardées avec le projet."])

# ---------- 12. Fenêtre ----------
f.append(P("12. Fenêtre et ligne d'état", "h1"))
wt = Table([[[P("La fenêtre s'ouvre à la taille par défaut (<b>60 %</b>) et ne peut pas être réduite en dessous. Clic droit &gt; <b>Plugin Size</b> : 60 %, 75 % ou 100 % pour cette fenêtre, ou <b>Default Size</b> pour toutes les nouvelles fenêtres ; le coin en bas à droite agrandit jusqu'à 150 % en gardant les proportions. Clic droit &gt; <b>Glow Intensity</b> : 25, 50, 75 ou 100 % pour l'intensité des halos."),
              P("La <b>barre de cible</b> et la <b>ligne d'état</b> partagent la même pastille : dès qu'un réglage change (souris, automation, MIDI), la ligne d'état prend aussitôt sa place (les deux textes ne se mélangent jamais), puis s'efface 2,5 s après. Un clic sur la pastille fait revenir la barre de cible tout de suite.")],
             [img(bars, 66 * mm), P("Au repos (barre de cible) et pendant un réglage (ligne d'état).", "small")]]], colWidths=[W - 70 * mm, 70 * mm])
wt.setStyle(TableStyle([("VALIGN", (0, 0), (-1, -1), "TOP"), ("LEFTPADDING", (0, 0), (0, 0), 0)]))
f.append(wt)
f.append(P("Le clic droit sur le fond de la fenêtre ouvre le menu principal : Loudness Target, Reset Meters, Freeze Display, Pause When Transport Stopped, Reset On Playback Start, Platform Normalization, Copy Measurements, Units, True Peak, Display Range, History Length, Analyzer, MIDI, Plugin Size, Glow Intensity.", "small"))

# ---------- 13. Conseils ----------
f.append(P("13. Conseils d'utilisation", "h1"))
f += bullets(["Pendant le mix, gardez LoudMix sur le master et surveillez surtout le <b>court terme</b> dans les passages les plus forts : s'il reste proche de la cible, le master final y arrivera sans écraser le mix.",
              "Au mastering, mettez LoudMix <b>après LMix</b> : il mesure exactement ce qui sortira. Réglez le gain de LMix jusqu'à ce que l'intégrée soit verte et que le true peak reste sous −1 dBTP.",
              "Un LRA sous 4 LU et un PLR sous 8 dB indiquent un master très compressé. En metal 7 ou 8 cordes, des valeurs plus basses sont courantes, mais vérifiez que les refrains ressortent encore.",
              "Vérifiez la <b>corrélation</b> et le <b>side</b> dans le grave : une basse ou une grosse caisse doit rester au centre (side faible sous 120 Hz).",
              "Avant d'exporter, ouvrez <b>PLATFORMS</b> : si toutes les lignes affichent « Turned Down » de plusieurs dB, le master est plus fort que nécessaire et perd de la dynamique pour rien.",
              "Pour comparer avec un morceau de référence, importez-le sur une piste, passez-le en solo et faites RESET : même cible, même mesure."])

# ---------- 14. Caractéristiques ----------
f.append(KeepTogether([P("14. Caractéristiques techniques", "h1"), table([
    ["Format", "VST3 (Windows 64 bits, macOS universel), mono ou stéréo, aucune latence"],
    ["Son", "inchangé, à l'échantillon près"],
    ["Sonie", "EBU R128 / ITU-R BS.1770-5 : filtre K, momentanée (400 ms), court terme (3 s), intégrée (blocs de 400 ms, recouvrement 75 %, seuils −70 LUFS et −10 LU), calcul exact jusqu'à 12 heures ; vérifiée avec les signaux EBU Tech 3341"],
    ["LRA", "EBU Tech 3342 : court terme toutes les 100 ms, seuils −70 LUFS et −20 LU, centiles 10 et 95"],
    ["True peak", "par canal ; ITU-R BS.1770 annexe 2 (4x, 48 coefficients, par défaut, mode EBU) ou haute précision (polyphase 8x de 512 coefficients et affinage parabolique, erreur &lt; 0,001 dB jusqu'à 20 kHz en régime établi)"],
    ["Historique", "50 points par seconde, 10 s à 5 min, 3 échelles"],
    ["Spectre", "FFT 8 192 points, Blackman-Harris, mid et side, pente 4,5 dB/oct, maintien des crêtes"],
    ["Stéréo", "vectorscope à zoom automatique, corrélation, équilibre et side / mid sur 300 ms"],
    ["Cibles", "10 cibles (Spotify, Apple Music, YouTube, Amazon, Deezer, SoundCloud, Podcast, CD / Club, EBU R128, ATSC A/85)"],
    ["Charge processeur", "environ 0,2 % d'un cœur en mode ITU, 1,2 % en haute précision (48 kHz, stéréo, mesure indicative)"],
    ["Mesure", "momentané et court terme recalculés toutes les 5 ms (maxima exacts), 50 points d'historique par seconde, intégrée et LRA calculées jusqu'à 12 heures"],
    ["Unités et échelles", "LUFS ou LU (0 = cible) ; échelles EBU +9, EBU +18, large et 0 à −60 LUFS"],
    ["MIDI", "MIDI Learn sur Target, Freeze, Reset, Pause When Stopped, Reset On Play ; aucun CC par défaut"],
    ["Fenêtre", "60 / 75 / 100 %, jusqu'à 150 %, jamais sous 60 % ; anti-gel sous Windows"]],
    [30 * mm, W - 30 * mm], header=False)]))

def deco(c, doc):
    c.saveState()
    c.setFillColor(DARK); c.rect(0, A4[1] - 6 * mm, A4[0], 6 * mm, stroke=0, fill=1)
    c.setFillColor(ACC); c.rect(0, A4[1] - 6.8 * mm, A4[0], 0.8 * mm, stroke=0, fill=1)
    c.setFont("Pop", 7.5); c.setFillColor(GREY)
    c.drawString(18 * mm, 10 * mm, "LoudMix (NINE HANDS | DSP) · v" + VERSION)
    c.drawRightString(A4[0] - 18 * mm, 10 * mm, str(doc.page))
    c.restoreState()

# ---- Couverture « minimale » (modèle 6) : gabarit fixe commun à toutes les notices ----
COVER_NAME = "LOUDMIX"; COVER_SUB = "Meter de sonie"
PEDAL_H, PEDAL_MAXW, PEDAL_TOP = 82 * mm, 115 * mm, 84 * mm
LANG_TOP = 18 * mm
NAME_TOP, NAME_PT = 194 * mm, 30
SUB_TOP, SUB_PT = 208 * mm, 10
LOGO_W, LOGO_BOTTOM = 38 * mm, 22 * mm
BAND_H = 3 * mm
def cover_bg(c, doc):
    c.saveState(); c.setFillColor(colors.black); c.rect(0, 0, A4[0], A4[1], stroke=0, fill=1)
    c.setFillColor(ACC); c.rect(0, 0, A4[0], BAND_H, stroke=0, fill=1)
    def line(text, top, font, size, cs, col):
        w = pdfmetrics.stringWidth(text, font, size) + cs * (len(text) - 1)
        t = c.beginText((A4[0] - w) / 2, A4[1] - top - size * 0.8); t.setFont(font, size); t.setCharSpace(cs)
        t.setFillColor(col); t.textOut(text); c.drawText(t)
    line("FRANÇAIS", LANG_TOP, "PopM", 8.5, 0, ACC_L)
    ci = Image.open(cover); iw, ih = ci.size
    kk = min(PEDAL_H / COVER_CH, PEDAL_MAXW / COVER_CW)
    dw, dh = iw * kk, ih * kk
    y0 = A4[1] - (PEDAL_TOP + (PEDAL_H - COVER_CH * kk) / 2) + COVER_PAD * kk
    c.drawImage(cover, (A4[0] - dw) / 2, y0 - dh, dw, dh)
    line(COVER_NAME, NAME_TOP - NAME_PT * 0.02, "Title", NAME_PT, NAME_PT * 0.5, colors.white)
    line(COVER_SUB, SUB_TOP, "Pop", SUB_PT, 1.5, colors.HexColor("#BDC4B8"))
    lw, lh = Image.open(LOGO_PNG).size
    c.drawImage(LOGO_PNG, (A4[0] - LOGO_W) / 2, LOGO_BOTTOM, LOGO_W, LOGO_W * lh / lw, mask="auto")
    c.restoreState()

doc = BaseDocTemplate(OUT, pagesize=A4, leftMargin=18 * mm, rightMargin=18 * mm, topMargin=16 * mm, bottomMargin=18 * mm,
                      title="LOUDMIX - Notice v" + VERSION, author="NINE HANDS | DSP")
doc.addPageTemplates([PageTemplate(id="cover", frames=[Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, id="fc")], onPage=cover_bg),
                      PageTemplate(id="p", frames=[Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, id="f")], onPage=deco)])
doc.build(f)
print(OUT)
