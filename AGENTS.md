# Consignes de développement

Ces règles s'appliquent à l'ensemble du dossier `PowerBudgetTool-v2`.

## Principes obligatoires

- Lire `README.md`, `docs/architecture.md`, `docs/domain-model.md` et `docs/power-calculation.md` avant toute modification structurante.
- Utiliser C++20 et CMake. Ne pas ajouter qmake.
- Conserver `src/domain` indépendant de Qt, de l'interface graphique et de la sérialisation.
- Ne placer aucune règle de calcul dans un widget, une scène graphique ou une classe de persistance.
- Référencer les entités métier avec des identifiants stables, jamais avec un pointeur d'interface, un index de tableau ou un nom affiché.
- Représenter les connexions dans le domaine ; ne jamais les déduire de coordonnées graphiques.
- Faire passer les modifications du schéma par les cas d'usage ou commandes de `src/application`.
- Retourner des diagnostics structurés pour les entrées invalides ; ne pas corriger silencieusement les données métier.
- Ne pas introduire de compatibilité `.pbp` sans nouvelle décision d'architecture explicite.
- Consigner toute décision durable qui modifie les frontières, le modèle ou le format de projet dans `docs/decisions`.

## Conventions C++

- Préférer les valeurs et les types à durée de vie explicite aux pointeurs propriétaires bruts.
- Utiliser RAII et les types standards pour le domaine.
- Éviter les singletons et l'état global mutable.
- Employer des types métier pour les identifiants, puissances, tensions, courants, rendements et durées lorsque cela empêche une confusion d'unités.
- Rendre les fonctions de calcul déterministes et sans effet de bord observable.
- Ne pas exposer de conteneur interne mutable depuis une API publique.
- Les noms de code sont en anglais ; la documentation utilisateur peut rester en français.

## Tests et validation

- Toute règle métier ajoutée ou corrigée doit avoir un test unitaire portant sur son comportement observable.
- Commencer par les scénarios de `docs/reference-scenarios.md`.
- Tester explicitement les valeurs limites et les diagnostics : tension invalide, rendement nul ou supérieur à 1, puissance négative, port obligatoire non connecté, cycle et référence absente.
- Les tests du domaine ne doivent pas lancer `QApplication`.
- Les tests de persistance vérifient au minimum l'aller-retour et le rejet d'une version inconnue.
- Exécuter les tests concernés après chaque changement ; exécuter la suite complète avant de considérer une tâche terminée.
- Ne pas affaiblir un test pour faire accepter une implémentation incorrecte.
- Toute fenêtre ou panneau majeur doit rester accessible depuis un menu, même après fermeture.
- Toute nouvelle interaction graphique doit être testable sur la plateforme Qt `offscreen` et ne doit pas détourner les gestes réservés aux ports, connexions ou composants.
- Stocker les préférences de poste dans `QSettings`; ne jamais les ajouter au JSON du projet. Inversement, ne jamais placer un choix métier persistant uniquement dans `QSettings`.
- Ne pas persister globalement un UUID actif, une sélection de projet ou une transformation de caméra.

## Limites de la première phase

- Ne pas ajouter d'interface graphique avant que le modèle, la validation et les scénarios de calcul soient testés.
- Ne pas recopier une classe de la V1. Une logique utile peut être réimplémentée seulement après comparaison avec les règles documentées.
- Ne pas inventer une règle électrique absente des documents : créer ou mettre à jour une ADR, puis adapter la spécification avant le code.

## Commandes de vérification cibles

Ces commandes deviendront obligatoires dès que les cibles correspondantes existeront :

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build --output-on-failure
```
