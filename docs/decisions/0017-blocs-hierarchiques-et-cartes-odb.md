# ADR 0017 — Blocs hiérarchiques et cartes ODB++

- État : Acceptée

## Décision

Les blocs hiérarchiques sont distincts des conteneurs. Un bloc délimite un sous-schéma, possède des ports publiés depuis ses rails internes et peut contenir des blocs enfants. Les modes restent globaux et le calcul conserve les résultats de toutes les entités tout en produisant Pin, Pout et pertes à chaque frontière de bloc.

Un bloc peut porter une carte physique ODB++, mais deux blocs d'une même branche ne peuvent pas chacun porter une carte. L'import ODB++ est réimplémenté indépendamment du code GPL de GenericDCL. Toutes les références sont conservées ; les objets suspects reçoivent une catégorie proposée puis peuvent être masqués de manière réversible.

La vue de carte n'affiche que les références marquées « Affiché ». L'association à un composant du power budget est manuelle, un-à-un, réservée aux références électriques affichées et aux composants de la branche du bloc. Masquer ou reclasser une référence non électrique supprime son association dans la même commande. Le réimport rapproche les références par désignateur normalisé et conserve les réglages encore valides.

La promotion d'un conteneur en bloc est une conversion atomique : le conteneur source est supprimé, ses sous-conteneurs sont conservés dans le bloc et les rails traversants sont publiés automatiquement comme ports dirigés. Les modifications ultérieures du contenu ne suppriment pas silencieusement les ports ; une synchronisation explicite réconcilie la frontière.

La géométrie thermique normalisée conserve le contour, les composants, l'ordre des couches conductrices, leurs propriétés physiques optionnelles et une grille recalculable de taux de cuivre au pas de 1 mm par défaut. Aucune propriété manquante n'est inventée.

## Conséquences

Le format JSON passe en version mineure 4.7. Les projets 4.6 restent chargeables comme projets sans bloc. Les résultats, instantanés et séries d'analyse acceptent désormais les blocs. Le format d'export vers un solveur thermique reste volontairement non défini.
