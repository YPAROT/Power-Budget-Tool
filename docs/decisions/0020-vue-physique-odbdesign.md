<!-- SPDX-FileCopyrightText: 2026 Yann Parot -->
<!-- SPDX-License-Identifier: LGPL-3.0-or-later -->
<!-- Developed with generative AI assistance; see NOTICE.md. -->

# ADR 0020 — Vue physique ODBDesign

La présentation lie le SDK ODBDesign 0.1.0 et ouvre l’archive source pour afficher la carte physique. Le lecteur de la persistance continue de produire le modèle de carte utilisé par le projet. Le rendu de secours utilise la géométrie enregistrée dans ce modèle. En vue dissipative, la présentation applique au widget la couleur du substrat et les couleurs des placements à partir des résultats de `ProjectService`. Les deux vues utilisent les contours natifs de l’archive.

Le chemin de l’archive est conservé en mémoire pendant la session. Pour relocaliser la source, la fenêtre vérifie son SHA-256 contre l’empreinte enregistrée lors de l’import. Le modèle et le format du projet restent indépendants du SDK.

La table se synchronise avec les identifiants de placement du SDK dans le step et sur la face actifs. Seules les références non ambiguës et incluses dans la configuration du projet sont sélectionnables dans la vue physique.

La boîte de dialogue des couches affiche un aperçu `StackupWidget` construit depuis la variante et les valeurs de la table. Le widget reçoit les taux cuivre connus et les traversées de perçage lorsque l’archive est chargée. Les modifications de matériau et d’épaisseur sont enregistrées par la commande projet existante.

Le SDK 0.2.0 conserve le rendu des contours ODB++ détaillés avec repli sur l’enveloppe. PowerBudgetTool utilise les permissions d’interaction du widget pour désactiver la sélection du cuivre au clic et dans le menu contextuel.

La décision 0025 retire la scène de secours et confie la géométrie de rendu au SDK.
