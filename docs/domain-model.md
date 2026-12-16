# Modèle de domaine

## Agrégat Project

Un projet regroupe :

- un `Schematic` électrique ;
- un ensemble ordonné de `OperatingMode` ;
- un ensemble ordonné de `OperationalScenario` ;
- des métadonnées sans incidence sur le calcul.

La disposition graphique appartient au document persistant, mais pas au modèle électrique.

## Identifiants

Chaque composant, port, rail, conteneur, mode, scénario, profil et instantané possède un identifiant UUID stable et opaque. Un nom est une propriété affichable, modifiable et non unique ; il ne sert jamais de clé de référence.

Les identifiants sont générés lors de la création et conservés lors de la sauvegarde. Leur représentation concrète sera fixée avant l'implémentation du format.

## Schéma

`Schematic` possède des composants, des ports, des rails et des conteneurs. Il garantit :

- l'unicité des identifiants ;
- l'existence des composants et ports référencés ;
- la compatibilité des directions de ports ;
- l'absence de connexion en double ;
- l'application atomique d'une modification valide.

Un rail est une entité électrique locale à une portée : projet racine ou bloc hiérarchique. Son UUID reste distinct lorsqu'un signal franchit une frontière. Son label est toujours non vide et unique dans sa portée. Un label automatique correspond à la tension signée suivie de `V`, ou à `Rail` tant qu'aucune sortie ne fixe sa tension ; un suffixe numérique résout les collisions. Un label manuel n'est jamais réécrit lors d'une évolution électrique. Une connexion est une entité autonome avec deux extrémités symétriques pouvant viser un port de composant ou un port hiérarchique. Elle ne stocke ni « source » ni « charge ». Le rôle électrique de chaque extrémité est déduit du port raccordé. Toutes les connexions complètes d'un rail partagent la même sortie productrice. Une sortie peut appartenir à plusieurs connexions, tandis qu'une entrée ne peut appartenir qu'à une connexion. Le retour commun 0 V est implicite.

## Composant

Tout composant contient au minimum :

- un identifiant stable ;
- un nom d'affichage ;
- un type ;
- un état activé/désactivé ;
- une collection de ports ;
- les paramètres propres à son type.

Les quatre types du premier cœur sont `Source`, `ConstantPowerLoad`, `LinearConverter` et `DcDcConverter`.

### Source

Possède une sortie et impose au rail une tension signée, finie et non nulle.

### ConstantPowerLoad

Possède une entrée et une puissance demandée. Lorsqu'elle est activée, sa puissance d'entrée est la puissance demandée. Lorsqu'elle est désactivée, toutes ses puissances sont nulles.

### LinearConverter

Modélise un convertisseur ou régulateur linéaire. Il possède une entrée, une sortie, une tension d'entrée `V_in` et une tension de sortie `V_out` signées et non nulles. Le signe représente la polarité du rail ; les calculs de puissance utilisent les valeurs absolues.

Le courant d'entrée est supposé égal au courant de sortie. À partir de la puissance demandée en sortie :

```text
I = P_out / |V_out|
P_in = |V_in| × I
P_loss = (|V_in| - |V_out|) × I
```

Dans le modèle initial, `V_in` et `V_out` doivent avoir le même signe et `|V_in|` doit être supérieure ou égale à `|V_out|`. Une tension nulle, une inversion de polarité ou une configuration élévatrice est rejetée avec un diagnostic.

### DcDcConverter

Possède une entrée, une sortie et une courbe associant puissance de sortie et rendement. Les abscisses sont strictement croissantes et les rendements appartiennent à l'intervalle `]0, 1]`. Une courbe à un point représente un rendement constant.

Entre deux points, le rendement est interpolé linéairement. En dehors de la plage, la valeur du point extrême le plus proche est utilisée.

### CustomLawComponent

Possède une entrée, une sortie, une tension de sortie signée non nulle et une expression donnant la puissance d'entrée à partir de la variable `Pout`.

Le langage accepte uniquement des nombres finis utilisant le point décimal, `Pout`, les opérateurs `+`, `-`, `*`, `/`, les signes unaires et les parenthèses. Il n'exécute aucun script, appel de fonction ou accès externe. L'expression est limitée à 512 caractères et à 64 niveaux d'imbrication.

Au point de fonctionnement calculé, le résultat doit être fini, positif ou nul et supérieur ou égal à `Pout`. Une division par zéro ou un résultat physiquement impossible invalide localement la branche.

## Ports et connexions

Lorsque le dernier raccord d’une connexion est retiré, la commande supprime aussi la connexion, ses données graphiques et ses réglages de courbe. Un rail vidé par cette suppression est retiré si aucun port publié ne le référence. L’ouverture applique la même règle aux anciennes connexions sans raccord et signale la réparation.

Un port possède un identifiant, un propriétaire et une direction `Input` ou `Output`. Une connexion complète doit relier des directions opposées, quel que soit l'ordre de ses extrémités A et B. Une extrémité peut être absente et porte alors une position graphique pendante. Le modèle V2 ne déduit aucune connexion de la position graphique des ports. La sortie d'une source ou d'un convertisseur impose la tension signée du rail ; les entrées ne déclarent pas de contrainte de tension.

## Modes

Un mode possède un identifiant, un nom et une table associant chaque composant du schéma à un état activé/désactivé. Cette table est complète : une référence absente ou supplémentaire invalide le mode.

L’état courant est porté par la propriété `enabled` des composants. Le schéma édite ces états directement. Le calcul d’un mode utilise sa propre table d’états et laisse l’état courant intact. La création d’un mode dans l’interface copie l’état courant. Une commande explicite permet de copier dans l’autre sens ou de remplacer la table du mode en conservant son identifiant. Un nouveau composant est ajouté actif dans tous les modes existants.

Les conteneurs forment une hiérarchie à parent unique sans comportement électrique. Ils sont sélectionnables comme des entités de premier rang et plusieurs composants ou conteneurs peuvent être regroupés atomiquement sous un nouveau parent. Ils agrègent les flux à leur frontière et les dissipations internes.

Chaque composant possède au plus un conteneur direct. Une commande de bascule appliquée à un conteneur propage ON ou OFF à tous les composants de sa sous-arborescence. Le conteneur ne porte pas un état électrique supplémentaire : la commande modifie atomiquement les états nominaux ou ceux du mode opérationnel ciblé.

## Blocs hiérarchiques

Un bloc est une portée électrique et éditoriale distincte d'un conteneur. Il possède un identifiant stable, un nom, des composants et conteneurs directs, des blocs enfants et des ports de frontière publiés explicitement depuis des rails internes. La hiérarchie interdit cycles et appartenances multiples.

Chaque port hiérarchique possède deux faces : la face interne est le nœud de son rail local et la face externe est raccordable à un rail de la portée parente. Le rail parent est déduit de cette connexion et n'est jamais copié dans le port. L'identité électrique affichée est résolue récursivement depuis le côté producteur, tandis que le nom métier et l'UUID du port restent stables.

Le calcul reste global et conserve tous les résultats internes. Chaque bloc expose aussi Pin, Pout et pertes à partir des connexions qui traversent sa frontière. Les modes couvrent tous les composants, indépendamment de leur profondeur.

Un bloc peut référencer une carte physique ODB++. Une seule carte est autorisée sur une branche de blocs. La carte conserve provenance, contour, références physiques, classification incluse ou exclue, stackup conducteur et associations dissipatives univoques. Une référence électrique peut cibler un composant, un conteneur avec ses descendants ou un bloc enfant avec sa hiérarchie. Une cible agrégée interdit toute association chevauchante et sa dissipation est la somme dédupliquée des pertes de ses composants effectifs. Le bloc porteur et les entités hors de sa branche ne sont pas des cibles valides. Les propriétés physiques absentes restent inconnues et éditables.

Un conteneur peut être promu atomiquement en bloc. Le conteneur promu disparaît, ses composants directs deviennent membres directs du bloc et ses sous-conteneurs deviennent des racines internes. Chaque rail traversant sa frontière produit automatiquement un port d'entrée ou de sortie selon le sens producteur-consommateur. Les ports conservent ensuite un UUID stable et peuvent être renommés, retirés ou resynchronisés avec la frontière réelle.

## Scénarios opérationnels et chronologies

Un projet peut contenir zéro, un ou plusieurs scénarios opérationnels. Un `OperationalScenario` possède un identifiant stable, un nom d'affichage et une chronologie.

Une chronologie est une suite ordonnée d'éléments. Un élément est soit un segment référençant un mode avec une durée strictement positive, soit un bloc répété local contenant une séquence non vide de segments et un nombre de répétitions strictement positif. Un bloc ne peut pas contenir un autre bloc.

L'énergie nominale d'un segment vaut `puissance_du_mode × durée`. La marge est appliquée comme un facteur explicite au résultat et ne modifie pas le schéma.

La durée et l'énergie sont calculées séparément pour chaque scénario. Un scénario ne partage pas ses segments ni son facteur de marge avec un autre scénario.

Pour le calcul, la timeline et l'export, les blocs sont développés dans leur ordre naturel. Dans le modèle éditorial, un bloc reste toutefois une seule unité déplaçable, supprimable et annulable. Le dissoudre restitue une occurrence de ses segments internes afin de permettre leur édition individuelle.

## Résultats et diagnostics

Un calcul réussi retourne un instantané contenant au minimum :

- la puissance totale demandée aux sources ;
- les puissances d'entrée, de sortie et dissipées par composant ;
- les puissances par connexion et par rail utiles à l'affichage ;
- l'état de mode utilisé.

Chaque résultat de scénario conserve l'`AnalysisResult` complet de chacun de ses segments : puissance système, résultats des sources, composants, conteneurs et rails, énergie, statut, diagnostics et violations de seuil structurées. La puissance système est la somme des puissances fournies par les sources actives.

Un instantané d'analyse ne copie pas le schéma. Il conserve les métadonnées de la capture, le profil éventuellement utilisé, l'analyse nominale complète et les résultats complets de chaque scénario. Les entités y restent indexées par leurs identifiants stables afin de calculer ultérieurement les écarts malgré les renommages.

Les préférences d'affichage ne sont pas électriques. Elles sont indexées par scénario et par une clé stable `type d'entité + identifiant`, avec visibilité et couleur RGB. Trois indicateurs globaux contrôlent Pin, Pout et Pertes pour tous les composants et conteneurs sélectionnés.

Un diagnostic contient un code stable, une sévérité, un message lisible et, si possible, l'identifiant de l'entité concernée. Les messages ne servent pas de clé logique.
