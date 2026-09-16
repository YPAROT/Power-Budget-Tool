# ADR 0001 — Repartir sur une V2 indépendante

- État : Acceptée
- Date : 2026-09-16

## Contexte

La V1 mélange modèle électrique, objets graphiques, orchestration et persistance. Son schéma provient de LTspice et son fichier `.pbp` dépend de handles d'exécution et de `QSettings`.

## Décision

La V2 est créée dans un nouveau dossier et possède son propre modèle ainsi qu'un nouveau format de projet. La compatibilité et la migration des `.pbp` ne font pas partie du périmètre.

La V1 sert uniquement à retrouver les intentions fonctionnelles et à préparer des scénarios de référence.

## Conséquences

- Aucun compromis architectural n'est imposé par les classes de la V1.
- Une logique ancienne n'est reprise qu'après validation par les règles et tests V2.
- Les anciens projets doivent être recréés manuellement, sauf décision future contraire.

