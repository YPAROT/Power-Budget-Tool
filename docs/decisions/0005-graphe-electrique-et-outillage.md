# ADR 0005 — Graphe électrique et outillage initial

- État : Acceptée
- Date : 2026-09-16

## Décision

Le schéma est unifilaire avec retour commun implicite. Des rails explicites relient au plus un producteur à plusieurs consommateurs. Le producteur impose une tension signée ; les calculs utilisent les modules. Les composants non alimentés produisent zéro sans warning.

La V2 utilise C++20, CMake 3.25, Qt 6.8 minimum, Qt Widgets/Graphics View et Qt Test. Le développement Windows initial utilise MinGW, tout en conservant un code portable.

Les fichiers projet sont des JSON `.pbt.json` versionnés, écrits atomiquement.

