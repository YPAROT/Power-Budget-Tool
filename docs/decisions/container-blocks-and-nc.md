# Conteneurs de résultats et ports NC

Un conteneur peut référencer plusieurs blocs du même schéma sans en modifier la parenté. Son bilan couvre l’union des composants directs et des composants compris dans les blocs et sous-conteneurs référencés. Un flux entre deux membres du groupe reste interne et chaque perte est comptée une seule fois.

Une face de port de bloc libre peut être marquée NC. Les faces interne et externe sont indépendantes. Raccorder une face marquée nécessite d’abord de retirer le marquage. Un port NC ne fournit aucune alimentation et le calcul conserve les diagnostics des charges non alimentées.

Les propriétés JSON facultatives `blocks` des conteneurs et `internalNc` et `externalNc` des ports sont absentes des anciens projets. Leur absence représente un groupe sans blocs et un port sans marquage NC.
