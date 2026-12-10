<!-- SPDX-FileCopyrightText: 2026 Yann Parot -->
<!-- SPDX-License-Identifier: LGPL-3.0-or-later -->
<!-- Developed with generative AI assistance; see NOTICE.md. -->

# ADR 0023 — Palette et légende de la vue dissipative

## Décision

Conserver la palette C validée pour la vue dissipative. Les cinq couleurs sont réparties uniformément de zéro au maximum de densité de l’analyse affichée.

| Position | Couleur |
|---|---|
| 0 % | #3565F2 |
| 25 % | #22B8E6 |
| 50 % | #31C96B |
| 75 % | #FFD43B |
| 100 % | #EF2B2D |

Le substrat, les composants associés et la légende partagent la même échelle. La barre verticale affiche cinq graduations en mW/mm². Les composants non associés et leur échantillon dans la légende reprennent le gris à 70 % d’opacité de la vue physique. Lorsque le maximum vaut zéro, la légende affiche un seul échantillon de densité à 0 mW/mm² accompagné de l’échantillon gris.

ODBDesign 0.2.1 identifie le placement survolé. En vue dissipative, PowerBudgetTool fournit l’infobulle à partir du résultat courant et vérifie l’identité complète du placement. Le texte indique la cible associée, la puissance, la surface et la densité, ou précise que le composant est non associé.
