# Point de reprise — interface des blocs et ports

Date : 2026-11-12

## Implémenté dans la passe en cours

- disposition persistante des symboles de ports par `BlockPortId` ;
- version mineure du format projet passée à 10 ;
- symbole interne directionnel turquoise, déplaçable, avec nom et rail ;
- carte de bloc dédiée, adaptant largeur et hauteur aux ports ;
- ancrages de connexions recalculés depuis la géométrie de la carte ;
- sélection d’un bloc ouvrant un premier inspecteur avec résultats, membres et ports ;
- renommage du bloc depuis cet inspecteur.

## État final de la tranche

- compilation et édition de liens réussies ;
- six suites de tests réussies ;
- inspecteur complété avec parent, membres, ports et actions ODB++ ;
- diagnostics visuels orange/rouge sur les symboles de ports ;
- tests ajoutés pour les dimensions et ancrages de carte, la disposition persistante et son annulation.

La tranche « interface des blocs et ports hiérarchiques » est prête pour une vérification ergonomique dans l’application.

## Remise à plat électrique terminée

- chaque rail possède une portée racine ou bloc et conserve son UUID local ;
- une connexion peut viser un port de composant ou l'une des deux faces d'un port hiérarchique ;
- le symbole interne est un véritable point d'accrochage dans les deux sens et accepte plusieurs branches compatibles ;
- la face externe se raccorde uniquement dans la portée parente, sans création implicite de rail ;
- l'identité électrique du producteur est résolue récursivement dans l'affichage et l'analyse ;
- les entrées non raccordées, sorties inutilisées et rails internes non publiés produisent des diagnostics distincts ;
- la migration depuis la version 9 découpe les anciens rails traversants en portées sans réécrire les instantanés ;
- les six suites de tests passent, avec couverture d'une propagation sur plusieurs niveaux de blocs.

## Création depuis la sélection et édition interne

- la création depuis la sélection extrait atomiquement composants, conteneurs et blocs enfants ;
- les rails entièrement internes changent de portée et les rails traversants sont découpés autour d'un port unique ;
- le rail parent et les connexions côté consommateur conservent leurs UUID lorsque cela est possible ;
- les connexions entre composants sont limitées à la portée du schéma actif et restent visibles dans l'onglet interne ;
- le nouvel onglet est ouvert automatiquement avec les ports placés près de leurs liaisons ;
- la carte de bloc reprend l'icône, le badge, Pin/Pout/Pertes et le formalisme des composants, avec un état `PARTIEL` dédié ;
- aucune migration supplémentaire n'est appliquée, le logiciel n'étant pas encore déployé.

## Travaux différés et suite du plan global

### Reprise détaillée de l'analyse de puissance

- remplacer le libellé ambigu « Révéler » par « Développer jusqu'à la sélection » pour son comportement actuel ;
- ajouter une action distincte « Révéler dans le schéma » qui ouvre le bon onglet de bloc, développe toute la hiérarchie et sélectionne graphiquement le composant, bloc, conteneur, rail ou connexion ;
- rendre les diagnostics et violations de seuil interactifs afin qu'ils déclenchent cette navigation ;
- appliquer la même navigation aux futurs mappings ODB++ et aux références issues des instantanés ou comparaisons ;
- vérifier et corriger la conservation des séries de connexions hiérarchiques après sauvegarde et réouverture ;
- conserver l'état développé/replié, la sélection et les filtres de l'arbre pendant les recalculs et rafraîchissements, sans les transformer en données métier ;
- reprendre globalement l'ergonomie de sélection des séries, des mesures Pin/Pout/pertes et des avertissements lors de la passe dédiée à l'analyse de puissance.

### Chaîne ODB++ et préparation thermique

- réaliser l'interface de mapping entre composants logiques du power budget et références physiques ODB++ ;
- créer la vue de carte dissipative avec échelle de couleur, sélection croisée et traitement explicite des composants non mappés ;
- créer la vue du stackup et des couches internes, avec visualisation des plans et taux de remplissage cuivre globaux ou locaux ;
- préserver à l'import la couche ODB++ source de chaque primitive puis permettre, dans la vue de carte, la sélection multiple des layers à afficher (Top, Bottom et couches internes), avec couleur et opacité réglables par couche ;
- distinguer la face de placement des composants de la visibilité des couches cuivre : le choix Top/Bottom reste un choix d'orientation, tandis que les layers constituent un filtre d'affichage indépendant ;
- compléter si nécessaire l'édition des propriétés physiques absentes de l'ODB++ sans inventer de valeurs ;
- définir le format cible puis implémenter l'export vers un solveur thermique ;
- ajouter les tests de bout en bout couvrant mapping, carte thermique, couches cuivre et export.

Ces points sont volontairement différés. Le modèle conserve déjà les composants physiques, catégories, mappings, couches et grilles de cuivre afin de ne pas imposer de nouvelle migration lors de leur mise en interface.

