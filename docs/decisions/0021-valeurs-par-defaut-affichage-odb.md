<!-- SPDX-FileCopyrightText: 2026 Yann Parot -->
<!-- SPDX-License-Identifier: LGPL-3.0-or-later -->
<!-- Developed with generative AI assistance; see NOTICE.md. -->

# ADR 0021 — Valeurs par défaut de l’affichage ODB++

## État

Acceptée.

| Nº | Paramètre | Valeur | État |
|---|---|---|---|
| 1 | Vue à l’ouverture | Vue physique. | Validé |
| 2 | Carte à l’ouverture | Carte du bloc depuis lequel la fenêtre est ouverte. Sans bloc de contexte, première carte du projet. | Validé |
| 3 | Première face et première couche | Face Top, composants montés côté Top et couche cuivre externe Top active. La face Bottom affiche les composants montés côté Bottom et utilise la couche cuivre externe Bottom. | Validé |
| 4 | Cadrage à la première ouverture ou au changement de carte | Ajuster la vue à la carte entière. | Validé |
| 5 | Cadrage au changement de couche, de face ou de vue sur une même carte | Conserver le zoom et la zone observée. | Validé |
| 6 | Analyse dissipative | Nominal à la première ouverture, puis conserver le mode choisi tant que la fenêtre reste ouverte. | Validé |
| 7 | Composants visibles | Composants inclus dans la configuration de la carte, sur la face active. Les couches internes masquent les composants. | Validé |
| 8 | Contours des boîtiers | Contours natifs ODB++ affichés dans les deux vues. | Validé |
| 9 | Repères des composants | Affichés dans les deux vues. | Validé |
| 10 | Cuivre en vue physique | Afficher uniquement la couche active. | Validé |
| 11 | Cuivre en vue dissipative | Masqué par défaut pour laisser visibles les couleurs de la heatmap. | Validé |
| 12 | Opacité initiale du cuivre | 100 %. Le rendu a été validé dans Qt Creator. La valeur de 45 % provenait du commit `d4fc4e3` et n’avait pas de justification documentée. | Validé |
| 13 | Perçages et vias sur la carte | Affichés par défaut dans les deux vues. | Validé |
| 14 | Seuil de diamètre des perçages et vias | 0 mm. Tous les diamètres sont affichés. | Validé |
| 15 | Fond de la vue carte | Blanc `#FFFFFF`. | Validé |
| 16 | Substrat | Vert foncé `#153C33` en vue physique. En vue dissipative, la heatmap détermine sa couleur. | Validé |
| 17 | Couleur du cuivre | Doré `#D99B00`, repris de PowerBudgetTool. | Validé |
| 18 | Surlignage de la sélection | Vert `#00C878`, repris du remplissage de sélection de la vue physique PowerBudgetTool. Le SDK applique cette couleur au contour, au repère et au marqueur de sélection. | Validé |
| 19 | Sélection à l’ouverture ou au changement de carte | Aucune sélection, sauf lorsqu’une action d’ouverture désigne explicitement un composant. | Validé |
| 20 | Variante de stackup à l’ouverture | Reprendre la variante enregistrée pour la carte, y compris « Aucun stackup ODB++ ». | Validé |
| 21 | Édition de la table des couches à l’ouverture | Table verrouillée, coupe visible. | Validé |
| 22 | Corrections de matériau et d’épaisseur | L’aperçu affiche les valeurs effectives, y compris les corrections en cours d’édition. | Validé |
| 23 | Traversées de perçage dans la coupe | Afficher les traversées connues dès que l’archive est chargée. | Validé |
| 24 | Taux de cuivre dans la coupe | À l’ouverture de la carte, préparer les taux de toutes les couches conductrices du step actif. Réutiliser le cache valide et calculer les taux manquants en arrière-plan. La carte reste utilisable et la coupe affiche les taux complets au fur et à mesure. | Validé |
| 25 | Surlignage des nets | Aucun net surligné à l’ouverture. PowerBudgetTool ne propose aucune commande de surlignage des nets. | Validé |

## Validation de l’opacité du cuivre

La comparaison envisagée incluait 30 %, 45 %, 60 % et 100 % en vue physique. L’utilisateur a testé le rendu à 100 % dans Qt Creator et confirmé que cette opacité lui convenait. Cette validation fixe la valeur par défaut à 100 %.
