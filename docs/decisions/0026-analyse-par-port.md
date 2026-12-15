# 0026 — Analyse hiérarchique par port

Les courbes d’un scénario sont sélectionnées depuis les objets du schéma. Les branches Entrées et Sorties d’un composant ou d’un bloc donnent accès à ses ports par leur identifiant stable. Le rail reste un repère de recherche. Les conteneurs conservent leur rôle de présentation et leurs résultats agrégés.

Le moteur calcule les flux des ports pour chaque segment. Pour les ports publiés, le sens et la face du port déterminent les charges situées en aval. Ainsi, plusieurs blocs raccordés au même rail mesurent chacun la puissance effectivement reçue, tandis que le producteur mesure le total distribué. Les flux sont des résultats du domaine, partagés par le graphique, les instantanés et l’export XLSX.

La puissance et le courant sont deux réglages indépendants par scénario. Ils partagent la couleur de leur port et utilisent des échelles distinctes lorsque les deux unités sont affichées. Les réglages Pin, Pout et Pertes continuent à piloter les agrégats.

Les résultats par port et les réglages sont des champs optionnels du projet. Les anciennes sélections de rails et de connexions restent lisibles dans le fichier, mais sont inactives dans l’arbre. Leur remplacement par un port dépend du point de mesure recherché. Les instantanés plus anciens conservent leurs données historiques et signalent une mesure par port comme absente de la référence.
