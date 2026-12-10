<!-- SPDX-FileCopyrightText: 2026 Yann Parot -->
<!-- SPDX-License-Identifier: LGPL-3.0-or-later -->
<!-- Developed with generative AI assistance; see NOTICE.md. -->

# ADR 0022 — Réglages d’affichage ODB++ exposés dans PowerBudgetTool

## État

Acceptée pour ODBDesign 0.2.0. Les valeurs initiales générales figurent dans l’ADR 0021.

| Nº | Réglage | Décision |
|---|---|---|
| 1 | Composants affichés | L’utilisateur choisit les composants dans la configuration de la carte. PowerBudgetTool transmet les placements inclus au widget. Aucune commande globale de visibilité. |
| 2 | Repères | Conserver la commande **Repères**. |
| 3 | Broches | Masquées. Aucune commande de visibilité des broches. |
| 4 | Contours | Mode détaillé du SDK, avec son repli sur l’enveloppe. Aucun sélecteur de mode ni éditeur de contours dans cet incrément. |
| 5 | Face et orientation | La couche active détermine la face des composants et l’orientation. Aucune commande indépendante de miroir ou d’affichage simultané des deux faces. |
| 6 | Step ODB++ | Utiliser le step de l’import. Aucun sélecteur de step. |
| 7 | Gestes et cadrage | Conserver la sélection au clic, l’ajustement à la carte, le centrage et le zoom sur la sélection. PowerBudgetTool fixe les permissions. |
| 8 | Couche cuivre active | Conserver le sélecteur de couche et les commandes précédente et suivante. |
| 9 | Visibilité du cuivre | Conserver **Cuivre** dans les deux vues. Activé à l’ouverture en vue physique, désactivé en vue dissipative. |
| 10 | Superposition du cuivre | Une seule couche active. Aucune commande de superposition. |
| 11 | Opacité du cuivre | Fixe à 100 %. Aucun réglage d’opacité. |
| 12 | Opacité par couche | Aucun réglage par couche et aucune commande de liaison des opacités. |
| 13 | Visibilité des perçages et vias | Exposer une commande **Perçages et vias**, activée à l’ouverture. |
| 14 | Diamètre minimal des perçages et vias | Exposer un seuil en mm, initialisé à 0 mm. |
| 15 | Fond et remplissage des perçages | Exposer une couleur commune. Valeur par défaut : blanc `#FFFFFF`. |
| 16 | Substrat physique | Exposer la couleur du substrat en vue physique. Valeur par défaut : vert foncé `#153C33`. En vue dissipative, la chaleur résiduelle pilote la couleur. |
| 17 | Cuivre | Exposer la couleur du cuivre. Valeur par défaut : doré `#D99B00`. |
| 18 | Surlignage de la sélection | Exposer la couleur de surlignage. Valeur par défaut : vert `#00C878`. |
| 19 | Couleur par placement | La vue dissipative attribue la couleur selon la heatmap. La vue physique remplit les composants en gris à 70 % d’opacité. PowerBudgetTool fixe ces valeurs. |
| 20 | Palette utilisateur | Regrouper les quatre couleurs dans **Couleurs de la carte…** avec une commande de réinitialisation. La palette s’applique à toutes les cartes du poste et est conservée dans QSettings. |
| 21 | Durée de vie des options d’affichage | Les repères, le cuivre, les perçages et leur seuil sont temporaires. À la réouverture de la fenêtre, reprendre les valeurs de l’ADR 0021. |
| 22 | Édition du stackup | La variante et les corrections de matériau et d’épaisseur sont enregistrées dans le projet. La coupe en offre un aperçu. |
| 23 | Taux cuivre et traversées dans la coupe | PowerBudgetTool alimente automatiquement la coupe à partir de la carte et du cache. |
| 24 | Export de la carte | Exposer **Exporter la carte…** en PNG, JPG et SVG lorsque la carte est affichée par ODBDesign. Le SDK cadre la carte entière et préserve le cadrage de travail. |
| 25 | Export du stackup | Exposer **Exporter la coupe…** en PNG, JPG et SVG dans **Couches et stackup ODB++**. |
| 26 | Cache cuivre | Gestion automatique du cache disque et mémoire. Aucune commande dédiée. |
