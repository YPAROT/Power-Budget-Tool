# ADR 0004 — Branches de connexion identifiées

## Décision

Chaque rail possède un producteur optionnel et des branches identifiées par `BranchId`, chacune avec un consommateur optionnel. Une extrémité absente représente une terminaison pendante explicite. Le routage et la position des extrémités libres restent des données de présentation indexées par ces identifiants.

## Conséquences

Les connexions peuvent être réaffectées sans changer d'identité. Une terminaison pendante est sauvegardée et rend l'analyse incomplète sans empêcher le calcul des autres branches. Le format JSON passe en version majeure 2.
