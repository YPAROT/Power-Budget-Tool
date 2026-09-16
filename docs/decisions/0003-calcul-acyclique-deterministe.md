# ADR 0003 — Utiliser un calcul acyclique déterministe

- État : Acceptée
- Date : 2026-09-16

## Contexte

La puissance demandée par un composant dépend des consommateurs situés en aval. Une propagation par signaux et pointeurs rend l'ordre des recalculs difficile à vérifier.

## Décision

Le moteur travaille sur un instantané validé, refuse les cycles actifs et calcule les composants dans un ordre topologique inverse. Il retourne un résultat immutable ou des diagnostics structurés.

## Conséquences

- Un même schéma et un même mode produisent toujours le même résultat.
- Les erreurs sont détectées avant le calcul plutôt que pendant une propagation partielle.
- Les réseaux nécessitant une résolution cyclique ou itérative ne sont pas pris en charge dans le premier moteur.

