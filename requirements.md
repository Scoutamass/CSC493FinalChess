## Functional Requirements
All functional requirements are built on those coming before them, I can't do any of this out of order.

1. Displaying Chess board and pieces
The board should display and the pieces should be lined up on the board and all look different and recognizable

3. Moving pieces
You can move pieces and they will snap to the board spaces

4. Legal Move checking
You can only move pieces to places they're normally allowed to move

5. Niche moves(en pessant...)
All chess moves are possible, not just basic ones

6. The AI picks moves
You can play a(probably very easy) game against the AI

7. The AI picks "good" moves(evaluated moves)
The AI uses a minimax algorithm to choose moves, and selects reasonable ones most of the time

8. The AI can play itself
You can watch the AI play a game against itself

9. The AI gets better when it plays itself
The weights for the AI are changed and tested to make it better when it plays itself, so it should start games differently when playing itself and will pick better moves after being left on for long enough

11. The best AI from a session is saved
There is a file saved with the current best weights for the AI

## Non-Functional Requirements

1. The AI has many random or built in scenarios that it plays against itself in instead of playing a game from the start to train
2. Square highlighting for danger and possible moves
3. The board could be nice colors
4. The pieces could be images instead of shapes
