<!-- SPDX-FileCopyrightText: 2026 Yann Parot -->
<!-- SPDX-License-Identifier: LGPL-3.0-or-later -->
<!-- Developed with generative AI assistance; see NOTICE.md. -->

# ADR 0024 — Conteneur projet autonome et archives ODB++

## Décision

Le fichier `.pbt` est un ZIP qui contient `project.json` et une entrée `odb/<sha256>.zip` par archive ODB++ référencée. Les blocs conservent leur empreinte, leur step et leurs données PowerBudgetTool dans le JSON. Les archives source gardent leurs octets d’origine et sont dédupliquées par empreinte. Les sources absentes ou dont l’empreinte diverge empêchent l’ouverture ou l’écriture d’un projet autonome.

L’import analyse et conserve les mêmes octets. L’ouverture vérifie les archives puis les place dans un dossier de travail temporaire. ODBDesign ouvre le ZIP temporaire lors du premier affichage de la carte. Le cache cuivre du SDK est séparé et recalculable.

La sauvegarde et l’autosave écrivent chacun un conteneur autonome avec remplacement atomique. Les ZIP ODB++ déjà compressés sont copiés sans recompression. L’autosave d’un projet réécrit néanmoins les sources référencées. Chaque archive est limitée à 128 Mio, comme à l’import, et le conteneur à 1 Gio de données.

L’application ouvre uniquement le format `.pbt`. La reprise des anciens fichiers `.pbt.json` relève de la version précédente. La décision 0025 retire la géométrie cuivre du JSON et l’ancien rendu. Les conteneurs .pbt qui contiennent encore ces champs restent lisibles.
