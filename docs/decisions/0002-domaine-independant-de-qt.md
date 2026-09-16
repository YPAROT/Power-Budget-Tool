# ADR 0002 — Séparer le domaine de Qt

- État : Acceptée
- Date : 2026-09-16

## Contexte

Dans la V1, les composants héritent d'objets graphiques. Les connexions électriques, la durée de vie et l'affichage sont donc étroitement liés.

## Décision

Le domaine V2 utilise C++20 et la bibliothèque standard sans dépendance à Qt. Qt 6 est réservé à la présentation, à l'application exécutable et, si pertinent, aux adaptateurs externes.

Les coordonnées et objets graphiques référencent le domaine par identifiants stables.

## Conséquences

- Le moteur peut être testé sans environnement graphique.
- L'éditeur ne devient pas la source de vérité du schéma.
- Des conversions explicites sont nécessaires aux frontières avec Qt et la persistance.

