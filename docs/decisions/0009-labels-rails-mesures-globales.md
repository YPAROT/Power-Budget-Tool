# 0009 — Labels automatiques et mesures globales

État : Acceptée

## Contexte

Les UUID de rails ne sont pas adaptés à l'affichage fonctionnel. Dans la fenêtre d'analyse, répéter chaque objet pour Pin, Pout et Pertes rend également la sélection difficile à parcourir.

## Décision

- Tout rail possède un label unique, automatique ou manuel.
- Le label automatique provient de la tension signée et suit ses évolutions ; sans producteur il utilise `Rail`.
- Les collisions reçoivent les suffixes `-1`, `-2`, etc.
- Un nom utilisateur est préservé et un renommage vide réactive l'automatisme.
- L'analyse persiste une visibilité et une couleur par objet, puis trois sélections globales Pin/Pout/Pertes par scénario.
- La couleur identifie l'objet et le style du trait identifie la mesure.

## Conséquences

Le format passe en version mineure 4.2. Les anciens rails sans label reçoivent un label automatique à l'ouverture. Les composants et conteneurs visibles produisent zéro à trois courbes selon les mesures globales ; système, sources et rails gardent une mesure unique.

## Visibilité dans le schéma

L’option générale du menu Affichage est une préférence de poste. La visibilité de chaque étiquette est une propriété de présentation du rail, enregistrée dans le projet par le champ facultatif `labelVisible`. En l’absence du champ, l’étiquette est affichée lorsque l’option générale est active.
