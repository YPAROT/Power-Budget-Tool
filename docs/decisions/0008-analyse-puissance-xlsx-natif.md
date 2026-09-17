# 0008 — Analyse multi-courbes et export XLSX natif

État : Acceptée

## Contexte

La courbe intégrée à la timeline confondait la borne automatique de l'axe avec une limite et ne permettait pas de comparer les sources, composants, conteneurs et rails. L'export doit produire un classeur Excel sans introduire une nouvelle dépendance de code.

## Décision

- La timeline compacte affiche uniquement les segments `mode + durée`.
- Une fenêtre non modale présente les séries sélectionnées à partir des résultats complets de chaque segment.
- Les violations de seuil sont des données structurées du résultat métier.
- Les préférences de visibilité et de couleur sont des données de présentation persistées par scénario.
- L'exporteur écrit un sous-ensemble XLSX minimal et standard : archive ZIP non compressée contenant les parties OOXML nécessaires, chaînes en ligne et cellules numériques.
- Aucune bibliothèque XLSX tierce n'est embarquée.

## Conséquences

Le classeur contient les feuilles `Résumé` et `Données` et s'ouvre dans les logiciels compatibles XLSX. Le sous-ensemble initial ne gère ni styles avancés, ni formules, ni image du graphe. Toute extension du format devra rester testée indépendamment de l'interface.
