# ADR 0007 — Unifier les DC/DC et détailler les scénarios

- État : Acceptée

## Décision

Un unique `DcDcConverter` représente les rendements fixes et variables. Sa courbe contient au moins un point ; un seul point signifie que le rendement est constant.

Les conteneurs restent non électriques mais deviennent des entités éditoriales sélectionnables et parentables. Leurs seuils de dissipation appartiennent aux profils d'analyse.

Le calcul des scénarios expose un résultat détaillé par segment afin que la présentation trace la dissipation globale sans dupliquer les règles métier. `Unpowered` reste un état valide à puissance nulle, distinct de `Error` et de `Incomplete`.

## Conséquences

Le format JSON passe en version majeure 4 sans migration des formats de développement précédents. La timeline peut afficher puissance, dissipation, énergie, seuils et diagnostics à partir d'un seul résultat déterministe.
