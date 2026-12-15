# Règles de calcul de puissance

## Conventions

- Toutes les puissances internes sont exprimées en watts.
- Toutes les durées internes sont exprimées en secondes.
- Une puissance consommée est positive.
- `P_in` désigne la puissance reçue, `P_out` la puissance fournie à l'aval et `P_loss = P_in - P_out` la puissance dissipée.
- Un composant désactivé contribue par des puissances nulles.
- La puissance totale du système est la somme des puissances fournies par toutes les sources actives.

Les dépassements de profil sont retournés sous forme structurée : type et identifiant de l'entité, mesure, valeur observée et limite. La limite globale s'applique à la puissance totale du système ; les limites de dissipation restent attachées aux pertes du composant ou du conteneur concerné.

Chaque connexion complète transporte la puissance d'entrée de son composant consommateur. Son courant vaut `P / |V_rail|`. La puissance agrégée d'un rail est la somme des puissances de ses connexions, ce qui permet de vérifier directement la cohérence entre résultats détaillés et globaux. Une connexion pendante produit un résultat nul en erreur et un diagnostic `Incomplete`.

Le calcul des flux d’un bloc suit les rails reliés par les ports hiérarchiques. Sa puissance d’entrée compte les consommateurs internes alimentés depuis l’extérieur. Sa puissance de sortie compte les consommateurs externes alimentés depuis l’intérieur. Sur une alimentation partagée, chaque bloc compte ainsi ses propres consommateurs.

## Calcul par composant

### Charge constante

```text
P_in = P_requested
P_out = 0
P_loss = P_in
```

### Convertisseur linéaire

Pour des tensions signées et non nulles `V_in` et `V_out`, de même signe et telles que `|V_in| >= |V_out|`, le courant d'entrée est supposé égal au courant de sortie en valeur absolue :

```text
P_out = somme des P_in des consommateurs aval actifs
I = P_out / |V_out|
P_in = |V_in| × I
P_loss = (|V_in| - |V_out|) × I
```

Cette relation implique un rendement équivalent `|V_out| / |V_in|`. La polarité reste une donnée du modèle même si le calcul énergétique utilise les modules. Le modèle ne tient pas compte d'un courant de repos ; son ajout nécessitera une extension explicite de la spécification.

### Convertisseur DC/DC

Le rendement est évalué en fonction de `P_out`, avec interpolation linéaire entre les points et saturation aux valeurs extrêmes. Une courbe à un point fournit un rendement constant. Les équations appliquées sont `P_in = P_out / η` et `P_loss = P_in - P_out`.

### Loi personnalisée

L'expression arithmétique produit `P_in` à partir de la variable `Pout`, égale à `P_out`. Le résultat doit être fini, positif ou nul, et supérieur ou égal à `P_out`. Une division par zéro ou une valeur qui ne respecte pas ces règles invalide le calcul. Une expression comme `Pout / 0.85 + 0.2` représente un rendement de 85 % et une consommation fixe de 0,2 W.

## Ordre de calcul

1. Construire un instantané du graphe et appliquer le mode demandé.
2. Valider les références, directions, paramètres et connexions obligatoires.
3. Détecter les cycles sur les dépendances de puissance.
4. Trier les composants actifs dans l'ordre topologique inverse, des charges vers les sources.
5. Additionner les demandes des branches partageant une même sortie.
6. Calculer chaque composant une seule fois dans cet ordre.
7. Produire un résultat immutable accompagné des avertissements éventuels.

Le moteur ne modifie pas le schéma et ne dépend pas de l'ordre d'insertion des composants.

## Situations invalides

Le calcul échoue avec diagnostics dans les cas suivants :

- identifiant ou port référencé inexistant ;
- connexion entre directions incompatibles ;
- plusieurs sources sur une même entrée ;
- cycle dans le graphe de dépendance ;
- puissance demandée négative ou non finie ;
- tension d'entrée ou de sortie nulle ou non finie ;
- polarités d'entrée et de sortie opposées pour un convertisseur linéaire ;
- module de la tension d'entrée d'un convertisseur linéaire inférieur au module de sa tension de sortie ;
- rendement nul, négatif, supérieur à 1 ou non fini ;
- courbe vide, abscisses dupliquées ou points invalides ;
- valeur invalide retournée par une loi personnalisée ;
- paramètre numérique invalide lors de son édition.

Un port de sortie sans consommateur est autorisé et porte une puissance nulle. Un composant actif sans alimentation prend l'état `Unpowered`, contribue pour zéro, ne produit pas d'erreur et conserve son état explicite ON/OFF. Une erreur locale rend le résultat global `Incomplete` mais n'empêche pas le calcul des branches indépendantes.

## Flux aux ports

Un port de composant reprend la puissance d’entrée ou de sortie calculée pour son propriétaire. Le courant vaut la puissance divisée par le module de la tension du port. Une sortie de convertisseur utilise donc sa tension de sortie, même si sa tension d’entrée est différente.

Pour un port de bloc raccordé sur ses deux faces, le moteur suit les rails du côté receveur et les autres ports de bloc dans le sens du transfert. Il additionne une seule fois la demande de chaque entrée atteinte sur ce réseau électrique. Une entrée de bloc mesure ce qui est livré à l’intérieur. Une sortie de bloc mesure ce qui est distribué à l’extérieur, même si le producteur alimente aussi des charges locales. Un port NC ou sans transfert mesurable contribue pour zéro. Les agrégats des blocs et conteneurs continuent à être calculés à leur frontière.

## Cycles

La V2 ne résout pas les boucles par itération numérique dans son premier moteur. Tout cycle entre composants actifs est une erreur. Cette limitation garantit un calcul déterministe et explicable.

## Modes, scénarios opérationnels et chronologies

L’état courant et chaque mode enregistré sont calculés indépendamment. Le tableau des modes affiche la somme des puissances fournies par les sources pour chacune de ces configurations. Chaque scénario opérationnel est ensuite évalué séparément à partir de sa propre chronologie. Pour un segment de durée `t` :

```text
E_nominal = P_source_total × t
E_avec_marge = E_nominal × facteur_de_marge
```

L'énergie totale d'un scénario est la somme des énergies de ses segments. Le facteur de marge du scénario doit être fini et supérieur ou égal à 1.

Un bloc répété est développé avant le calcul. Si sa séquence interne contient les segments `s1…sn` et que son multiplicateur vaut `N`, la séquence calculée est `(s1…sn)` répétée `N` fois. Le multiplicateur doit être strictement positif et les blocs imbriqués sont interdits.
