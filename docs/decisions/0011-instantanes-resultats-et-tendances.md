# ADR 0011 — Instantanés de résultats et tendances

Statut : Acceptée

## Contexte

Une référence historique doit rester comparable après modification du projet sans dupliquer le schéma complet. Les simples métadonnées initiales ne permettaient pas de retrouver les valeurs calculées.

## Décision

Un instantané conserve son nom, sa date, son commentaire et le profil utilisé, puis l'analyse nominale complète et les résultats complets de tous les scénarios présents à la capture. Les résultats restent indexés par les identifiants stables des entités.

La comparaison recalcule le projet courant et présente les écarts absolus et relatifs. Pour un scénario, elle compare l'énergie nominale et le pic de chaque série actuellement visible. Une entité absente de la référence est signalée comme nouvelle au lieu de recevoir une valeur artificielle.

Le schéma, les modes, les scénarios et les profils ne sont pas copiés dans l'instantané. Le format JSON passe en version mineure 4.4.

## Conséquences

- Une référence reste inchangée lorsque le projet évolue.
- Les résultats détaillés augmentent la taille du fichier proportionnellement au nombre d'instantanés et de segments.
- Les libellés courants sont résolus à l'affichage ; les comparaisons reposent uniquement sur les identifiants.
