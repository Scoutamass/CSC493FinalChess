#include "SDL2-2.28.5/include/SDL.h"
#undef main
#include "SDL2-2.28.5/include/SDL_timer.h"
#include <vector>
#include <utility>
#include <iostream>
#include <time.h>
#include <stdlib.h>
#include <thread>
#include <mutex>

using namespace std;

const int BOARDS = 2000000;//Number of Boards in the Global List
unsigned char boards[BOARDS][9][8];//0 is Main Board, 1 is Saved Board for Training, Pieces are Represented as e02mwppp, 9th row is white king pos and black king pos
int boardNum = 2;//First Unused Board
mutex boardMut;//For Making boardNum Thread Safe

int newBoard()
{
	boardMut.lock();
	if(boardNum >= BOARDS)
	{
		cout << "too many boards\n";
		exit(-1);
	}
	int b = boardNum;
	boardNum++;
	boardMut.unlock();
	return b;
}

inline bool isWhite(unsigned char p)
{
	return (p & 0b1000) > 0;
}

inline bool isMoved(unsigned char p)
{
	return (p & 0b10000) > 0;
}

inline bool isMoved2(unsigned char p)
{
	return (p & 0b100000) > 0;
}

inline bool isPiece(unsigned char p)
{
	return (p & 0b10000000) > 0;
}

inline unsigned char pieceID(unsigned char p)
{
	return p & 0b111;
}

struct move
{
	int startX;
	int startY;
	int endX;
	int endY;
};


SDL_Window* screen;//Window to Display
SDL_Renderer* renderer;//Renderer for screen
int screenHeight = 1080;//Height of the Window
int screenWidth = 1920;//Width of the Window
int squareSize = (min(screenWidth, screenHeight) - 10)/8;//Size of the Squares on the Board
int pieceSize = 7 * squareSize/12;//Default Size for Pieces, Used for Drawing Them
int piecePadding = (squareSize - pieceSize)/2;//Empty Space to Leave Around Pieces, Used for Drawing
int boardLeft = 420;//X Coordinate of the Lef Side of the Board
int boardTop = 20;//Y Coordinate of the Top Side of the Board
int screenX = 0;//X Position of the Window on the Screen
int screenY = 0;//Y Position of the Window on the Screen
int mouseX = 0;//X Position of the Mouse
int mouseY = 0;//Y Position of the Mouse

int selectedX = -1;//X Position of the Selected Square on the Board
int selectedY = -1;//Y Position of the Selected Square on the Board
bool clicking = false;//Whether the Mouse is Currently Being Clicked
struct move lastMove = {-1, -1, -1, -1};//The Last Move that Was Made

struct move lastWhite = {-1, -1, -1, -1};//The Last Move White Made
struct move lastBlack = {-1, -1, -1, -1};//The Last Move Black Made
bool whiteRepeat = false;//Whether White's Last Move was a Repeat
bool blackRepeat = false;//Whether Black's Last Move was a Repeat
const int TURN_LIMIT = 200;//Number of Turns Until the Game is Declared a Draw
int turnCount = 0;//Number of Turns in the Current Game

bool white = true;//White's Turn = true, Black Turn = false

bool whiteBot = true;//Whether White is Controlled by a Bot
bool blackBot = true;//Whether Black is Controlled by a Bot

bool swapped = false;//Whether the Black and White Brains are Currently Swapped
int whiteWins = 0;//Number of Times the Current White Brain Has Won
int blackWins = 0;//Number of Times the Current Black Brain Has Won
int draws = 0;//Number of Draws There Have Been
bool whiteWin = false;//If White Won
bool blackWin = false;//If Black Won
bool draw = false;//If the Game is a Draw

struct brain//Struct for Holding the Weights for a bot
{
	int pieces[6];//Pawn, Rook, Knight, Bishop, Queen, King
	int forward;//Points for Having Pieces Further Forward
	int kingMoved;//Points for Having an Unmoved King
	int check;//Points for Putting the Opponent in Check
	int center;//Points for Controlling the Center of the Board
};

const int maxRand = 20;//Minimum Number of Random Moves at the Beginning of a Game
const int minRand = 5;//Maximum Number of Random Moves at the Beginning of a Game
int randMoves = 0;//Number of Random Moves at the Beginning of a Game

const int games = 250;//How Many Games Until a Winner is Declared
const int cutoff = 10;//How Many Games to win by to End Early

const int minChanges = 3;//Minimum Number of Attributes to Change When Mutating a Bot
int whiteRand = 0;//Number of Random Moves White has Done
int blackRand = 0;//Number of Random Moves Black has Done
const double muteChance = 0.25;//The Chance a Specific Attribute Gets Changed When Mutating a Bot
const int addWeight = 2;//Maximum Additive Change When Mutating a Bot
const int multWeight = 10;//reciprocal, Maximum Multiplicative Change When Mutating a Bot
brain whiteBrain = {{1384, 5048, 2798, 2335, 9993, 0}, 5, 27, 45, 68};//Brain Controlled White's Pieces
brain blackBrain = whiteBrain;//Brain Controlling Black's Pieces

int buildTime = 0;//Time Spend Constructing Tree of Moves
int scoreTime = 0;//Time Spent Scoring Tree of Moves
int turns = 0;//Number of Time a Bot has Run
double buildRatio = 0.5;//Ratio of Time Spent Building to Total Time Spent Thinking About Moves

bool danger(int checkX, int checkY, int b, bool white, int ignoreX = -1, int ignoreY = -1, int blockX = -1, int blockY = -1);//Returns True if (checkX, checkY) is threatened by !<white>, Assuming (ignoreX, ignoreY) is empty and (blackX, blackY) has a piece in it

bool check(int b, bool white, int ignoreX = -1, int ignoreY = -1, int blockX = -1, int blockY = -1)//Returns True if <White> King is in Danger, Assuming (ignoreX, ignoreY) is empty and (blackX, blackY) has a piece in it
{
	if(white) return danger(boards[b][8][0], boards[b][8][1], b, white, ignoreX, ignoreY, blockX, blockY);
	return danger(boards[b][8][2], boards[b][8][3], b, white, ignoreX, ignoreY, blockX, blockY);
}

bool check()//Returns if the Current Boardstate is in Check
{
	return check(0, white);
}

bool validMove(int b, int x, int y, int c, int r)//Return True if the Move is Allowed
{
	if(x == c && y == r) return false;//Can't Move Nowhere
	unsigned char p = boards[b][x][y];//The Moving Piece
	if(!isPiece(p)) return false;
	if(isPiece(boards[b][c][r]) && isWhite(boards[b][x][y]) == isWhite(boards[b][c][r])) return false;//Can't take your Own Pieces
	switch(pieceID(p))//Break if the Piece Can Move Like That for Further Checks
	{
		case 0://Pawn
		{
			if(x == c && ((isWhite(boards[b][x][y]) && r == y - 2) || (!isWhite(boards[b][x][y]) && r == y + 2)) && !isPiece(boards[b][c][r]) && !isPiece(boards[b][c][r + (isWhite(boards[b][x][y]) ? 1 : -1)]) && !isMoved(p)) break;//Double Moves

			if(!isPiece(boards[b][c][r]) && x == c && ((isWhite(boards[b][x][y]) && r == y - 1) || (!isWhite(boards[b][x][y]) && r == y + 1))) break;//Normal Moves

			if(isPiece(boards[b][c][r]) && isWhite(boards[b][c][r]) != isWhite(boards[b][x][y]) && ((isWhite(boards[b][x][y]) && r == y - 1) || (!isWhite(boards[b][x][y]) && r == y + 1)) && abs(x - c) == 1) break;//Captures

			if(abs(x - c) == 1 && ((isWhite(boards[b][x][y]) && r == y - 1) || (!isWhite(boards[b][x][y]) && r == y + 1)) && isPiece(boards[b][c][y]) && isWhite(boards[b][c][y]) != isWhite(boards[b][x][y]) && pieceID(boards[b][c][y]) == 1 && isMoved2(boards[b][c][y])) break;//En Pessant
			return false;
			break;
		}
		case 1://Rook
		{
			bool done = false;
			if(x == c)//Vertical
			{
				int step = r - y;
				step/=abs(step);//Normalize step
				for(int checkY = y + step; checkY != r + step && !done; checkY += step)
				{
					if(isPiece(boards[b][x][checkY]) && isWhite(boards[b][x][checkY]) == isWhite(boards[b][x][y])) return false;//Can't Take Your Own Pieces
					if(checkY == r) break;
					if(isPiece(boards[b][x][checkY])) return false;//Blocked
				}
			}
			else if(y == r)//Horizontal
			{
				int step = c - x;
				step/=abs(step);//Normalize step
				for(int checkX = x + step; checkX != c + step && !done; checkX += step)
				{
					if(isPiece(boards[b][checkX][y]) && isWhite(boards[b][checkX][y]) == isWhite(boards[b][x][y])) return false;//Can't Take Your Own Pieces
					if(checkX == c) break;
					if(isPiece(boards[b][checkX][y])) return false;//Blocked
				}

			}
			else return false;
			break;
		}
		case 2://Knight
		{
			if(isPiece(boards[b][c][r]) && isWhite(boards[b][c][r]) == isWhite(boards[b][x][y])) return false;//Can't Take Your Own Pieces
			if(abs(y - r) + abs(x - c) != 3 || (x - c) == 0 || (y - r) == 0) return false;
			break;
		}
		case 3://Bishop
		{
			if(abs(c - x) != abs(r - y) || r - y == 0) return false;//Diagonals only
			int stepY = r - y;
			stepY/=abs(stepY);//Normalize step
			int stepX = c - x;
			stepX/=abs(stepX);//Normalize step
			for(int diff = 1; true; diff++)
			{
				if(x + diff * stepX < 0 || x + diff * stepX >= 8 || y + diff * stepY < 0 || y + diff * stepY >= 8) return false;//Off the Board
				if(isPiece(boards[b][x + diff * stepX][y + diff * stepY]) && isWhite(boards[b][x + diff * stepX][y + diff * stepY]) == isWhite(boards[b][x][y])) return false;//Can't Take Your Own Pieces
				if(y + diff * stepY == r) break;
				if(isPiece(boards[b][x + diff * stepX][y + diff * stepY])) return false;//Blocked
			}
			break;
		}
		case 4://Queen
		{
			bool done = false;
			if(abs(c - x) == abs(r - y))//Diagonal
			{
				int stepY = r - y;
				stepY/=abs(stepY);//Normalize step
				int stepX = c - x;
				stepX/=abs(stepX);//Normalize step
				for(int diff = 1; !done; diff++)
				{
					if(x + diff * stepX < 0 || x + diff * stepX >= 8 || y + diff * stepY < 0 || y + diff * stepY >= 8) return false;//Off the Board
					if(isPiece(boards[b][x + diff * stepX][y + diff * stepY]) && isWhite(boards[b][x + diff * stepX][y + diff * stepY]) == isWhite(boards[b][x][y])) return false;//Can't Take Your Own Pieces
					if(y + diff * stepY == r) break;
					if(isPiece(boards[b][x + diff * stepX][y + diff * stepY])) return false;//Blocked
				}
			}else if(x == c)//Vertical
			{
				int step = r - y;
				step/=abs(step);//Normalize step
				for(int checkY = y + step; checkY != r + step && !done; checkY += step)
				{
					if(isPiece(boards[b][x][checkY]) && isWhite(boards[b][x][checkY]) == isWhite(boards[b][x][y])) return false;//Can't Take Your Own Pieces
					if(checkY == r) break;
					if(isPiece(boards[b][x][checkY])) return false;//Blocked
				}
			}
			else if(y == r)
			{
				int step = c - x;
				step/=abs(step);//Normalize step
				for(int checkX = x + step; checkX != c + step && !done; checkX += step)
				{
					if(isPiece(boards[b][checkX][y]) && isWhite(boards[b][checkX][y])== isWhite(boards[b][x][y])) return false;//Can't Take Your Own Pieces
					if(checkX == c) break;
					if(isPiece(boards[b][checkX][y])) return false;//Blocked
				}

			}
			else return false;
			break;
		}
		case 5://King
		{
			if(isPiece(boards[b][c][r]) && isWhite(boards[b][c][r]) == isWhite(boards[b][x][y])) return false;//Can't Take Your Own Pieces
			if(abs(x - c) + abs(y - r) > 2) return false;//Can only move 1 space at a time
			if(abs(x - c) == 2 && y == r && isMoved(p) == false)//Castle
			{
				int step = -(x - c)/2;//Direction
				int rookX = 0;
				if(step == 1) rookX = 7;
				if(isPiece(boards[b][x + step][y])) return false;//Blocked
				if(isPiece(boards[b][x + step + step][y])) return false;//Blocked
				if(rookX == x + 4 * step && isPiece(boards[b][x + 3 * step][y])) return false;//Blocked Queenside
				if(!isPiece(boards[b][rookX][y]) || isMoved(boards[b][rookX][y]) == true) return false;//No Rook or Rook Moved
				if(danger(x, y, b, isWhite(boards[b][x][y]))) return false;//Crossing Through Check
				if(danger(x + step, y, b, isWhite(boards[b][x][y]))) return false;//Crossing Through Check
				if(danger(x + step + step, y, b, isWhite(boards[b][x][y]))) return false;//Crossing Through Check
				if(rookX == x + 4 * step && danger(x + 3 * step, y, b, isWhite(boards[b][x][y]))) return false;//CrossingThrough Check Queenside
				break;
			}
			if(abs(x - c) > 1 || abs(y - r) > 1) return false;//Too Far
			break;
		}
	}

	if(pieceID(boards[b][x][y]) == 5 ? danger(c, r, b, isWhite(boards[b][x][y]), x, y) : check(b, isWhite(boards[b][x][y]), x, y, c, r)) return false;//Puts you in Check
	return true;
}	 

void paint(unsigned char p, int x, int y)//Paints One Piece
{
	if(isWhite(p)) SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
	else SDL_SetRenderDrawColor(renderer, 75, 75, 75, 255);
	SDL_Rect r;
	switch(pieceID(p))
	{
		case 0://Pawn
		{
			r = {x * squareSize + boardLeft + piecePadding, y * squareSize + boardTop + piecePadding + pieceSize * 3/4, pieceSize, pieceSize/4};//Base
			SDL_RenderFillRect(renderer, &r);
			r = {x * squareSize + boardLeft + piecePadding + pieceSize/3, y * squareSize + boardTop + piecePadding * 9/10, pieceSize/3, pieceSize};//Pole
			SDL_RenderFillRect(renderer, &r);
			break;
		}
		case 1://Rook
		{
			r = {x * squareSize + boardLeft + piecePadding + pieceSize/8, y * squareSize + boardTop + piecePadding + (3 * pieceSize/4)/7, 3 * pieceSize/4, 6 * pieceSize/7};//Base
			SDL_RenderFillRect(renderer, &r);

			for(int i = 0; i < 3; i++)//Top Blocks
			{
				r = {x * squareSize + boardLeft + piecePadding + pieceSize/8 + i * 3 * pieceSize/2/7, y * squareSize + boardTop + piecePadding, (3 * pieceSize/4)/7, pieceSize/7 + 1};
				SDL_RenderFillRect(renderer, &r);
			}
			r = {x * squareSize + boardLeft + piecePadding + pieceSize/8 + 3 * pieceSize/4 - (3 * pieceSize/4)/7, y * squareSize + boardTop + piecePadding, (3 * pieceSize/4)/7, pieceSize/7 + 1};//Last Block
			SDL_RenderFillRect(renderer, &r);
			break;
		}
		case 2://Knight
		{
			r = {x * squareSize + boardLeft + piecePadding + pieceSize/3, y * squareSize + boardTop + piecePadding, 2 * pieceSize/3, pieceSize};//Body
			SDL_RenderFillRect(renderer, &r);
			r = {x * squareSize + boardLeft + piecePadding, y * squareSize + boardTop + piecePadding, 2 * pieceSize/3, 3 * pieceSize/8};//Head
			SDL_RenderFillRect(renderer, &r);
			r = {x * squareSize + boardLeft + piecePadding + pieceSize - pieceSize/8, y * squareSize + boardTop + piecePadding - pieceSize/8, pieceSize/8, 3 * pieceSize/8};//Ear
			SDL_RenderFillRect(renderer, &r);
			break;
		}
		case 3://Bishop
		{
			r = {x * squareSize + boardLeft + piecePadding, y * squareSize + boardTop + piecePadding, 3 * pieceSize/8, 3 * pieceSize/8};//Top Left
			SDL_RenderFillRect(renderer, &r);
			r = {x * squareSize + boardLeft + piecePadding + 5 * pieceSize/8, y * squareSize + boardTop + piecePadding, 3 * pieceSize/8, 3 * pieceSize/8};//Top Right
			SDL_RenderFillRect(renderer, &r);
			r = {x * squareSize + boardLeft + piecePadding, y * squareSize + boardTop + piecePadding + 5 * pieceSize/8, 3 * pieceSize/8, 3 * pieceSize/8};//Bottom Left
			SDL_RenderFillRect(renderer, &r);
			r = {x * squareSize + boardLeft + piecePadding + 5 * pieceSize/8, y * squareSize + boardTop + piecePadding + 5 * pieceSize/8, 3 * pieceSize/8, 3 * pieceSize/8};//Bottom Right
			SDL_RenderFillRect(renderer, &r);

			r = {x * squareSize + boardLeft + piecePadding, y * squareSize + boardTop + piecePadding, pieceSize/8, 2 * pieceSize/3};//Left
			SDL_RenderFillRect(renderer, &r);
			r = {x * squareSize + boardLeft + piecePadding + 7 * pieceSize/8, y * squareSize + boardTop + piecePadding, pieceSize/8, 2 * pieceSize/3};//Right
			SDL_RenderFillRect(renderer, &r);
			r = {x * squareSize + boardLeft + piecePadding, y * squareSize + boardTop + piecePadding, 2 * pieceSize/3, pieceSize/8};//Top
			SDL_RenderFillRect(renderer, &r);
			r = {x * squareSize + boardLeft + piecePadding, y * squareSize + boardTop + piecePadding + 7 * pieceSize/8, 2 * pieceSize/3, pieceSize/8};//Bottom
			SDL_RenderFillRect(renderer, &r);
			break;
		}
		case 4://Queen
		{
			r = {x * squareSize + boardLeft + piecePadding + pieceSize/8, y * squareSize + boardTop + piecePadding + 4 * (3 * pieceSize/4)/5, 3 * pieceSize/4, 3 * pieceSize/5};//base
			SDL_RenderFillRect(renderer, &r);

			r = {x * squareSize + boardLeft + piecePadding + pieceSize/8, y * squareSize + boardTop + piecePadding + pieceSize/5, (3 * pieceSize/4)/5, 2 * pieceSize/5 + 1};//Left
			SDL_RenderFillRect(renderer, &r);
			r = {x * squareSize + boardLeft + piecePadding + pieceSize/2/5, y * squareSize + boardTop + piecePadding + pieceSize/5, pieceSize/5, pieceSize/5};//Left Ball
			SDL_RenderFillRect(renderer, &r);

			r = {x * squareSize + boardLeft + piecePadding + pieceSize/8 + 3 * pieceSize/2/5, y * squareSize + boardTop + piecePadding, (3 * pieceSize/4)/5, 3 * pieceSize/5 + 1};//Middle
			SDL_RenderFillRect(renderer, &r);
			r = {x * squareSize + boardLeft + piecePadding + 3 * pieceSize/2/5 + pieceSize/2/5, y * squareSize + boardTop + piecePadding, pieceSize/5, pieceSize/5};//Middle Ball
			SDL_RenderFillRect(renderer, &r);

			r = {x * squareSize + boardLeft + piecePadding + pieceSize/8 + 3 * pieceSize/4 - (3 * pieceSize/4)/5, y * squareSize + boardTop + piecePadding + pieceSize/5, (3 * pieceSize/4)/5, 3 * pieceSize/5 + 1};//Right
			SDL_RenderFillRect(renderer, &r);
			r = {x * squareSize + boardLeft + piecePadding + pieceSize/8 + 3 * pieceSize/4 - (3 * pieceSize/4)/5 - (pieceSize/5 - (3 * pieceSize/4)/5)/2, y * squareSize + boardTop + piecePadding + pieceSize / 5, pieceSize / 5, pieceSize / 5};//Right Ball
			SDL_RenderFillRect(renderer, &r);
			break;
		}
		case 5://King
		{
			if(isWhite(p) && blackWin || !isWhite(p) && whiteWin)
			{
				SDL_SetRenderDrawColor(renderer, 255, 0, 0, 255);
				SDL_Rect r = {x * squareSize + boardLeft, y * squareSize + boardTop, squareSize, squareSize};//base
				SDL_RenderFillRect(renderer, &r);

			}

			if(isWhite(boards[0][x][y])) SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
			else SDL_SetRenderDrawColor(renderer, 75, 75, 75, 255);
			SDL_Rect r = {x * squareSize + boardLeft + piecePadding + pieceSize/8, y * squareSize + boardTop + piecePadding + 4 * (3 * pieceSize/4)/5, 3 * pieceSize/4, 3 * pieceSize/5};//base
			SDL_RenderFillRect(renderer, &r);

			for(int i = 0; i < 2; i++)//Top Blocks
			{
				r = {x * squareSize + boardLeft + piecePadding + pieceSize/8 + i * 3 * pieceSize/2/5, y * squareSize + boardTop + piecePadding, (3 * pieceSize/4)/5, 3 * pieceSize/5 + 1};
				SDL_RenderFillRect(renderer, &r);
			}
			r = {x * squareSize + boardLeft + piecePadding + pieceSize/8 + 3 * pieceSize/4 - (3 * pieceSize/4)/5, y * squareSize + boardTop + piecePadding, (3 * pieceSize/4)/5, 3 * pieceSize/5 + 1};//Last Block
			SDL_RenderFillRect(renderer, &r);
			break;
		}
		default:
		{
			cout << "invalid piece drawn\t" << x << "\t" << y << "\t" << (p&0b111) << "\n";
		}
	}
}

bool danger(int checkX, int checkY, int b, bool white, int ignoreX, int ignoreY, int blockX, int blockY)//Returns True if (checkX, checkY) is threatened by !<white>, Assuming (ignoreX, ignoreY) is empty and (blackX, blackY) has a piece in it
{
	for(int x = checkX - 1; x >= 0; x--)//Left
	{
		if(x == blockX && checkY == blockY) break;//Blocked
		if(x == ignoreX && checkY == ignoreY) continue;//Empty
		if(isPiece(boards[b][x][checkY]))
		{
			if(isWhite(boards[b][x][checkY]) == white) break;//Can't be Threatened by Your Own Pieces
			if(pieceID(boards[b][x][checkY]) == 1 || pieceID(boards[b][x][checkY]) == 4) return true;
			break;
		}
	}
	for(int x = checkX + 1; x < 8; x++)//Right
	{
		if(x == blockX && checkY == blockY) break;//Blocked
		if(x == ignoreX && checkY == ignoreY) continue;//Empty
		if(isPiece(boards[b][x][checkY]))
		{
			if(isWhite(boards[b][x][checkY]) == white) break;//Can't be Threatened by Your Own Pieces
			if(pieceID(boards[b][x][checkY]) == 1 || pieceID(boards[b][x][checkY]) == 4) return true;
			break;
		}
	}
	for(int y = checkY - 1; y >= 0; y--)//Up
	{
		if(checkX == blockX && y == blockY) break;//Blocked
		if(checkX == ignoreX && y == ignoreY) continue;//Empty
		if(isPiece(boards[b][checkX][y]))
		{
			if(isWhite(boards[b][checkX][y]) == white) break;//Can't be Threatened by Your Own Pieces
			if(pieceID(boards[b][checkX][y]) == 1 || pieceID(boards[b][checkX][y]) == 4) return true;
			break;
		}
	}
	for(int y = checkY + 1; y < 8; y++)//Down
	{
		if(checkX == blockX && y == blockY) break;//Blocked
		if(checkX == ignoreX && y == ignoreY) continue;//Empty
		if(isPiece(boards[b][checkX][y]))
		{
			if(isWhite(boards[b][checkX][y]) == white) break;//Can't be Threatened by Your Own Pieces
			if(pieceID(boards[b][checkX][y]) == 1 || pieceID(boards[b][checkX][y]) == 4) return true;
			break;
		}
	}

	for(int i = 1; i < 8; i++)//DownRight
	{
		if(checkX + i >= 8) break;
		if(checkY + i >= 8) break;
		if(checkX + i == blockX && checkY + i == blockY) break;//Blocked
		if(checkX + i == ignoreX && checkY + i == ignoreY) continue;//Empty
		if(isPiece(boards[b][checkX + i][checkY + i]))
		{
			if(isWhite(boards[b][checkX + i][checkY + i]) == white) break;//Can't be Threatened by Your Own Pieces
			if(pieceID(boards[b][checkX + i][checkY + i]) == 3 || pieceID(boards[b][checkX + i][checkY + i]) == 4 || (pieceID(boards[b][checkX + i][checkY + i]) == 0 && !white && i == 1)) return true;
			break;
		}
	}
	for(int i = 1; i < 8; i++)//DownLeft
	{
		if(checkX - i < 0) break;
		if(checkY + i >= 8) break;
		if(checkX - i == blockX && checkY + i == blockY) break;//Blocked
		if(checkX - i == ignoreX && checkY + i == ignoreY) continue;//Empty
		if(isPiece(boards[b][checkX - i][checkY + i]))
		{
			if(isWhite(boards[b][checkX - i][checkY + i]) == white) break;//Can't be Threatened by Your Own Pieces
			if(pieceID(boards[b][checkX - i][checkY + i]) == 3 || pieceID(boards[b][checkX - i][checkY + i]) == 4 || (pieceID(boards[b][checkX - i][checkY + i]) == 0 && !white && i == 1)) return true;
			break;
		}
	}
	for(int i = 1; i < 8; i++)//UpLeft
	{
		if(checkX - i < 0) break;
		if(checkY - i < 0) break;
		if(checkX - i == blockX && checkY - i == blockY) break;//Blocked
		if(checkX - i == ignoreX && checkY - i == ignoreY) continue;//Empty
		if(isPiece(boards[b][checkX - i][checkY - i]))
		{
			if(isWhite(boards[b][checkX - i][checkY - i]) == white) break;//Can't be Threatened by Your Own Pieces
			if(pieceID(boards[b][checkX - i][checkY - i]) == 3 || pieceID(boards[b][checkX - i][checkY - i]) == 4 || (pieceID(boards[b][checkX - i][checkY - i]) == 0 && white && i == 1)) return true;
			break;
		}
	}
	for(int i = 1; i < 8; i++)//UpRight
	{
		if(checkX + i >= 8) break;
		if(checkY - i < 0) break;
		if(checkX + i == blockX && checkY - i == blockY) break;//Blocked
		if(checkX + i == ignoreX && checkY - i == ignoreY) continue;//Empty
		if(isPiece(boards[b][checkX + i][checkY - i]))
		{
			if(isWhite(boards[b][checkX + i][checkY - i]) == white) break;//Can't be Threatened by Your Own Pieces
			if(pieceID(boards[b][checkX + i][checkY - i]) == 3 || pieceID(boards[b][checkX + i][checkY - i]) == 4 || (pieceID(boards[b][checkX + i][checkY - i]) == 0 && white && i == 1)) return true;
			break;
		}
	}
	//Knights
	if(checkX < 6 && checkY < 7 && isPiece(boards[b][checkX + 2][checkY + 1]) && isWhite(boards[b][checkX + 2][checkY + 1]) != white && pieceID(boards[b][checkX + 2][checkY + 1]) == 2 && (checkX + 2 != ignoreX || checkY + 1 != ignoreY) && (checkX + 2 != blockX || checkY + 1 != blockY)) return true;//BRight
	if(checkX < 7 && checkY < 6 && isPiece(boards[b][checkX + 1][checkY + 2]) && isWhite(boards[b][checkX + 1][checkY + 2]) != white && pieceID(boards[b][checkX + 1][checkY + 2]) == 2 && (checkX + 1 != ignoreX || checkY + 2 != ignoreY) && (checkX + 1 != blockX || checkY + 2 != blockY)) return true;//RBot
	if(checkX > 0 && checkY < 6 && isPiece(boards[b][checkX - 1][checkY + 2]) && isWhite(boards[b][checkX - 1][checkY + 2]) != white && pieceID(boards[b][checkX - 1][checkY + 2]) == 2 && (checkX - 1 != ignoreX || checkY + 2 != ignoreY) && (checkX - 1 != blockX || checkY + 2 != blockY)) return true;//LBot
	if(checkX > 1 && checkY < 7 && isPiece(boards[b][checkX - 2][checkY + 1]) && isWhite(boards[b][checkX - 2][checkY + 1]) != white && pieceID(boards[b][checkX - 2][checkY + 1]) == 2 && (checkX - 2 != ignoreX || checkY + 1 != ignoreY) && (checkX - 2 != blockX || checkY + 1 != blockY)) return true;//BLeft
	if(checkX > 1 && checkY > 0 && isPiece(boards[b][checkX - 2][checkY - 1]) && isWhite(boards[b][checkX - 2][checkY - 1]) != white && pieceID(boards[b][checkX - 2][checkY - 1]) == 2 && (checkX - 2 != ignoreX || checkY - 1 != ignoreY) && (checkX - 2 != blockX || checkY - 1 != blockY)) return true;//TLeft
	if(checkX > 0 && checkY > 1 && isPiece(boards[b][checkX - 1][checkY - 2]) && isWhite(boards[b][checkX - 1][checkY - 2]) != white && pieceID(boards[b][checkX - 1][checkY - 2]) == 2 && (checkX - 1 != ignoreX || checkY - 2 != ignoreY) && (checkX - 1 != blockX || checkY - 2 != blockY)) return true;//LTop
	if(checkX < 7 && checkY > 1 && isPiece(boards[b][checkX + 1][checkY - 2]) && isWhite(boards[b][checkX + 1][checkY - 2]) != white && pieceID(boards[b][checkX + 1][checkY - 2]) == 2 && (checkX + 1 != ignoreX || checkY - 2 != ignoreY) && (checkX + 1 != blockX || checkY - 2 != blockY)) return true;//RTop
	if(checkX < 6 && checkY > 0 && isPiece(boards[b][checkX + 2][checkY - 1]) && isWhite(boards[b][checkX + 2][checkY - 1]) != white && pieceID(boards[b][checkX + 2][checkY - 1]) == 2 && (checkX + 2 != ignoreX || checkY - 1 != ignoreY) && (checkX + 2 != blockX || checkY - 1 != blockY)) return true;//TRight

	//Kings
	for(int x = -1; x < 2; x++) for(int y = -1; y < 2; y++) if(checkX + x < 8 && checkX + x >= 0 && checkY + y < 8 && checkY + y >= 0 && isPiece(boards[b][checkX + x][checkY + y]) && isWhite(boards[b][checkX + x][checkY + y]) != white && pieceID(boards[b][checkX + x][checkY + y]) == 5  && (checkX + x != ignoreX || checkY + y != ignoreY)) return true;
	return false;
}

void resetBoard()//Sets Board 0 Up for a Game and Resets Variables to Game Start
{
	for(int x = 0; x < 9; x++) for(int y = 0; y < 8; y++) boards[0][x][y] = 0;//Empty Board
	//Pawns
	for(int i = 0; i < 8; i++)
	{
		boards[0][i][1] = 0b10000000;
	}
	for(int i = 0; i < 8; i++)
	{
		boards[0][i][6] = 0b10001000;
	}

	//Rooks
	boards[0][0][0] = 0b10000001;
	boards[0][7][0] = 0b10000001;
	boards[0][0][7] = 0b10001001;
	boards[0][7][7] = 0b10001001;

	//Knights
	boards[0][1][0] = 0b10000010;
	boards[0][6][0] = 0b10000010;
	boards[0][1][7] = 0b10001010;
	boards[0][6][7] = 0b10001010;

	//Bishops
	boards[0][2][0] = 0b10000011;
	boards[0][5][0] = 0b10000011;
	boards[0][2][7] = 0b10001011;
	boards[0][5][7] = 0b10001011;

	//Queens
	boards[0][3][0] = 0b10000100;
	boards[0][3][7] = 0b10001100;

	//Kings
	boards[0][4][0] = 0b10000101;
	boards[0][4][7] = 0b10001101;

	boards[0][8][0] = 0b100;
	boards[0][8][1] = 0b111;
	boards[0][8][2] = 0b100;
	boards[0][8][3] = 0;
	
	whiteWin = false;
	blackWin = false;
	draw = false;
	white = true;
	lastMove = {-1, -1, -1, -1};
	whiteRand = 0;
	blackRand = 0;
	turnCount = 0;

	randMoves = rand()%(maxRand - minRand) + minRand;//Random Number of Starting Random Moves
}

void printBrains()//Prints the Current Weights in Both Bots Brains
{
	if(!whiteBot || !blackBot) return;
	cout << "White's brain:\n";
	cout << "Pawn\t" << whiteBrain.pieces[0] << "\n";
	cout << "Rook\t" << whiteBrain.pieces[1] << "\n";
	cout << "knight\t" << whiteBrain.pieces[2] << "\n";
	cout << "Bishop\t" << whiteBrain.pieces[3] << "\n";
	cout << "Queen\t" << whiteBrain.pieces[4] << "\n";

	cout << "Forward\t" << whiteBrain.forward << "\n";
	cout << "King\t" << whiteBrain.kingMoved << "\n";
	cout << "Check\t" << whiteBrain.check << "\n";
	cout << "Center\t" << whiteBrain.center << "\n\n";


	cout << "Black's brain:\n";
	cout << "Pawn\t" << blackBrain.pieces[0] << "\n";
	cout << "Rook\t" << blackBrain.pieces[1] << "\n";
	cout << "knight\t" << blackBrain.pieces[2] << "\n";
	cout << "Bishop\t" << blackBrain.pieces[3] << "\n";
	cout << "Queen\t" << blackBrain.pieces[4] << "\n";

	cout << "Forward\t" << blackBrain.forward << "\n";
	cout << "King\t" << blackBrain.kingMoved << "\n";
	cout << "Check\t" << blackBrain.check << "\n";
	cout << "Center\t" << blackBrain.center << "\n";
}

void mutateBlack()//Randomly Mutates Black's Brain
{
	int changes = 0;//Number of Mutations
	while(changes < minChanges)
	{
		if(rand() * 1.0/RAND_MAX < muteChance)
		{
			blackBrain.pieces[0] += rand()%(addWeight * 2) - (addWeight - 1);
			blackBrain.pieces[0] *= (rand() * 1.0/RAND_MAX)/(multWeight/2) - 1.0/multWeight + 1;
			changes++;
		}
		if(rand() * 1.0/RAND_MAX < muteChance)
		{
			blackBrain.pieces[1] += rand()%(addWeight * 2) - (addWeight - 1);
			blackBrain.pieces[1] *= (rand() * 1.0/RAND_MAX)/(multWeight/2) - 1.0/multWeight + 1;
			changes++;
		}
		if(rand() * 1.0/RAND_MAX < muteChance)
		{
			blackBrain.pieces[2] += rand()%(addWeight * 2) - (addWeight - 1);
			blackBrain.pieces[2] *= (rand() * 1.0/RAND_MAX)/(multWeight/2) - 1.0/multWeight + 1;
			changes++;
		}
		if(rand() * 1.0/RAND_MAX < muteChance)
		{
			blackBrain.pieces[3] += rand()%(addWeight * 2) - (addWeight - 1);
			blackBrain.pieces[3] *= (rand() * 1.0/RAND_MAX)/(multWeight/2) - 1.0/multWeight + 1;
			changes++;
		}
		if(rand() * 1.0/RAND_MAX < muteChance)
		{
			blackBrain.pieces[4] += rand()%(addWeight * 2) - (addWeight - 1);
			blackBrain.pieces[4] *= (rand() * 1.0/RAND_MAX)/(multWeight/2) - 1.0/multWeight + 1;
			changes++;
		}
		if(rand() * 1.0/RAND_MAX < muteChance)
		{
			blackBrain.forward += rand()%(addWeight * 2) - (addWeight - 1);
			blackBrain.forward *= (rand() * 1.0/RAND_MAX)/(multWeight/2) - 1.0/multWeight + 1;
			changes++;
		}
		if(rand() * 1.0/RAND_MAX < muteChance)
		{
			blackBrain.kingMoved += rand()%(addWeight * 2) - (addWeight - 1);
			blackBrain.kingMoved *= (rand() * 1.0/RAND_MAX)/(multWeight/2) - 1.0/multWeight + 1;
			changes++;
		}
		if(rand() * 1.0/RAND_MAX < muteChance)
		{
			blackBrain.check += rand()%(addWeight * 2) - (addWeight - 1);
			blackBrain.check *= (rand() * 1.0/RAND_MAX)/(multWeight/2) - 1.0/multWeight + 1;
			changes++;
		}
		if(rand() * 1.0/RAND_MAX < muteChance)
		{
			blackBrain.center += rand()%(addWeight * 2) - (addWeight - 1);
			blackBrain.center *= (rand() * 1.0/RAND_MAX)/(multWeight/2) - 1.0/multWeight + 1;
			changes++;
		}
	}
	printBrains();
}

void copyBoard(int b, int cb)//Copies a Board to Another Space in the List
{
	for(int x = 0; x < 9; x++) for(int y = 0; y < 8; y++) 
		boards[cb][x][y] = boards[b][x][y];
}

void init()
{
	srand(time(NULL));//Initialize rand()
	resetBoard();
	copyBoard(0, 1);//Copy Board for Swapped Rematch
	randMoves = 0;//No Random Moves on the First Game
	mutateBlack();

	screen = SDL_CreateWindow("Chess", 0, 0, 0, 0, 0);
	SDL_DisplayMode dm;
	if (SDL_GetDesktopDisplayMode(0, &dm))
	{
		std::cout << "Error Getting Display Mode";
		std::cout << SDL_GetError();
	}
	screenWidth = dm.w;//Set Screen Size
	screenHeight = dm.h;
	squareSize = (screenHeight - 40) / 8;//Calculate Board Size
	boardLeft = screenWidth / 2 - squareSize * 4;
	boardTop = (screenHeight - squareSize * 8)/2;
	SDL_SetWindowSize(screen, screenWidth, screenHeight);

	renderer = SDL_CreateRenderer(screen, -1, SDL_RENDERER_SOFTWARE);

	if (!screen)
	{
		std::cout << "Error making screen";
	}
	if (!renderer)
	{
		std::cout << "Error making renderer";
		std::cout << SDL_GetError();
	}
}

vector<struct move> allMoves(int b, bool white)//Returns a Vector With Every Legal Move
{
	vector<struct move> moves;
	for(int x = 0; x < 8; x++) for(int y = 0; y < 8; y++)
	{
		if(!isPiece(boards[b][x][y])) continue;//No Piece to Move
		if(isWhite(boards[b][x][y]) != white) continue;//Not this Piece's Turn
		switch(pieceID(boards[b][x][y]))
		{
			case 0://Pawns
			{
				//if(y != 0 && y != 7)
				{
					if(white)
					{
						if(validMove(b, x, y, x, y - 1)) moves.push_back({x, y, x, y - 1});
						if(x >= 1 && isPiece(boards[b][x - 1][y - 1]) && !isWhite(boards[b][x - 1][y - 1]) && validMove(b, x, y, x - 1, y - 1)) moves.push_back({x, y, x - 1, y - 1 });
						if(x < 7 && isPiece(boards[b][x + 1][y - 1]) && !isWhite(boards[b][x + 1][y - 1]) && validMove(b, x, y, x + 1, y - 1)) moves.push_back({x, y, x + 1, y - 1 });
						if(!isMoved(boards[b][x][y]) && validMove(b, x, y, x, y - 2)) moves.push_back({x, y, x, y - 2 });
					}
					else
					{
						if(validMove(b, x, y, x, y + 1)) moves.push_back({x, y, x, y + 1});
						if(x >= 1 && isPiece(boards[b][x - 1][y + 1]) && isWhite(boards[b][x - 1][y + 1]) && validMove(b, x, y, x - 1, y + 1)) moves.push_back({x, y, x - 1, y + 1});
						if(x < 7 && isPiece(boards[b][x + 1][y + 1]) && isWhite(boards[b][x + 1][y + 1]) && validMove(b, x, y, x + 1, y + 1)) moves.push_back({x, y, x + 1, y + 1});
						if(!isMoved(boards[b][x][y]) && validMove(b, x, y, x, y + 2)) moves.push_back({x, y, x, y + 2});
					}
				}
				break;
			}
			case 1://Rooks
			{
				for(int i = 1; y - i >= 0; i++)//Up
				{
					if(validMove(b, x, y, x, y - i)) moves.push_back({x, y, x, y - i});
					else i = 8;
				}
				for(int i = 1; y + i < 8; i++)//Down
				{
					if(validMove(b, x, y, x, y + i)) moves.push_back({x, y, x, y + i});
					else i = 8;
				}
				for(int i = 1; x - i >= 0; i++)//Left
				{
					if(validMove(b, x, y, x - i, y)) moves.push_back({x, y, x - i, y});
					else i = 8;
				}
				for(int i = 1; x + i < 8; i++)//Left
				{
					if(validMove(b, x, y, x + i, y)) moves.push_back({x, y, x + i, y});
					else i = 8;
				}
				break;
			}
			case 2://Knights
			{
				if(x < 6 && y >= 1 && validMove(b, x, y, x + 2, y - 1)) moves.push_back({x, y, x + 2, y - 1});
				if(x < 6 && y < 7 && validMove(b, x, y, x + 2, y + 1)) moves.push_back({x, y, x + 2, y + 1});
				if(x < 7 && y < 6 && validMove(b, x, y, x + 1, y + 2)) moves.push_back({x, y, x + 1, y + 2});
				if(x >= 1 && y < 6 && validMove(b, x, y, x - 1, y + 2)) moves.push_back({x, y, x - 1, y + 2});
				if(x >= 2 && y < 7 && validMove(b, x, y, x - 2, y + 1)) moves.push_back({x, y, x - 2, y + 1});
				if(x >= 2 && y >= 1 && validMove(b, x, y, x - 2, y - 1)) moves.push_back({x, y, x - 2, y - 1});
				if(x >= 1 && y >= 2 && validMove(b, x, y, x - 1, y - 2)) moves.push_back({x, y, x - 1, y - 2});
				if(x < 7 && y >= 2 && validMove(b, x, y, x + 1, y - 2)) moves.push_back({x, y, x + 1, y - 2});
			}
			case 3://Bishops
			{
				for(int i = 1; y - i >= 0 && x + i < 8; i++)//UpRight
				{
					if(validMove(b, x, y, x + i, y - i)) moves.push_back({x, y, x + i, y - i});
					else i = 8;
				}
				for(int i = 1; y + i < 8 && x + i < 8; i++)//DownRight
				{
					if(validMove(b, x, y, x + i, y + i)) moves.push_back({x, y, x + i, y + i});
					else i = 8;
				}
				for(int i = 1; y + i < 8 && x - i >= 0; i++)//DownLeft
				{
					if(validMove(b, x, y, x - i, y + i)) moves.push_back({x, y, x - i, y + i});
					else i = 8;
				}
				for(int i = 1; y - i >= 0 && x - i >= 0; i++)//UpLeft
				{
					if(validMove(b, x, y, x - i, y - i)) moves.push_back({x, y, x - i, y - i});
					else i = 8;
				}
				break;
			}
			case 4://Queens
			{
				for(int i = 1; y - i >= 0; i++)//Up
				{
					if(validMove(b, x, y, x, y - i)) moves.push_back({x, y, x, y - i});
					else i = 8;
				}
				for(int i = 1; y + i < 8; i++)//Down
				{
					if(validMove(b, x, y, x, y + i)) moves.push_back({x, y, x, y + i});
					else i = 8;
				}
				for(int i = 1; x - i >= 0; i++)//Left
				{
					if(validMove(b, x, y, x - i, y)) moves.push_back({x, y, x - i, y});
					else i = 8;
				}
				for(int i = 1; x + i < 8; i++)//Left
				{
					if(validMove(b, x, y, x + i, y)) moves.push_back({ x, y, x + i, y });
					else i = 8;
				}

				for(int i = 1; y - i >= 0 && x + i < 8; i++)//UpRight
				{
					if(validMove(b, x, y, x + i, y - i)) moves.push_back({x, y, x + i, y - i});
					else i = 8;
				}
				for(int i = 1; y + i < 8 && x + i < 8; i++)//DownRight
				{
					if(validMove(b, x, y, x + i, y + i)) moves.push_back({x, y, x + i, y + i});
					else i = 8;
				}
				for(int i = 1; y + i < 8 && x - i >= 0; i++)//DownLeft
				{
					if(validMove(b, x, y, x - i, y + i)) moves.push_back({x, y, x - i, y + i});
					else i = 8;
				}
				for(int i = 1; y - i >= 0 && x - i >= 0; i++)//UpLeft
				{
					if(validMove(b, x, y, x - i, y - i)) moves.push_back({x, y, x - i, y - i});
					else i = 8;
				}
				break;
			}
			case 5://Kings
			{
				if(x >= 1 && y >= 1 && validMove(b, x, y, x - 1, y - 1)) moves.push_back({x, y, x - 1, y - 1});//UpLeft
				if(y >= 1 && validMove(b, x, y, x, y - 1)) moves.push_back({x, y, x, y - 1});//Up
				if(x < 7 && y >= 1 && validMove(b, x, y, x + 1, y - 1)) moves.push_back({x, y, x + 1, y - 1});//UpRight
				if(x < 7 && validMove(b, x, y, x + 1, y)) moves.push_back({x, y, x + 1, y});//Right
				if(x < 7 && y < 7 && validMove(b, x, y, x + 1, y + 1)) moves.push_back({x, y, x + 1, y + 1});//DownRight
				if(y < 7 && validMove(b, x, y, x, y + 1)) moves.push_back({x, y, x, y + 1});//Down
				if(x >= 1 && y < 7 && validMove(b, x, y, x - 1, y + 1)) moves.push_back({x, y, x - 1, y + 1});//DownLeft
				if(x >= 1 && validMove(b, x, y, x - 1, y)) moves.push_back({x, y, x - 1, y});//Left
				break;
			}
			default:
			{
				for(int destX = 0; destX < 8; destX++) for(int destY = 0; destY < 8; destY++) if(isPiece(boards[b][x][y]) && isWhite(boards[b][x][y]) == white && validMove(b, x, y, destX, destY)) moves.push_back({x, y, destX, destY});
				cout << x << "\t" << y << "\t" << pieceID(boards[b][x][y]) * 1 << "\t" << "Invalid Piece Move List Generated\n";
				SDL_Delay(1000);
			}
		}
		
	}
	return moves;
}

bool checkLoss(int b, bool white)//Returns True if <white> has Lost
{
	if(draw) return false;//Can't Lose if the Game is Already Over
	if(!check(0, white)) return false;//Must be in Check to Lose
	vector<struct move> moves = allMoves(b, white);
	if(moves.size() != 0) return false;//No Moves Left
	return true;
}

int scoreBoard(int b)//Returns Score for <b>, Not Used by Bots Anymore
{
	brain brain = white?whiteBrain:blackBrain;//Use the Brain Who's Turn it is
	int sum = 0;
	for(int x = 0; x < 8; x++) for(int y = 0; y < 8; y++) 
	{
		if(!isPiece(boards[b][x][y])) continue;
		sum += isWhite(boards[b][x][y])?brain.pieces[pieceID(boards[b][x][y])]:-brain.pieces[pieceID(boards[b][x][y])];//Piece Values
		sum += (isWhite(boards[b][x][y])?7 - y:-y) * brain.forward;//Move Forward
		if(pieceID(boards[b][x][y]) == 5) sum += isWhite(boards[b][x][y]) ? (isMoved(boards[b][x][y]) ? 0 : brain.kingMoved) : (isMoved(boards[b][x][y]) ? 0 : -brain.kingMoved);//Don't Move the King
	}
	if(danger(3, 3, b, true)) sum -= brain.center;//Center Control
	if(danger(3, 4, b, true)) sum -= brain.center;
	if(danger(4, 4, b, true)) sum -= brain.center;
	if(danger(4, 3, b, true)) sum -= brain.center;
	if(danger(3, 3, b, false)) sum += brain.center;
	if(danger(3, 4, b, false)) sum += brain.center;
	if(danger(4, 4, b, false)) sum += brain.center;
	if(danger(4, 3, b, false)) sum += brain.center;
	//sum -= allMoves(b, !white).size();
	//sum += allMoves(b, white).size();
	if(check(b, false)) sum += brain.check;//Put the Oponnent in Check
	if(check(b, true)) sum -= brain.check;

	return sum;
}

int concurrentScore(int b)//Returns the Score Including Only Parts that Change Continuously, to be Used with scoreMove()
{
	brain brain = white?whiteBrain:blackBrain;//Use the Brain Who's Turn it is
	int sum = 0;
	for(int x = 0; x < 8; x++) for(int y = 0; y < 8; y++) 
	{
		if(!isPiece(boards[b][x][y])) continue;
		sum += isWhite(boards[b][x][y])?brain.pieces[pieceID(boards[b][x][y])]:-brain.pieces[pieceID(boards[b][x][y])];//Piece Values
		sum += (isWhite(boards[b][x][y])?7 - y:-y) * brain.forward;//Move Forward
		if(pieceID(boards[b][x][y]) == 5) sum += isWhite(boards[b][x][y]) ? (isMoved(boards[b][x][y]) ? 0 : brain.kingMoved) : (isMoved(boards[b][x][y]) ? 0 : -brain.kingMoved);//Don't Move the King
	}

	return sum;
}

int nonConcScore(int b)
{
	brain brain = white?whiteBrain:blackBrain;//Use the Brain Who's Turn it is
	int sum = 0;

	//if(checkLoss(b, white)) return -99999999;

	if(danger(3, 3, b, true)) sum -= brain.center;//Center Control
	if(danger(3, 4, b, true)) sum -= brain.center;
	if(danger(4, 4, b, true)) sum -= brain.center;
	if(danger(4, 3, b, true)) sum -= brain.center;
	if(danger(3, 3, b, false)) sum += brain.center;
	if(danger(3, 4, b, false)) sum += brain.center;
	if(danger(4, 4, b, false)) sum += brain.center;
	if(danger(4, 3, b, false)) sum += brain.center;

	//sum -= allMoves(b, !white).size();
	//sum += allMoves(b, white).size();

	if(check(b, false)) sum += brain.check;//Put the Oponnent in Check
	if(check(b, true)) sum -= brain.check;
	
	return sum;
}

int scoreMove(int b, struct move m)//Return Concurrent Score Change, to be Used with concurrentScore()
{
	brain brain = white?whiteBrain:blackBrain;//Use the Brain Who's Turn it is
	int sum = 0;
	if(isPiece(boards[b][m.endX][m.endY])) sum += isWhite(boards[b][m.endX][m.endY]) ? -brain.pieces[pieceID(boards[b][m.endX][m.endY])] : brain.pieces[pieceID(boards[b][m.endX][m.endY])];//Piece Values
	sum += (m.startY - m.endY) * brain.forward;//Move Forward
	if(pieceID(boards[b][m.startX][m.startY]) == 5 && !isMoved(boards[b][m.startX][m.startY])) sum += isWhite(boards[b][m.startX][m.startY]) ? -brain.kingMoved : brain.kingMoved;//Don't Move the King

	return sum;
}

void paint()//Draws the Screen
{
	SDL_RenderClear(renderer);//Clear the Last Frame From the Buffer

	//Draw Background
	if(white) SDL_SetRenderDrawColor(renderer, 110, 110, 110, 255);
	else SDL_SetRenderDrawColor(renderer, 90, 90, 90, 255);
	if(check()) SDL_SetRenderDrawColor(renderer, 255, 0, 0, 255);
	if(whiteWin || blackWin) SDL_SetRenderDrawColor(renderer, 0, 200, 0, 255);
	if(draw) SDL_SetRenderDrawColor(renderer, 150, 100, 0, 255);
	SDL_RenderFillRect(renderer, NULL);

	//Black Squares
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	SDL_Rect r{boardLeft, boardTop, squareSize * 8, squareSize * 8};
	SDL_RenderFillRect(renderer, &r);

	//White Squares
	SDL_SetRenderDrawColor(renderer, 150, 150, 150, 255);
	for(int x = 0; x < 8; x++) for(int y = 0; y < 8; y++)
	{
		if((x + y)%2 == 1) continue;
		r = { x * squareSize + boardLeft, y * squareSize + boardTop, squareSize, squareSize };
		SDL_RenderFillRect(renderer, &r);
	}	

	//Highlight Dangerous Squares
	for(int destX = 0; destX < 8; destX++) for(int destY = 0; destY < 8; destY++) if(danger(destX, destY, 0, white))
	{
		if((destX + destY)%2 == 1) SDL_SetRenderDrawColor(renderer, 75, 0, 0, 255);
		else SDL_SetRenderDrawColor(renderer, 160, 100, 100, 255);
		SDL_Rect r{destX * squareSize + boardLeft, destY * squareSize + boardTop, squareSize, squareSize};
		SDL_RenderFillRect(renderer, &r);
	}

	//Highlight Moves for Selected Piece
	int moveThick = (squareSize - pieceSize)/2;
	if(selectedX != -1 && selectedY != -1)
	{
		for(int destX = 0; destX < 8; destX++) for(int destY = 0; destY < 8; destY++) if(validMove(0, selectedX, selectedY, destX, destY))
		{
			for(int i = 3; i < moveThick; i++)
			{
				SDL_SetRenderDrawColor(renderer, 0, 150, 0, 255);
				SDL_Rect r{destX * squareSize + boardLeft + i, destY * squareSize + boardTop + i, squareSize - i * 2, squareSize - i * 2};
				SDL_RenderDrawRect(renderer, &r);
			}
		}
	}

	//Highlight Moused Square
	int selThick = 3;
	if(mouseX > boardLeft && mouseY > boardTop && mouseX < boardLeft + squareSize * 8 && mouseY < boardTop + squareSize * 8)
	{
		SDL_SetRenderDrawColor(renderer, 255, 200, 0, 255);
		for(int i = 0; i < selThick; i++)
		{
			SDL_Rect r{(mouseX - boardLeft)/squareSize * squareSize + boardLeft + i, (mouseY - boardTop)/squareSize * squareSize + boardTop + i, squareSize - i * 2, squareSize - i * 2};
			SDL_RenderDrawRect(renderer, &r);
		}
	}

	//Draw White Bot Toggle
	SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
	r = {0, screenHeight - squareSize, squareSize, squareSize};
	if(whiteBot) SDL_RenderFillRect(renderer, &r);
	else SDL_RenderDrawRect(renderer, &r);

	//Draw Black Bot Toggle
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	r = {0, 0, squareSize, squareSize};
	if(blackBot) SDL_RenderFillRect(renderer, &r);
	else SDL_RenderDrawRect(renderer, &r);

	//Draw Reset Button
	SDL_SetRenderDrawColor(renderer, 150, 125, 125, 255);
	r = {screenWidth - squareSize, 0, squareSize, screenHeight};
	SDL_RenderFillRect(renderer, &r);

	//Draw boards[1]
	int miniSize =  squareSize/8;
	for(int x = 0; x < 8; x++) for(int y = 0; y < 8; y++)
	{
		if(isPiece(boards[1][x][y]))
		{
			if(isWhite(boards[1][x][y])) SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
			else SDL_SetRenderDrawColor(renderer, 75, 75, 75, 255);
		}
		else
		{
			if((x + y)%2 == 0) SDL_SetRenderDrawColor(renderer, 150, 150, 150, 255);
			else SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
		}
		r = {screenWidth - squareSize - miniSize * 8 + x * miniSize, screenHeight - miniSize * 8 + y * miniSize, miniSize, miniSize};
		SDL_RenderFillRect(renderer, &r);
	}


	//Highlight Selected Square
	selThick--;
	if(selectedX != -1 && selectedY != -1)
	{
		SDL_SetRenderDrawColor(renderer, 255, 200, 0, 255);
		SDL_Rect r{selectedX * squareSize + boardLeft + selThick, selectedY * squareSize + boardTop + selThick, squareSize - 2 * selThick, squareSize - 2 * selThick};
		SDL_RenderFillRect(renderer, &r);
	}

	//Highlight Last Move
	if(lastMove.startX != -1)
	{
		for(int i = 0; i < 10; i++)
		{
			//Start
			SDL_SetRenderDrawColor(renderer, 50, 50, 150, 255);
			SDL_Rect r{lastMove.startX * squareSize + boardLeft + selThick + i, lastMove.startY * squareSize + boardTop + selThick + i, squareSize - 2 * selThick - 2 * i, squareSize - 2 * selThick - 2 * i};
			SDL_RenderDrawRect(renderer, &r);
			//End
			SDL_SetRenderDrawColor(renderer, 100, 100, 175, 255);
			r = {lastMove.endX * squareSize + boardLeft + selThick + i, lastMove.endY * squareSize + boardTop + selThick + i, squareSize - 2 * selThick - 2 * i, squareSize - 2 * selThick - 2 * i};
			SDL_RenderDrawRect(renderer, &r);
		}
	}

	//Draw Pieces
	for(int x = 0; x < 8; x++) for(int y = 0; y < 8; y++)
	{
		if(!isPiece(boards[0][x][y])) continue;
		paint(boards[0][x][y], x, y);
	}

	//Draw Scores
	bool currentTurn = white;
	white = true;//For Making the Evaluator use White's Weights

	//Full Black Bar
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	r = {boardLeft - 10, boardTop, 10, squareSize * 8};
	SDL_RenderFillRect(renderer, &r);
	SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

	//Draw White Part
	int whiteTall = (int)((squareSize * 8) * (scoreBoard(0) + 20000)/40000.0);
	r = {boardLeft - 10, boardTop + squareSize * 8 - whiteTall, 10, whiteTall};
	SDL_RenderFillRect(renderer, &r);

	white = false;//For Making the Evaluator use Black's Weights

	//Full Black Bar
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	r = {boardLeft + squareSize * 8, boardTop, 10, squareSize * 8};
	SDL_RenderFillRect(renderer, &r);
	SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

	//Draw White Part
	whiteTall = (int)((squareSize * 8) * (scoreBoard(0) + 20000)/40000.0);
	r = {boardLeft + squareSize * 8, boardTop + squareSize * 8 - whiteTall, 10, whiteTall};
	SDL_RenderFillRect(renderer, &r);

	white = currentTurn;//Fix Turn Order

	//Show Cutoff Progress
	//Full Black Bar
	SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
	r = {boardLeft, boardTop - 10, squareSize * 8, 10};
	SDL_RenderFillRect(renderer, &r);
	SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
	//Draw White Part
	whiteTall = (squareSize * 8 * (10 + whiteWins - blackWins))/20;
	r = {boardLeft, boardTop - 10, whiteTall, 10};
	SDL_RenderFillRect(renderer, &r);

	//Draw Games Progress
	SDL_SetRenderDrawColor(renderer, 0, 255, 0, 255);
	whiteTall = (squareSize * 8 * (whiteWins + blackWins + draws))/games;
	r = {boardLeft, boardTop - 20, whiteTall, 10};
	SDL_RenderFillRect(renderer, &r);

	//Draw Distrubution
	if(whiteWins + blackWins + draws > 0)
	{
		//Full Black Bar
		SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
		r = {boardLeft, boardTop + squareSize * 8, squareSize * 8, 10};
		SDL_RenderFillRect(renderer, &r);
		SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);

		//Draw White Part
		whiteTall = (squareSize * 8 * whiteWins)/(whiteWins + blackWins + draws);
		r = {boardLeft, boardTop + squareSize * 8, whiteTall, 10};
		SDL_RenderFillRect(renderer, &r);

		//Draw Draws
		SDL_SetRenderDrawColor(renderer, 255, 200, 0, 255);
		int drawWide = (squareSize * 8 * draws)/(whiteWins + blackWins + draws);
		r = {boardLeft + whiteTall, boardTop + squareSize * 8, drawWide, 10};
		SDL_RenderFillRect(renderer, &r);
	}

	SDL_RenderPresent(renderer);
}

void clearPawns(int b)//Removes the Status of Having Just Moved 2 Squares From All Pawns
{
	for(int x = 0; x < 8; x++) for(int y = 0; y < 8; y++) if(isPiece(boards[b][x][y]) && pieceID(boards[b][x][y]) == 0) boards[0][x][y] &= 0b11011111;//clears "just moved 2 spaces" status
}

bool checkDraw(int b)//Checks if the Game has Ended in a Draw
{
	if(b == 0 && whiteRepeat && blackRepeat)
	{
		cout << "Draw: repeated moves-----------------------------------\n";
		return true;
	}
	if(b == 0 && turnCount > TURN_LIMIT)
	{
		cout << "Draw: turn limit---------------------------------------\n";
		return true;
	}
	for(int x = 0; x < 8; x++) for(int y = 0; y < 8; y++) for(int destX = 0; destX < 8; destX++) for(int destY = 0; destY < 8; destY++) if(isPiece(boards[b][x][y]) && isWhite(boards[b][x][y]) == white && validMove(b, x, y, destX, destY)) return false;

	cout << "Draw: no legal moves---------------------------------------\n";
	return true;
}

void move(int b, int x, int y, int destX, int destY)//Makes the Given Move on the Given Board, Assumes the Move is Legal
{
	clearPawns(b);//Clear Moved 2 Squares Status

	
	if(pieceID(boards[b][x][y]) == 0b101)
	{
		if(isWhite(boards[b][x][y]))//Set King pos
		{
			boards[b][8][0] = destX;
			boards[b][8][1] = destY;
		}
		else
		{
			boards[b][8][2] = destX;
			boards[b][8][3] = destY;
		}
		if(abs(x - destX) == 2)//Castle
		{
			int step = -(x - destX)/2;//Find Direction
			int rookX = -1;
			if(step == 1) rookX = 7;//Find the Rook
			else rookX = 0;
			boards[b][destX - step][destY] = boards[b][rookX][destY] | 0b10000;//Move Rook
			boards[b][rookX][destY] = 0;
		}
	}
	if(pieceID(boards[b][x][y]) == 0 && abs(y - destY) == 2) boards[b][x][y] |= 0b100000;//Double Pawn Moves
	if(pieceID(boards[b][x][y]) == 0 && (destY == 0 || destY == 7)) boards[b][destX][destY] = 0b10010100 | (white?0b1000:0);//Pawn Promotion 
	else boards[b][destX][destY] = boards[b][x][y] | 0b10000;
	boards[b][x][y] = 0;

	//Move on Main Board
	if(b == 0) 
	{
		//Update Last Moves
		lastMove = {x, y, destX, destY};
		if(white)
		{
			if(lastWhite.startX == lastMove.endX && lastWhite.startY == lastMove.endY && lastWhite.endX == lastMove.startX && lastWhite.endY == lastMove.startY) whiteRepeat = true;
			else
			{
				whiteRepeat = false;
				blackRepeat = false;
			}
			lastWhite = lastMove;
		}
		else
		{
			if(lastBlack.startX == lastMove.endX && lastBlack.startY == lastMove.endY && lastBlack.endX == lastMove.startX && lastBlack.endY == lastMove.startY) blackRepeat = true;
			else
			{
				whiteRepeat = false;
				blackRepeat = false;
			}
			lastBlack = lastMove;
		}
		turnCount++;
		white = !white;//Pass Turn
		if(checkLoss(b, white))
		{
			if(white) blackWin = true;
			else whiteWin = true;
		}
		else draw = checkDraw(b);
	}
}

void move(int b, struct move m)//Makes the Given Move on the Given Board, Assumes the Move is Legal
{
	move(b, m.startX, m.startY, m.endX, m.endY);
}
		  
void handleMouse()//Handles Input and Position of the Mouse
{
	bool click = SDL_GetGlobalMouseState(&mouseX, &mouseY) != 0;//Any Button on the Mouse

	//Adjust Mouse Position for if the Window isn't at (0,0)
	SDL_GetWindowPosition(screen, &screenX, &screenY);
	mouseX -= screenX;
	mouseY += screenY;

	//Handle Clicks, Ignoring Held Clicks
	if(click && !clicking)
	{
		if(mouseX < squareSize && mouseY > screenHeight - squareSize) whiteBot = !whiteBot;
		else if(mouseX < squareSize && mouseY < squareSize) blackBot = !blackBot;
		else if(mouseX > screenWidth - squareSize) resetBoard();
		else if(mouseX < boardLeft || mouseX > boardLeft + squareSize * 8 || mouseY < boardTop || mouseY > boardTop + squareSize * 8)//Click Outside of Board
		{
			selectedX = -1;
			selectedY = -1;
		}
		else
		{
			//Move Piece
			int newX = (mouseX - boardLeft)/squareSize;
			int newY = (mouseY - boardTop)/squareSize;
			if(selectedX != -1 && selectedY != -1 && validMove(0, selectedX, selectedY, newX, newY) && isWhite(boards[0][selectedX][selectedY]) == white)
			{
				move(0, selectedX, selectedY, newX, newY);
				selectedX = -1;
				selectedY = -1;
			}
			//Select Square
			else if(!isPiece(boards[0][newX][newY]) || selectedX == newX && selectedY == newY)
			{
				selectedX = -1;
				selectedY = -1;
			}
			else
			{
				selectedX = (mouseX - boardLeft)/squareSize;
				selectedY = (mouseY - boardTop)/squareSize;
			}
		}
	}
	clicking = click;
}

void randomMove()//Picks a Random Legal Move
{
	vector<struct move> moves = allMoves(0, white);
	if(moves.size() == 0)
	{
		cout << "No Moves\n";
		return;
	}
	move(0, moves[rand()%moves.size()]);
}

class moveTree;

void scoreChild(moveTree* child);

void buildChild(moveTree* child, int timeLimit);

class moveTree
{
	public:
	bool whiteTurn = white;//Whether to Look at Black or White Moves
	moveTree* children = NULL;//List of All Subtrees
	int cBoard = -1;//Board to Make Moves From
	struct move boardMove;//Move Made to get to This Board
	int bestChild = -1;//The Highest Scoring Child, -1 if Children Not Scored Yet
	int childNum = -1;//How Many Children This Node has, -1 if Children Not Generated Yet
	int score = -1;//Score of this Node

	moveTree()//Initializes Nothing, JUst Here to Have a Default Constructor
	{

	}

	moveTree(int b, bool w)//Used to Make the Root of the Tree
	{
		whiteTurn = w;
		cBoard = b;
		score = concurrentScore(b);
	}

	moveTree(int b, struct move m, bool w)//Used for All Children of the Root
	{
		whiteTurn = w;
		cBoard = b;
		boardMove = m;
		move(cBoard, boardMove);
	}

	bool generateMoves(int timeLimit)//Generates One Layer of Children in the Tree, Recursively find the Leaves to Generate their Children, Returns True if Out of Time
	{
		if(childNum == -1)//Children Not Generated Yet
		{
			vector<struct move> moves = allMoves(cBoard, whiteTurn);
			childNum = (int)moves.size();
			children = new moveTree[childNum];
			for(int i = 0; i < childNum; i++)
			{
				int cb = newBoard();
				copyBoard(cBoard, cb);
				children[i] = moveTree(cb, moves[i], !whiteTurn);
				children[i].score = score + scoreMove(cBoard, moves[i]);
			}
		}
		else if(childNum == 0)//Dead End
		{
			bestChild = 0;
			score = whiteTurn ? INT_MIN : INT_MAX;
		}
		else//Recursively Call on Children
		{
			if(SDL_GetTicks() >= timeLimit) return true;
			thread* threads = NULL;
			int threadNum = 0;
			if(cBoard == 0)//Root
			{
				threads = new thread[childNum];
				for(int i = 0; i < childNum; i++)
				{
					threads[threadNum] = thread(&buildChild, &(children[i]), timeLimit);
					threadNum++;
				}
			}
			else for(int i = 0; i < childNum; i++) children[i].generateMoves(timeLimit);
			for(int i = 0; i < threadNum; i++) threads[i].join();
			if(threads != NULL) delete[] threads;
		}
		return false;
	}

	void scoreMoves()//Scores All Children Recursively and Picks the Best One
	{
		if(bestChild != -1) return;//No Children
		int bestScore = whiteTurn?INT_MIN:INT_MAX;
		int best = 0;
		thread* threads = NULL;
		int threadNum = 0;
		if(cBoard == 0)//Root
		{
			threads = new thread[childNum];
			for(int i = 0; i < childNum; i++)
			{
				threads[threadNum] = thread(&scoreChild, &(children[i]));
				threadNum++;
			}
			for(int i = 0; i < threadNum; i++) threads[i].join();
		}
		else for(int i = 0; i < childNum; i++) scoreChild(&(children[i]));
		for(int i = 0; i < childNum; i++) if((children[i].score >= bestScore && whiteTurn) || (children[i].score <= bestScore && !whiteTurn))
		{
			best = i;
			bestScore = children[i].score;
		}
		bestChild = best;
		score = bestScore;
		if(threads != NULL) delete[] threads;
	}

	int scoreAB(int minG, int maxG)//Scores Moves Using Alpha Beta Pruning
	{
		//Explanation from https://www.geeksforgeeks.org/dsa/minimax-algorithm-in-game-theory-set-4-alpha-beta-pruning/, though the code wasn't very helpful other than for understanding the concept
		if(childNum == -1)//Leaf Node
		{
			score += nonConcScore(cBoard);
			return score;
		}

		score = whiteTurn?INT_MIN:INT_MAX;
		bestChild = 0;
		for(int i = 0; i < childNum; i++)
		{
			int s = children[i].scoreAB(minG, maxG);
			if(s >= score && whiteTurn)
			{
				bestChild = i;
				score = s;
				maxG = max(maxG, s);
				if(maxG > minG) return score;
			}
			else if(s <= score && !whiteTurn)
			{
				bestChild = i;
				score = s;
				minG = min(minG, score);
				if(maxG > minG) return score;
			}
		}
		return score;
	}

	int scoreAB()//Scores Moves Using Alpha Beta Pruning
	{
		return scoreAB(INT_MAX, INT_MIN);
	}

	void deleteBoard()//Deletes Allocated Lists of MoveTrees
	{
		for(int i = 0; i < childNum; i++) children[i].deleteBoard();
		delete[] children;
	}
};

void scoreChild(moveTree* child)//Helper Method for scoreMoves() in MoveTree, Scores One Child, For Use with Threads
{
	if(child->childNum == -1) child->score += nonConcScore(child->cBoard);
	else child->scoreMoves();
}

void scoreChildAB(moveTree* child)
{
	child->scoreAB(INT_MAX, INT_MIN);
}

void buildChild(moveTree* child, int timeLimit)//Helper Method for generateMoves() in MoveTree, Generates One Child, For Use with Threads
{
	child->generateMoves(timeLimit);
}

void botMove()//Finds and Makes the Best Moves
{
	//Random Moves
	if(whiteBot && blackBot)
	{
		if(white && whiteRand < randMoves)
		{
			randomMove();
			whiteRand++;
			return;
		}
		if(!white && blackRand < randMoves)
		{
			randomMove();
			blackRand++;
			copyBoard(0, 1);
			return;
		}
	}

	//Find Best Move
	moveTree moves(0, white);
	int startTime = SDL_GetTicks();
	int layers = 1;

	//Build the Tree
	while(!moves.generateMoves(startTime + 1000 * buildRatio)) layers++;//Breaks Once Out of Time
	buildTime = (buildTime * turns + (SDL_GetTicks() - startTime) * 2)/(turns + 2);//Calculate How Long Building the Tree Took for Timing Reasons

	//Score the Tree
	moves.scoreMoves();
	scoreTime = (scoreTime * turns + (SDL_GetTicks() - startTime - buildTime) * 2)/(turns + 2);//Calculate How Long Scoring the Tree Took for Timing Reasons

	buildRatio = (buildTime * 1.0)/(buildTime + scoreTime);//Adjust how Long to Spend Building to Stay on Time
	turns++;//Number of Data Points for Timing

	move(0, moves.children[moves.bestChild].boardMove);//Make Best Move
	boardNum = 2;//Reset Back to 0 Boards Made, Effectively "Freeing" the Memory
	moves.deleteBoard();
}

void swapBots()//Swaps the Brains of the Bots to Keep Testing Fair
{
	//Swap Brains
	brain temp = blackBrain;
	blackBrain = whiteBrain;
	whiteBrain = temp;

	resetBoard();
	//Reset to Copied Board
	if(!swapped)
	{
		copyBoard(1, 0);
		randMoves = 0;
	}
	else
	{
		//Check Wins
		if(whiteWins >= blackWins + cutoff || whiteWins > blackWins && whiteWins + blackWins + draws >= games)
		{
			cout << "White has won by " << whiteWins - blackWins << " after " << blackWins + whiteWins + draws << " games!\n";
			whiteWins = 0;
			blackWins = 0;
			draws = 0;
			blackBrain = whiteBrain;
			mutateBlack();
			randMoves = 0;
		}
		else if(blackWins >= whiteWins + cutoff || blackWins > whiteWins && blackWins + whiteWins + draws >= games)
		{
			cout << "Black has won by " << blackWins - whiteWins << " after " << blackWins + whiteWins + draws << " games!\n";
			whiteWins = 0;
			blackWins = 0;
			draws = 0;
			whiteBrain = blackBrain;
			mutateBlack();
			randMoves = 0;
		}
	}
	swapped = !swapped;
}

int main()
{
	init();
	paint();
	while(true)
	{
		handleMouse();
		paint();
		if((white && whiteBot || !white && blackBot) && !whiteWin && !blackWin && !draw) botMove();
		if(whiteWin || blackWin || draw)
		{
			//Track Wins if Bot Playing Itself
			if(!whiteBot || !blackBot || (blackRand == randMoves && whiteRand == randMoves))
			{
				if((whiteWin && !swapped || blackWin) && swapped && whiteBot && blackBot) whiteWins++;
				else if((blackWin && !swapped || whiteWin && swapped) && whiteBot && blackBot) blackWins++;
				else if((draw) && whiteBot && blackBot) draws++;
				if(swapped) cout << "\t";
				cout << whiteWins << "-" << draws << "-" << blackWins << "\n";
			}
			if(!whiteBot || !blackBot)//Show the Player the End
			{
				paint();
				SDL_Delay(5000);
				resetBoard();
			}
			else swapBots();
		}
	}
	return 0;
}