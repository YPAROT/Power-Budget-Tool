# Scénarios de référence

Ces exemples constituent les premiers critères d'acceptation du futur moteur. Les nombres sont exacts dans la tolérance numérique qui sera définie avec les tests.

## Charge directe

Une source alimente une charge constante de 10 W.

- Puissance demandée à la source : 10 W.
- Puissance d'entrée de la charge : 10 W.
- Charge désactivée : 0 W partout.

## Convertisseurs en cascade

Une charge de 8 W est alimentée par deux convertisseurs de rendements respectifs 80 % puis 50 %, le convertisseur à 50 % étant le plus proche de la charge.

- Sortie du second convertisseur : 8 W.
- Entrée du second convertisseur : 16 W ; pertes : 8 W.
- Sortie du premier convertisseur : 16 W.
- Entrée du premier convertisseur : 20 W ; pertes : 4 W.
- Puissance demandée à la source : 20 W.

## Convertisseur linéaire

Un convertisseur linéaire alimenté sous 12 V fournit 5 V à une charge demandant 10 W.

- Courant de sortie et d'entrée : `10 / 5 = 2 A`.
- Puissance d'entrée : `12 × 2 = 24 W`.
- Puissance dissipée : `(12 - 5) × 2 = 14 W`.

Une tension d'entrée dont le module est inférieur à 5 V doit produire un diagnostic d'erreur et aucun résultat valide.

Le cas `-12 V` vers `-5 V` produit les mêmes valeurs de courant, puissance d'entrée et dissipation. Le cas `+12 V` vers `-5 V` est rejeté comme une inversion de polarité qui ne correspond pas au modèle du convertisseur linéaire.

## Branches parallèles

Une sortie alimente deux charges actives de 3 W et 7 W.

- Demande totale de la branche : 10 W.
- Avec la charge de 7 W désactivée : 3 W.

Si la sortie appartient à un convertisseur de rendement 80 %, sa puissance d'entrée vaut respectivement 12,5 W puis 3,75 W.

Sous 12 V, si les charges de 3 W et 7 W sont dans deux blocs alimentés par le même rail, les ports d’entrée des blocs indiquent respectivement 3 W et 0,25 A, puis 7 W et environ 0,583 A. La sortie du producteur indique 10 W et environ 0,833 A. Si le producteur est dans un troisième bloc et alimente aussi une charge locale de 2 W, sa propre sortie passe à 12 W et 1 A. Le port de sortie de son bloc reste à 10 W et environ 0,833 A.

## Courbe de rendement

Un convertisseur possède les points `(0 W, 50 %)`, `(10 W, 80 %)` et `(20 W, 90 %)`. Une charge aval demande 5 W.

- Rendement interpolé : 65 %.
- Puissance d'entrée : `5 / 0,65`, soit environ 7,6923077 W.
- Pertes : environ 2,6923077 W.

À 25 W de sortie, le rendement est limité à la valeur extrême de 90 %.

## Modes et scénarios opérationnels

Le mode `Veille` demande 2 W et le mode `Mesure` demande 12 W. Le scénario opérationnel `Acquisition courte` contient 30 s de veille puis 10 s de mesure.

- Énergie nominale : `2 × 30 + 12 × 10 = 180 J`.
- Avec une marge de 20 % : 216 J.

Un second scénario `Veille prolongée`, contenant 600 s de veille, coexiste dans le même projet et possède une énergie nominale indépendante de 1 200 J.

## Rejets attendus

Les scénarios suivants doivent produire un diagnostic d'erreur sans résultat partiel présenté comme valide :

- rendement égal à zéro ;
- puissance de charge négative ;
- tension nulle, inversion de polarité ou configuration élévatrice d'un convertisseur linéaire ;
- cycle entre deux convertisseurs actifs ;
- entrée active sans source ;
- mode référençant un composant absent ;
- durée de segment nulle ou négative.
