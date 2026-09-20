# 0016 — Espace de travail multi-fenêtres et navigation graphique

État : Acceptée

## Contexte

Le schéma, l'édition détaillée des scénarios et l'analyse multi-courbes ont des besoins d'espace et de navigation différents. Leur regroupement dans des docks rendait la scène trop étroite et un dock fermé ne pouvait pas toujours être retrouvé.

## Décision

- La fenêtre principale conserve le schéma, les modes, les propriétés, les conteneurs et le profil du mode courant.
- L'éditeur de scénarios et l'analyse de puissance sont deux fenêtres non modales uniques, rattachées à la session du projet.
- Les docks et fenêtres sont tous accessibles par le menu `Affichage`.
- Géométries, docks, séparateurs et colonnes sont des préférences globales stockées dans `QSettings`, jamais dans le projet.
- Le schéma utilise un zoom XY. Les timelines utilisent uniquement un zoom X ; leur axe Y reste déterminé par les données visibles.
- Le bouton central ou `Espace + glissement gauche` déplace les vues sans entrer en conflit avec les gestes d'édition électrique.

## Conséquences

Les fenêtres auxiliaires partagent le même `ProjectService` et le même historique undo/redo. Elles conservent leurs sélections de session, mais aucun identifiant métier actif n'est persisté globalement. Une option permet de rétablir la disposition par défaut sans toucher aux projets récents.
