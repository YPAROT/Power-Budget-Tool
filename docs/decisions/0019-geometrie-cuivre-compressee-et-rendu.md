<!-- SPDX-FileCopyrightText: 2026 Yann Parot -->
<!-- SPDX-License-Identifier: LGPL-3.0-or-later -->
<!-- Developed with generative AI assistance; see NOTICE.md. -->

# ADR 0019 — Géométrie cuivre compressée et rendu borné

## Décision

Le format projet 4.15 stocke chaque union cuivre sous forme d’un blob indépendant. Les coordonnées sont quantifiées au micromètre, encodées par deltas ZigZag/varints puis compressées avec zlib via Qt. Les projets 4.14 sont migrés à la lecture depuis leurs tableaux JSON de points.

Les courbes ODB++ utilisent une tolérance de corde commune de 5 µm, avec 16 à 4096 segments par cercle complet. Les opérations Clipper2 utilisent des coordonnées entières au micromètre. Cercles, ellipses, rectangles arrondis, donuts et arcs suivent donc la même règle de précision.

La présentation décode la couche active et garde les chemins construits dans un cache LRU limité à 128 Mio. La clé inclut la carte, son empreinte source, la couche et l’orientation. Le cache est invalidé naturellement au réimport par le changement d’empreinte.

Les pads ne sont plus persistés ni affichés comme primitives séparées : ils sont déjà inclus dans l’union vectorielle du cuivre.

## Conséquences

- La taille JSON et la mémoire au chargement ne croissent plus comme une représentation textuelle de tous les sommets.
- La précision géométrique est homogène et explicitement bornée.
- Une couche ancienne reste compatible, mais son premier chargement effectue l’encodage de migration.
- La vue peut reconstruire un chemin lors d’un défaut de cache sans modifier les données métier.
