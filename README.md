# Power Budget Tool V2

Power Budget Tool V2 est une application de bureau destinée à modéliser un réseau de distribution électrique, calculer son budget de puissance et évaluer son énergie consommée selon différents modes de fonctionnement.

La version 1.0 fournit le cœur métier, le moteur de calcul, la sauvegarde JSON versionnée et l’éditeur graphique complet.

## Objectifs

- Construire et modifier un schéma électrique directement dans l'application.
- Séparer le modèle électrique de sa représentation graphique.
- Calculer de façon déterministe les puissances d'entrée, de sortie et dissipées.
- Décrire des modes ON/OFF et plusieurs scénarios opérationnels composés de chronologies d'utilisation.
- Sauvegarder les projets dans un nouveau format lisible et versionné.
- Disposer d'un cœur métier testable sans interface graphique.

La V1 reste une référence pour comprendre le besoin. Son architecture et son format `.pbp` ne sont pas des contraintes de compatibilité pour la V2.

## Vocabulaire

- **Schéma** : ensemble des composants, ports et connexions électriques d'un projet.
- **Composant** : élément consommant ou transformant une puissance.
- **Port** : point d'entrée ou de sortie électrique d'un composant.
- **Connexion** : liaison explicite entre un port de sortie et un ou plusieurs ports d'entrée.
- **Mode** : état ON/OFF nommé des composants du schéma.
- **Scénario opérationnel** : déroulement d'une activité ou phase de mission, décrit par une chronologie nommée.
- **Chronologie** : suite ordonnée de modes associés à des durées, appartenant à un scénario opérationnel.
- **Diagnostic** : erreur ou avertissement produit par la validation ou le calcul.

## Composants disponibles

- Charge à puissance constante.
- Convertisseur linéaire défini par ses tensions d'entrée et de sortie.
- Convertisseur DC/DC à courbe de rendement, dont une courbe à un point représente un rendement constant.
- Composant à loi de conversion personnalisée, défini par une expression arithmétique sûre de `Pout`.

Le modèle doit rester extensible sans imposer de dépendance de l'interface graphique au type concret de chaque composant.

## SDK ODBDesign

Les vues physique et dissipative ainsi que l’aperçu du stackup utilisent le SDK ODBDesign 0.2.5 pour Windows, Qt 6.10.1 et MinGW-w64 13.1. Le chemin CMake par défaut est le dossier `../ODBDesign/.build/ODBDesign-0.2.5-Qt6.10.1-MinGW64`. Le paramètre `PBT_ODBSDK_PREFIX` permet d’indiquer un autre emplacement du même SDK.

Le fichier projet `.pbt` embarque le JSON du projet et les archives ODB++ d’origine. À la réouverture, PowerBudgetTool vérifie ces archives et les met à disposition de la vue ODBDesign. Un projet peut être déplacé ou partagé avec ce seul fichier.

## Architecture

La V2 utilisera C++20, Qt 6 et CMake. Les dépendances vont de l'extérieur vers le domaine :

```text
app -> presentation -> application -> domain
                    -> persistence -> domain
```

Le domaine ne dépend ni de Qt Widgets, ni de Qt Graphics View, ni du format de sauvegarde. Les détails sont décrits dans [docs/architecture.md](docs/architecture.md).

## Arborescence cible

```text
PowerBudgetTool-v2/
├── CMakeLists.txt
├── README.md
├── AGENTS.md
├── cmake/
├── docs/
│   ├── architecture.md
│   ├── domain-model.md
│   ├── power-calculation.md
│   ├── reference-scenarios.md
│   └── decisions/
├── src/
│   ├── domain/
│   ├── application/
│   ├── persistence/
│   ├── presentation/
│   └── app/
├── tests/
│   ├── unit/
│   ├── integration/
│   └── fixtures/
└── resources/
```

## État du projet

État actuel : version 1.0.0, avec cœur métier testé, persistance JSON versionnée et espace de travail graphique multi-fenêtres.

L'espace de travail sépare désormais le schéma, l'éditeur de scénarios et l'analyse de puissance. Les deux fenêtres spécialisées sont non modales, redimensionnables et maximisables. Le menu `Affichage` permet de rouvrir chaque dock ou fenêtre et de rétablir la disposition par défaut. Les géométries, séparateurs et largeurs de colonnes sont restaurés entre les sessions sans être enregistrés dans le projet.

La molette zoome le schéma autour du pointeur sur les deux axes. Le bouton central ou `Espace + glissement gauche` déplace la vue. Les timelines utilisent les mêmes gestes, mais leur zoom est exclusivement horizontal ; un double-clic réaffiche toute la durée. `Maj + molette` déplace horizontalement une timeline.

Le menu `Fichier > Nouveau projet` permet de repartir d'un document vide après avoir proposé de sauvegarder les modifications en cours. Le menu `Fichier > Fichiers récents` conserve jusqu'à dix projets valides. Une ouverture récente passe par le même autosave et la même proposition de récupération qu'une ouverture classique.

L'éditeur permet actuellement d'ajouter une source, une charge, un convertisseur linéaire, un DC/DC à courbe de rendement et un composant à loi personnalisée, de les raccorder directement par leurs ports, de calculer le budget et d'afficher Pin, Pout, pertes et états. L'inspecteur du DC/DC permet d'éditer tous les points puissance/rendement. La loi personnalisée exprime `Pin` à partir de `Pout` avec des nombres, les quatre opérations et des parenthèses, sans moteur de script. Les déplacements et modifications passent par les commandes annulables/rétablissables de la couche application.

Une connexion se crée directement en faisant glisser la souris depuis un port vers un autre. Elle possède deux extrémités symétriques : le sens électrique est déduit des ports, pas mémorisé par la connexion. Une sortie accepte plusieurs connexions, une entrée une seule. Un dépôt libre ou refusé crée une terminaison pendante, signalée par une croix rouge et par un résultat `Incomplete`. La croix peut être glissée vers un port compatible pour terminer le raccordement. Le routage orthogonal est conservé par connexion.

Un `Ctrl+clic` sur une connexion sélectionne son rail global. Chaque rail possède un label unique : il est dérivé automatiquement de sa tension (`12V`, `-5V`, `3.3V`) ou prend provisoirement la forme `Rail`, avec suffixe en cas de collision. L'inspecteur permet de remplacer ce label, affiche l'identifiant technique, le producteur, le nombre de connexions ainsi que les puissance et courant agrégés. Une seule étiquette déplaçable est dessinée par rail et sa position est persistée.

Le panneau « Scénarios » permet de créer plusieurs chronologies indépendantes, de régler leur marge, puis d'ajouter, modifier, retirer et réordonner leurs segments `mode + durée`. Des segments consécutifs peuvent être regroupés dans un bloc répété local, non imbriqué, dont le multiplicateur est éditable ; le bloc reste une seule unité pour le déplacement et l'undo/redo. Sa bande compacte affiche la séquence développée. Une fenêtre non modale « Analyse de puissance » sélectionne séparément les objets et les mesures globales Pin/Pout/Pertes. Une couleur persistante identifie chaque objet et le style du trait distingue la mesure ; les limites compatibles sont tracées en tirets et les dépassements sont détaillés. Cette fenêtre peut capturer un instantané nommé et comparer ensuite l'énergie et les pics courants à cette référence, avec écarts absolus et relatifs.

Le panneau « Profils d'analyse » permet d'activer un jeu de seuils sans modifier le schéma : courant et puissance maximaux des sources, dissipation maximale des composants et conteneurs, et puissance maximale du système. Un dépassement place l'analyse en `Warning` sans bloquer le calcul.

Les conteneurs regroupent explicitement des composants et peuvent former une hiérarchie sans cycle. Leur cadre s'ajuste automatiquement à leurs descendants avec une marge configurable et affiche leurs puissances agrégées. Leur nom, parent, marge, membres, état et résultats agrégés sont rassemblés dans l'inspecteur « Propriétés », comme ceux des autres objets du schéma. Basculer un conteneur OFF ou ON applique le même état à tous ses descendants dans l’état courant. L’opération est annulable en une fois. Le panneau Modes permet de consulter les états et la puissance système des modes enregistrés, de charger un mode dans l’état courant ou d’y enregistrer explicitement la configuration du schéma.

Un composant sélectionné peut être supprimé avec l'action « Supprimer ». La commande retire atomiquement ses ports, ses connexions, les rails devenus vides, ses états dans les modes, son appartenance aux conteneurs, ses seuils d'analyse et ses données graphiques. L'ensemble peut être annulé ou rétabli en une seule opération.

La sauvegarde `.pbt` conserve séparément les rails, leurs labels automatiques ou manuels, les connexions identifiées, leur disposition graphique, les composants et leurs lois, les modes, les scénarios et leurs blocs répétés, les profils d'analyse, les réglages des courbes et les résultats détaillés des instantanés. La fenêtre d'analyse expose aussi les connexions complètes sous un libellé lisible `rail — producteur → consommateur` et exporte les séries visibles dans un classeur `.xlsx` généré directement au format OOXML, sans bibliothèque tierce. Cette version ouvre les fichiers .pbt autonomes.

Après une première sauvegarde normale, un projet modifié est également autosauvegardé toutes les 30 secondes dans un fichier distinct. L'application propose sa récupération au prochain démarrage ou à la prochaine ouverture. Le fichier principal n'est remplacé qu'après une sauvegarde normale réussie, qui supprime alors l'autosave.

Les recalculs automatiques sont temporisés puis exécutés hors du thread de l'interface sur un instantané du projet. Si une nouvelle modification survient pendant un calcul, son résultat devenu obsolète est ignoré.

Quatre suites de tests couvrent séparément le domaine, la persistance, les commandes applicatives et la présentation. La suite de présentation lance Qt en mode hors écran afin de vérifier le démarrage, le recalcul asynchrone et les widgets essentiels sans dépendre d'un serveur graphique ni d'une interaction manuelle.

Le menu `Aide` donne accès au manuel utilisateur hors ligne, aux mentions légales et à la version de l’application. Le raccourci `F1` ouvre directement la rubrique correspondant à la fenêtre active.

## Licence et assistance par IA

Copyright © 2026 Yann Parot. Le projet est distribué sous licence `LGPL-3.0-or-later`; les textes complets se trouvent dans `LICENSES/`.

Le logiciel a été développé avec l’assistance de systèmes d’intelligence artificielle générative. Certaines parties du code ou de la documentation peuvent avoir été produites partiellement ou entièrement par IA, puis examinées et intégrées sous la responsabilité éditoriale humaine du mainteneur. L’IA n’est ni auteur ni titulaire du copyright. Le logiciel est fourni sans garantie dans les limites permises par la loi. Voir [NOTICE.md](NOTICE.md) pour la déclaration complète.

## Compilation

Prérequis : compilateur C++20, CMake 3.25 ou supérieur et Qt 6.8 ou supérieur avec Core, Widgets et Test.

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

Sous Windows avec l'installation Qt de développement prévue, les presets permettent également :

```sh
cmake --preset windows-qt-mingw-debug
cmake --build --preset windows-qt-mingw-debug
ctest --preset windows-qt-mingw-debug

cmake --preset windows-qt-mingw-release
cmake --build --preset windows-qt-mingw-release
cpack --preset windows-qt-mingw-release
```

Le paquet ZIP Release contient l'exécutable et les bibliothèques Qt nécessaires grâce au script de déploiement généré par Qt/CMake.

## Documents de référence

- [Architecture](docs/architecture.md)
- [Modèle de domaine](docs/domain-model.md)
- [Calcul de puissance](docs/power-calculation.md)
- [Scénarios de référence](docs/reference-scenarios.md)
- [Décisions d'architecture](docs/decisions/README.md)
