# 0018 — Conserver les couches ODB++ et dériver le remplissage cuivre

## État

Acceptée.

## Contexte

Le rendu ODB++ initial distinguait les faces des composants, mais perdait la couche source des primitives cuivre. Cette simplification empêchait d'afficher les couches internes, les plans et les taux de cuivre nécessaires à la préparation des analyses thermiques.

## Décision

- Chaque primitive de rendu cuivre conserve le nom stable de sa couche ODB++.
- Le stackup conducteur reste stocké dans `BoardAttachment`, sans dépendance à Qt.
- Les couches conductrices sont numérotées dans l'ordre de matrice ODB++ et affichées sous la forme `Couche n — nom ODB++`. La première est externe Top, la dernière externe Bottom et les autres sont internes.
- Une seule couche conductrice est active à la fois. La couche active détermine l'orientation, les primitives cuivre et, pour une couche externe, la face des composants affichés.
- Une couche interne affiche le profil transparent et le cuivre uniquement. La vue dissipative, les composants, pads et repères y sont désactivés car ils n'ont pas de signification surfacique directe sur cette coupe.
- L'import polygonise les flashes, pistes, arcs, surfaces et symboles utilisateur, applique les polarités puis calcule une union vectorielle par couche, découpée par le profil réel de carte.
- Le taux global d'une couche est `surface cuivre reconnue dans le profil / surface réelle du profil`. Il n'utilise jamais le rectangle englobant comme dénominateur.
- Matériau, épaisseur et poids de cuivre proviennent uniquement de `matrix/stackup.xml`. Une correction manuelle peut les compléter ou les remplacer sans modifier l'archive ODB++.
- La couleur et l'opacité d'une couche sont des préférences de poste stockées par `QSettings`; elles ne modifient pas le projet.
- Le format projet passe en version mineure 14. Les anciennes cellules de grille ne sont pas conservées ; leur taux reste signalé comme estimation héritée jusqu'au réimport.

## Conséquences

La vue navigue couche par couche et affiche l'union cuivre sans superposition illisible. Les imports contenant une primitive inconnue restent visibles, mais le taux de la couche est marqué incomplet et le nom du symbole manquant est présenté dans les avertissements. Le calcul ne dépend plus d'une résolution de grille.
