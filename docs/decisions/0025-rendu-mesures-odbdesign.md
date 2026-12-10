<!-- SPDX-FileCopyrightText: 2026 Yann Parot -->
<!-- SPDX-License-Identifier: LGPL-3.0-or-later -->
<!-- Developed with generative AI assistance; see NOTICE.md. -->

# ADR 0025 — Rendu et mesures cuivre par ODBDesign

Étape 5 clôturée après validation des mesures ci-dessous.

## Décision

ODBDesign assure le rendu physique et dissipatif. La fenêtre affiche un diagnostic si la source ne peut être ouverte. La sélection, le cadrage, la recherche par repère et les associations restent gérés par PowerBudgetTool au moyen du widget et de la table.

La table et la coupe du stackup utilisent les mesures calculées en arrière-plan par ODBDesign. Une couche complète affiche son taux. Une couche incomplète affiche ses surfaces disponibles et un diagnostic dans la table. Le cache cuivre du SDK conserve ses entrées indépendantes du projet.

Le projet conserve les profils et contours nécessaires aux surfaces thermiques, les composants, les associations, les couches et le stackup. L’importeur conserve ces responsabilités. Les contours cuivre, les pistes graphiques et les mesures cuivre historiques sont ignorés à la lecture des .pbt existants et omis aux sauvegardes suivantes.

## Vérification

Sur la couche WIR16 de l’archive de test 0145-DMX, les deux moteurs mesurent un profil de 47 321,9 mm². L’ancien calcul trouve 11 782,1 mm² de cuivre et ODBDesign 11 852 mm². Les taux correspondants sont environ 24,90 % et 25,05 %. Le SDK devient la source commune des mesures affichées.

La table emploie les repères du projet, qui peuvent être générés pour les repères génériques ODB++. La correspondance avec le SDK reproduit la normalisation à l’import dans l’ordre Top puis Bottom. Elle distingue les placements par le step, la couche, le repère d’origine et la ligne source, y compris après réouverture.

## Vérification finale avec ODBDesign 0.2.3

Sur WIR16 de l’archive d’essai DEMUX, le taux complet est de 25,0454 % à froid et avec cache. Les SVG sont identiques. La préparation de la géométrie prend 308 ms à froid et 16 ms avec cache, avec un calcul à froid et aucun au second passage.

Un projet de charge de 136,2 Mio a été construit avec 24 copies de la carte DEMUX, dont les archives se distinguent par leur commentaire ZIP. La sauvegarde initiale prend 1,96 s. Trois écritures de sauvegarde automatique sur le chemin utilisé par l’application prennent 2,11 s, 2,04 s et 2,12 s. La récupération prend 3,07 s et restitue l’association de R400 et la correction de stackup à 0,043 mm. ODBDesign rouvre l’archive récupérée et retrouve ses 1 623 placements. Ces durées sont mesurées directement via le stockage projet, hors interaction Qt. Après cette mesure, l’écriture de l’autosave a été déplacée en arrière-plan conformément à l’ADR 0012.

## Ouverture et recalcul initial

Deux essais sur le même projet de 136,2 Mio ont été réalisés avec la fenêtre principale Qt en mode `offscreen`. L’ouverture lit et valide le conteneur et prépare les archives en arrière-plan. L’instantané du recalcul contient les données nécessaires à l’analyse électrique.

| Mesure | Résultat |
|---|---:|
| Retour à l’interface après lancement de l’ouverture | 12 à 16 ms |
| Durée totale d’ouverture | 3,00 à 3,12 s |
| Intervalle maximal entre événements Qt pendant l’ouverture | 58 à 66 ms |
| Intervalle maximal pendant le recalcul initial | 17 à 26 ms |
| Traitement d’une action programmée à 100 ms pendant l’ouverture | 96 à 97 ms |
| Traitement d’une action programmée à 100 ms pendant le recalcul | 105 à 110 ms |

Avant l’allègement de l’instantané, l’intervalle maximal pendant le recalcul initial était de 93 à 96 ms. La récupération a restitué l’association de R400, la correction de stackup à 0,043 mm et les 1 623 placements de la carte. Les six suites de tests Release passent.
