# ADR 0010 — Résultats et libellés des connexions

Statut : Acceptée

## Contexte

Un rail regroupe plusieurs liaisons, mais l'analyse doit pouvoir distinguer la puissance reçue par chaque consommateur sans exposer les UUID techniques dans l'interface ou les exports.

## Décision

Le calcul produit un `ConnectionResult` pour chaque connexion. Sa puissance est la puissance d'entrée de son consommateur, son courant est calculé avec la tension du rail et son sens est déduit des ports. Le résultat du rail est la somme des résultats de ses connexions.

Le nom fonctionnel d'une connexion est dérivé dynamiquement sous la forme `rail — producteur → consommateur`. Il n'est pas persisté et suit donc les renommages. Les connexions pendantes restent diagnostiquées mais ne sont pas proposées comme séries d'analyse.

Les violations de seuil portent un type d'entité en plus de l'identifiant afin que leur libellé puisse être résolu sans ambiguïté. Le format de présentation passe en version mineure 4.3 pour mémoriser visibilité et couleur des connexions.

## Conséquences

- Les UUID restent les seules clés internes, mais ne servent jamais de libellés métier.
- Une connexion ne possède ni perte ni seuil propre.
- Les exports peuvent présenter les connexions et les dépassements avec des noms lisibles.
