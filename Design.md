Main loop:  
paint the window  
AI moves a piece  
|   Generate future moves for the given time(hard coded, currently 500ms)  
|   |   Generate list of all legal moves  
|   |   |   loop through every square  
|   |   |   depending on the piece in that square, make a list of possible moves  
|   |   |   rule out moves that put you in check  
|   |   append list of legal moves as children to the current node  
|   |   repeat on every leaf until time runs out(will eventually be smarter about which leaves to explore)  
|   score each move in the tree  
|   |   score each leaf in the tree based on material and board state(weights are currently hard coded)  
|   |   propagate scores up the tree, taking highest scores for the player making that move  
|   make the move with the highest score  
if the game is over: reset the board  
