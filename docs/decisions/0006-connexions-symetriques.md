# ADR 0006 — Connexions symétriques appartenant à un rail

## Décision

Une `Connection` est une liaison autonome identifiée entre deux extrémités `endpointA` et `endpointB`. Ces extrémités sont symétriques : aucun rôle source ou charge n'est stocké dans la connexion. Le rôle électrique est exclusivement déduit de la direction du `Port` raccordé.

Un `Rail` regroupe des connexions partageant une même sortie productrice. Une sortie peut être utilisée par plusieurs connexions ; une entrée ne peut être utilisée que par une seule connexion. Une connexion peut conserver une extrémité pendante et reste alors membre de son rail.

Le routage et les positions pendantes sont stockés dans un `ConnectionLayout` indexé par `ConnectionId`. La sélection et la réaffectation portent sur une connexion, tandis que la sélection globale d'un rail ne sert qu'à mettre en évidence son ensemble de connexions.

## Conséquences

L'ordre A/B n'affecte ni la validation ni le calcul. Une réaffectation vers une autre sortie transfère uniquement la connexion concernée vers le rail de cette sortie, ou crée un nouveau rail. Un rail devenu vide est supprimé. Le format JSON passe directement en version majeure 3 ; aucune compatibilité avec les formats de développement 1 et 2 n'est assurée.
