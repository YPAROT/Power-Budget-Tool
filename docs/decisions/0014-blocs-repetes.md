# 0014 — Blocs répétés locaux dans les scénarios

Statut : Acceptée

## Contexte

Les scénarios décrivaient uniquement une liste plate de segments. Les phases cycliques obligeaient à dupliquer manuellement la même séquence, ce qui rendait l'édition longue et fragile.

## Décision

- Une chronologie contient des segments simples ou des blocs répétés.
- Un bloc contient une séquence non vide de segments simples et un nombre de répétitions strictement positif.
- Les blocs ne peuvent pas être imbriqués.
- Le calcul, la timeline graphique et l'export utilisent une séquence développée déterministe.
- Le modèle conserve le bloc comme une unité éditoriale unique. Il peut être déplacé, supprimé, dissous ou voir son multiplicateur modifié par une commande annulable.
- Dissoudre un bloc restitue une seule occurrence de sa séquence interne ; le multiplicateur est une propriété du bloc, pas une duplication persistée.

## Conséquences

Le nombre de résultats de segments peut être supérieur au nombre d'éléments éditoriaux. Les instantanés conservent les résultats développés, tandis que le projet persiste la structure compacte. Le format JSON passe en version mineure 4.5.
