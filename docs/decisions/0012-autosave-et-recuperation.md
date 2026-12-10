# ADR 0012 — Autosave et récupération

Statut : Acceptée

## Contexte

Le stockage savait déjà écrire un fichier autosave distinct, mais l'application ne suivait pas l'état modifié et ne déclenchait ni écriture périodique ni récupération.

## Décision

La couche application expose un état modifié et un numéro de changement. Toute commande acceptée, annulation ou rétablissement marque le projet comme modifié. Une ouverture normale réinitialise cet état ; une récupération le conserve afin qu'une sauvegarde normale reste nécessaire.

La fenêtre principale vérifie toutes les 30 secondes si un projet modifié possède un chemin et si sa révision diffère de la dernière révision autosauvegardée. Elle écrit alors le fichier distinct par remplacement atomique. Elle effectue également cette vérification avant une ouverture et à la fermeture.

L’interface capture la révision du projet et confie la sérialisation et l’écriture à un thread de travail. Une sauvegarde normale réussie ou un abandon invalide les écritures automatiques en cours pour ce fichier avant de supprimer l’autosave. La fermeture attend la publication en laissant la boucle d’événements tourner.

Le dernier projet ouvert est mémorisé dans les paramètres de l'application. Au démarrage et lors d'une ouverture, la présence de son autosave déclenche une proposition explicite de récupération.

## Conséquences

- Un projet encore jamais sauvegardé n'a pas d'autosave, faute de chemin de destination stable.
- Une récupération n'écrase jamais immédiatement le fichier principal.
- L'astérisque du titre indique un état non enregistré.
