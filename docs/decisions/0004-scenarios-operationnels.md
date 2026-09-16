# ADR 0004 — Permettre plusieurs scénarios opérationnels

- État : Acceptée
- Date : 2026-09-16

## Contexte

Un même système peut être évalué pour plusieurs déroulements d'activité ou phases de mission. Une chronologie unique ne permet pas de comparer ces usages sans remplacer les données précédentes.

## Décision

Un projet contient une collection ordonnée de scénarios opérationnels. Chaque scénario possède un identifiant stable, un nom, sa propre chronologie et son propre facteur de marge.

Les modes restent partagés au niveau du projet et peuvent être référencés par plusieurs scénarios.

## Conséquences

- Les durées et énergies sont calculées et affichées par scénario.
- La suppression d'un mode référencé doit être refusée ou accompagnée d'une modification explicite des scénarios concernés.
- La persistance stocke les scénarios comme une collection et non comme une chronologie unique.

