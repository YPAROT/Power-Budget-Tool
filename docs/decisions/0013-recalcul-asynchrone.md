# 0013 — Recalcul asynchrone et résultats obsolètes

Statut : Acceptée

## Contexte

Le calcul nominal et celui de tous les scénarios étaient exécutés directement par le thread de l'interface. Toute modification du projet pouvait ainsi bloquer les interactions, et plusieurs modifications rapprochées provoquaient des recalculs inutiles.

## Décision

- Une modification demandant un recalcul déclenche une temporisation de 80 ms.
- Le calcul travaille hors du thread UI sur une copie immutable du projet et de la sélection de mode et de profil.
- La fenêtre principale calcule dans une même tâche le résultat nominal et les résultats détaillés de tous les scénarios.
- La fenêtre d'analyse calcule tous les scénarios pour son propre profil, indépendamment de la fenêtre principale.
- Chaque demande reçoit un numéro de génération croissant. Un résultat n'est appliqué que si sa génération est encore la plus récente.
- Les changements purement visuels de séries, mesures ou scénario affiché réutilisent les résultats déjà calculés.

## Conséquences

L'interface reste réactive pendant les calculs et ne peut pas afficher le résultat tardif d'un ancien état du projet. Le coût est une copie du projet par calcul lancé et la présence temporaire éventuelle de plusieurs tâches en cours ; elles sont laissées finir, mais leurs résultats obsolètes sont ignorés.
