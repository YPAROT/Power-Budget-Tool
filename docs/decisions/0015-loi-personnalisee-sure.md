# 0015 — Expression sûre pour les lois personnalisées

Statut : Acceptée

## Contexte

Certains composants ne suivent ni la loi d'un convertisseur linéaire ni une courbe de rendement. La V1 utilisait un mécanisme de script qui créerait une surface d'exécution inutile dans la V2.

## Décision

- Une loi personnalisée exprime `Pin` en fonction de la seule variable `Pout`.
- Le langage est limité aux nombres, à `Pout`, aux quatre opérations, aux signes unaires et aux parenthèses.
- L'analyseur est implémenté dans le domaine, sans Qt, moteur de script ou dépendance externe.
- La longueur est limitée à 512 caractères et l'imbrication à 64 niveaux.
- La syntaxe est validée lors de l'édition. Le résultat est validé au point de fonctionnement : il doit être fini, positif ou nul et supérieur ou égal à `Pout`.
- Une erreur d'évaluation invalide uniquement la branche concernée.

## Conséquences

Les expressions sont déterministes, portables et sauvegardables comme du texte. Elles ne permettent volontairement ni fonctions, ni conditions, ni accès à l'environnement. Ces possibilités nécessiteraient une nouvelle décision et un besoin métier précis. Le format JSON passe en version mineure 4.6.
