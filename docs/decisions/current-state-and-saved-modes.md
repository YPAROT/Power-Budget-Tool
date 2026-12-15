# État courant et modes enregistrés

Le schéma édite toujours l’état courant, porté par `Component::enabled`. Les modes enregistrés restent des instantanés ON/OFF nommés liés par identifiant aux segments des scénarios. Un changement ON/OFF dans le schéma laisse les tables d’états des modes intactes.

Créer un mode, charger un mode dans l’état courant ou enregistrer l’état courant dans un mode sont des commandes explicites et annulables. Mettre à jour un mode conserve son identifiant et affecte donc le calcul des scénarios qui le référencent. La confirmation indique le nombre d’états modifiés et les scénarios concernés.

La fenêtre Modes affiche la puissance fournie par les sources pour l’état courant et chaque mode. Ces valeurs sont calculées sur le même instantané de projet que le schéma. Les diagnostics de calcul restent disponibles dans les vues d’analyse. L’arbre de détails est en lecture seule. Il affiche la commande ON/OFF et le résultat électrique du calcul dans deux colonnes. Pour un groupe, l’alimentation est évaluée sur ses membres actifs. La hiérarchie des blocs suit le schéma et les branches de conteneur montrent leurs membres de restitution.

Le format de projet reste identique.
