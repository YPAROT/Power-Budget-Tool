# Architecture de la V2

## Objectif

L'architecture doit permettre de tester et faire évoluer les règles électriques sans lancer l'interface graphique. L'éditeur est un client du modèle, au même titre que la persistance ou un éventuel importateur LTspice.

## Dépendances

```text
┌──────────────────────────────────────────────┐
│ app : démarrage et composition               │
├───────────────────────┬──────────────────────┤
│ presentation          │ persistence          │
│ Qt Widgets/Graphics   │ format de projet     │
├───────────────────────┴──────────────────────┤
│ application : cas d'usage et commandes       │
├──────────────────────────────────────────────┤
│ domain : modèle, validation et calcul        │
└──────────────────────────────────────────────┘
```

Une couche ne peut dépendre que des couches situées sous elle. `presentation` et `persistence` peuvent utiliser des interfaces définies par `application`, mais ne se connaissent pas entre elles.

## Modules

### Domaine

Le domaine contient les entités et valeurs du schéma, la validation structurelle, le calcul du budget, les modes et les scénarios opérationnels. Il utilise uniquement la bibliothèque standard C++.

Il ne connaît ni coordonnées, ni couleurs, ni fenêtres, ni fichiers JSON.

### Application

La couche application expose les opérations de haut niveau : créer ou supprimer un composant, connecter des ports, modifier une propriété, appliquer un mode et lancer un calcul.

Chaque modification est représentable par une commande réversible. Une commande valide sa demande avant de publier le nouvel état. Cette frontière servira à l'undo/redo de l'éditeur et aux tests sans interface.

### Persistance

La persistance traduit un document JSON versionné vers le modèle et inversement. Elle conserve séparément :

- le schéma électrique ;
- la disposition graphique ;
- les modes ;
- les scénarios opérationnels et leurs chronologies ;
- les réglages de visibilité et de couleur des séries d'analyse ;
- la version du format.

Le chargeur valide d'abord la syntaxe et les références, puis demande au domaine de valider les règles métier. Une version inconnue ou une référence absente produit un diagnostic et n'ouvre pas un projet partiel silencieusement.

L'export tabulaire produit un classeur XLSX minimal directement en ZIP/OOXML. Cette écriture locale évite une dépendance tierce et reste séparée du calcul métier.

### Présentation

La présentation utilise Qt 6. Elle maintient une correspondance entre identifiants métier et objets graphiques. Les positions et chemins visuels des liaisons sont des données de présentation.

Les gestes utilisateur sont convertis en commandes applicatives. La scène se rafraîchit à partir du résultat de ces commandes ; elle ne modifie jamais directement le graphe métier.

Les widgets structurants portent un nom d'objet Qt stable réservé aux tests. Les tests de présentation utilisent la plateforme `offscreen`, attendent les résultats asynchrones et vérifient le comportement observable sans accéder aux membres privés ni déplacer de règle métier dans l'interface.

La présentation est composée de trois fenêtres partageant une même instance de `ProjectService` : la fenêtre principale pour le schéma et les modes, l'éditeur de scénarios et la fenêtre d'analyse de puissance. Les fenêtres auxiliaires sont uniques et non modales. Une modification passe toujours par la couche application, puis déclenche le rafraîchissement des vues concernées. Chaque vue asynchrone possède sa propre génération de calcul afin d'ignorer un résultat obsolète.

Les préférences de poste — géométries, docks, séparateurs et largeurs de colonnes — sont stockées par `QSettings`. Elles ne font pas partie du projet et ne peuvent contenir d'identifiant métier sélectionné. Les transformations de caméra restent des états de session propres au document affiché.

### Application exécutable

`src/app` contient uniquement le point d'entrée, la construction des dépendances, la configuration et la fenêtre principale. Il n'héberge aucune règle électrique.

## Flux principaux

### Édition

```text
geste utilisateur -> commande -> validation -> nouveau modèle
                                      |             |
                                      v             v
                                  diagnostics    rafraîchissement
```

### Calcul

```text
instantané du schéma + état de mode
                  -> validation
                  -> calcul déterministe
                  -> résultat ou diagnostics
```

### Sauvegarde

La sauvegarde reçoit un instantané cohérent du projet. Elle ne parcourt pas les widgets et ne dépend pas de leur état courant.

## Extensibilité

Les types de composants sont décrits par des données et des comportements métier explicites. L'ajout d'un composant ne doit pas nécessiter un `switch` dispersé dans la fenêtre principale, le moteur, la sauvegarde et la scène.

Une extension LTspice éventuelle sera un adaptateur d'import. Elle produira les mêmes commandes ou objets de transfert que l'éditeur natif et ne deviendra pas une dépendance du domaine.

L'import ODB++ suit la même frontière : le lecteur sécurisé appartient à la persistance et produit un modèle normalisé de carte. Le domaine ne connaît ni ZIP ni primitives Qt. La réimplémentation est indépendante de GenericDCL afin de préserver la licence LGPL de Power Budget Tool.

La présentation fournit une fenêtre carte–table synchronisée qui utilise ODBDesign pour les vues physique et dissipative. La couche active détermine les placements affichés sur les faces externes. Le SDK calcule les surfaces et le taux de cuivre en arrière-plan pour la table des couches et la coupe du stackup. Les résultats complets peuvent être mis en cache et recalculés depuis la source. Une couche incomplète affiche un diagnostic et aucun taux dans la coupe.

Le modèle de carte conserve le profil et les contours de boîtiers nécessaires au calcul thermique, la configuration des composants, les couches et variantes de stackup, les corrections manuelles et les associations à cible typée. Une référence physique peut être associée à un composant, un conteneur ou un bloc enfant. Les associations restent univoques et exclusives. La dissipation d’une cible agrégée est calculée dynamiquement à partir de ses membres effectifs.

Le projet `.pbt` réunit son modèle JSON et les archives ODB++ d’origine, dédupliquées par SHA-256. La persistance vérifie et met à disposition ces sources dans un répertoire temporaire. La présentation fournit leur chemin au SDK quand la carte est affichée. La sauvegarde automatique utilise le même conteneur.

La vue dissipative ODB++ reste entièrement dérivée : `ProjectService` calcule, pour l'analyse nominale ou un mode, les pertes associées, la puissance résiduelle et les densités surfaciques à partir du profil et des empreintes. La palette thermique, la légende et le choix d'analyse appartiennent à la présentation et n'ajoutent aucune donnée au format projet.
