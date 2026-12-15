#pragma once
// Seven games. Logic from V18 (chess and XO host-tested); drawing uses the dark game background.
#include <Preferences.h>
#include "Chess.h"
#include "BoardLogic.h"
static const char* gameNames[]={"Chess","XO","Snake","4 in a Row","Ping Pong","Memory","Tank Battle"};
static int game=-1,modeChoice=0,levelChoice=1,cursor=0,selectedSquare=-1,player=1,winner=0;
static bool paused=false,gameDirty=false,gameFull=false,pongServe=false;
static uint32_t gameTick=0,moveAt=0,gameStart=0,memoryUntil=0;
static int scoreA=0,scoreB=0,moves=0,bestSnake=0,gameStats[7][3]={};
static uint8_t board[42]={},cards[12]={},matched[12]={};static int firstCard=-1,secondCard=-1;
static ChessPosition chess;
static int snakeX[120],snakeY[120],snakeLen=0,foodX=0,foodY=0,dirX=1,dirY=0,nextX=1,nextY=0;
static int ballX,ballY,ballDX,ballDY,paddle[2],tankX[2],tankY[2],tankDX[2],tankDY[2];
struct Shot{int x,y,dx,dy;bool live;};static Shot shots[2];
static void loadStats(){Preferences p;if(p.begin("bmo18stats",true)){bestSnake=p.getInt("snake",0);p.getBytes("records",gameStats,sizeof(gameStats));p.end();}}
static void saveStats(){Preferences p;if(p.begin("bmo18stats",false)){p.putInt("snake",bestSnake);p.putBytes("records",gameStats,sizeof(gameStats));p.end();}}
static void finishGame(int w){if(winner)return;winner=w;int idx=w==3?2:w-1;if(game>=0&&idx>=0&&idx<3){gameStats[game][idx]++;saveStats();}gameDirty=true;}
static void spawnFood(){int origin=random(240);for(int i=0;i<240;i++){int q=(origin+i)%240,x=q%20,y=q/20;bool hit=false;for(int j=0;j<snakeLen;j++)if(snakeX[j]==x&&snakeY[j]==y)hit=true;if(!hit){foodX=x;foodY=y;return;}}finishGame(1);}
static void resetGame(int g,int two,int lvl){game=g;modeChoice=two;levelChoice=lvl;cursor=0;selectedSquare=-1;player=1;winner=0;paused=false;gameTick=moveAt=millis();gameStart=0;memoryUntil=0;scoreA=scoreB=moves=0;memset(board,0,sizeof(board));memset(matched,0,sizeof(matched));firstCard=secondCard=-1;chess.reset();if(g==5){for(int i=0;i<12;i++)cards[i]=i/2;for(int i=11;i>0;i--){int j=random(i+1);uint8_t t=cards[i];cards[i]=cards[j];cards[j]=t;}}snakeLen=3;for(int i=0;i<3;i++){snakeX[i]=8-i;snakeY[i]=5;}dirX=nextX=1;dirY=nextY=0;spawnFood();ballX=240;ballY=173;pongServe=false;ballDX=4;ballDY=3;paddle[0]=paddle[1]=173;tankX[0]=60;tankX[1]=420;tankY[0]=tankY[1]=175;tankDX[0]=1;tankDX[1]=-1;tankDY[0]=tankDY[1]=0;shots[0].live=shots[1].live=false;gameFull=gameDirty=true;}
static int dropRow(int col){for(int y=5;y>=0;y--)if(!board[y*7+col])return y*7+col;return -1;}
static void gameMove(int dx,int dy,bool a,int who){if(game<0||paused)return;if(winner){if(a&&who==0)resetGame(game,modeChoice,levelChoice);return;}if(game==2){if(who)return;if((dx||dy)&&!(dx==-dirX&&dy==-dirY)){nextX=dx;nextY=dy;}if(a)paused=true;return;}if(game==4||game==6)return;
 if(modeChoice&&who!=player-1)return;if(!modeChoice&&who!=0)return;if(!modeChoice&&player==2&&game!=5)return;
 int cols=game==0?8:game==1?3:game==3?7:4, rows=game==0?8:game==1?3:game==3?1:3;
 if(dx||dy){cursor=((cursor/cols+dy+rows)%rows)*cols+(cursor%cols+dx+cols)%cols;gameDirty=true;}
 if(!a)return;
 if(game==0){if(selectedSquare<0){if(chess.b[cursor]*chess.turn>0)selectedSquare=cursor;}else if(chess.legal(selectedSquare,cursor)){chess.apply(selectedSquare,cursor);player=chess.turn==1?1:2;selectedSquare=-1;moveAt=millis();if(!chess.hasMove())finishGame(chess.check(chess.turn)?3-player:3);else if(chess.half>=100)finishGame(3);}else selectedSquare=chess.b[cursor]*chess.turn>0?cursor:-1;}
 if(game==1&&!board[cursor]){board[cursor]=player;int w=lineWinner(board,3,3,3);if(w)finishGame(w);else player=3-player;}
 if(game==3){int i=dropRow(cursor);if(i>=0){board[i]=player;int w=lineWinner(board,7,6,4);if(w)finishGame(w);else player=3-player;}}
 if(game==5&&!memoryUntil&&!matched[cursor]&&cursor!=firstCard){if(!gameStart)gameStart=millis();if(firstCard<0)firstCard=cursor;else{secondCard=cursor;moves++;if(cards[firstCard]==cards[secondCard]){matched[firstCard]=matched[secondCard]=1;if(player==1)scoreA++;else scoreB++;firstCard=secondCard=-1;if(scoreA+scoreB==6)finishGame(!modeChoice?1:scoreA==scoreB?3:scoreA>scoreB?1:2);}else memoryUntil=millis()+1100;}}
 gameDirty=true;}
static void botMove(){if(game<0||modeChoice||player!=2||winner||paused)return;if(millis()-moveAt<250)return;
 if(game==0){int bf=-1,bt=-1,best=-40000,seen=0;for(int f=0;f<64;f++)if(chess.b[f]*chess.turn>0)for(int t=0;t<64;t++)if(chess.legal(f,t)){ChessPosition q=chess;q.apply(f,t);int s=levelChoice==0?random(1000):levelChoice==1?q.score(chess.turn):-q.search(1,-30000,30000);if(s>best||(s==best&&random(++seen)==0)){if(s>best)seen=1;best=s;bf=f;bt=t;}}if(bf>=0){chess.apply(bf,bt);player=1;moveAt=millis();if(!chess.hasMove())finishGame(chess.check(1)?2:3);else if(chess.half>=100)finishGame(3);}else finishGame(chess.check(-1)?1:3);gameDirty=true;}
 if(game==1){int best=-100,iBest=-1;for(int i=0;i<9;i++)if(!board[i]){board[i]=2;int s=levelChoice==0?random(9):-xoSearch(board,1,levelChoice==2?9:2);board[i]=0;if(s>best){best=s;iBest=i;}}if(iBest>=0){board[iBest]=2;int w=lineWinner(board,3,3,3);if(w)finishGame(w);else player=1;}gameDirty=true;}
 if(game==3){int best=-10000,choice=-1;for(int c=0;c<7;c++){int i=dropRow(c);if(i<0)continue;board[i]=2;int s=lineWinner(board,7,6,4)==2?1000:10-abs(3-c);if(s<1000&&levelChoice>0)for(int j=0;j<7;j++){int q=dropRow(j);if(q>=0){board[q]=1;if(lineWinner(board,7,6,4)==1)s-=100;board[q]=0;}}board[i]=0;if(s>best){best=s;choice=i;}}if(choice>=0){board[choice]=2;int w=lineWinner(board,7,6,4);if(w)finishGame(w);else player=1;}gameDirty=true;}}
static void realGame(const PadState& p,const PadState& q,uint16_t e1,uint16_t e2){if(game<0||winner||paused)return;uint32_t now=millis();if(game==5&&memoryUntil&&int32_t(now-memoryUntil)>=0){memoryUntil=0;firstCard=secondCard=-1;if(modeChoice)player=3-player;gameDirty=true;}if(game==2){if(now-gameTick<(uint32_t)max(80,230-scoreA*8))return;gameTick=now;dirX=nextX;dirY=nextY;int x=snakeX[0]+dirX,y=snakeY[0]+dirY;bool eat=x==foodX&&y==foodY;if(x<0||x>=20||y<0||y>=12){finishGame(2);return;}for(int i=0;i<snakeLen-(eat?0:1);i++)if(x==snakeX[i]&&y==snakeY[i]){finishGame(2);return;}if(eat&&snakeLen<120)snakeLen++;for(int i=snakeLen-1;i>0;i--){snakeX[i]=snakeX[i-1];snakeY[i]=snakeY[i-1];}snakeX[0]=x;snakeY[0]=y;if(eat){scoreA++;if(scoreA>bestSnake){bestSnake=scoreA;saveStats();}spawnFood();}gameDirty=true;}
 if(game==4){if((e1&PA)||(modeChoice&&(e2&PA)))pongServe=true;if(!pongServe)return;}if(game==4&&now-gameTick>=90){gameTick=now;if(modeChoice&&(!p.valid||!q.valid))return;int v=p.y/5000,w=modeChoice?q.y/5000:constrain((ballY-paddle[1])/3,-5,5);paddle[0]=constrain(paddle[0]+v*3,92,265);paddle[1]=constrain(paddle[1]+w*3,92,265);ballX+=ballDX*2;ballY+=ballDY*2;if(ballY<66||ballY>291){ballDY=-ballDY;ballY=constrain(ballY,66,291);}if(ballDX<0&&ballX<=28&&ballX>=15&&abs(ballY-paddle[0])<35)ballDX=abs(ballDX);if(ballDX>0&&ballX>=452&&ballX<=465&&abs(ballY-paddle[1])<35)ballDX=-abs(ballDX);if(ballX<8||ballX>472){if(ballX<8)scoreB++;else scoreA++;if(scoreA>=7||scoreB>=7)finishGame(scoreA>=7?1:2);ballX=240;ballY=175;ballDX=-ballDX;pongServe=false;}gameDirty=true;}
 if(game==6){if(!p.valid||!q.valid)return;const PadState pads[]={p,q};uint16_t edges[]={e1,e2};for(int i=0;i<2;i++)if((edges[i]&PA)&&!shots[i].live){shots[i]={tankX[i],tankY[i],tankDX[i],tankDY[i],true};}if(now-gameTick<100)return;gameTick=now;for(int i=0;i<2;i++){int dx=abs(pads[i].x)>9000?(pads[i].x>0?1:-1):0,dy=abs(pads[i].y)>9000?(pads[i].y>0?1:-1):0;if(dx||dy){tankDX[i]=dx;tankDY[i]=dy;tankX[i]=constrain(tankX[i]+dx*8,20,460);tankY[i]=constrain(tankY[i]+dy*8,70,290);}if(shots[i].live){auto &s=shots[i];s.x+=s.dx*15;s.y+=s.dy*15;if(s.x<0||s.x>=480||s.y<50||s.y>=310)s.live=false;else if(abs(s.x-tankX[1-i])<18&&abs(s.y-tankY[1-i])<18){s.live=false;if(i==0)scoreA++;else scoreB++;if(scoreA>=5||scoreB>=5)finishGame(scoreA>=5?1:2);}}}gameDirty=true;}}
// ---------------------------------------------------------------- drawing
// What is on the screen now, so a frame sends only what changed (1 MHz: ~24 us per pixel).
// V19.5: a moving tank sends only the strip it left behind (V19.4: its whole 39x39 box, so a
// frame took ~100 ms of a 100 ms tick); XO and Memory show the cursor as a yellow frame around
// the square (V19.4 recoloured two whole squares, ~0.25 s per move); Snake no longer draws its
// 240 empty squares over the already dark screen at the start (~1.9 s). Ping Pong and
// Connect Four draw exactly as before.
struct GameView {
  int cellCache[240];
  String header;
  TextSlot stat;
  int ballX = -100, ballY = -100;
  int paddle[2] = {-100, -100};
  int tankX[2] = {-100, -100}, tankY[2] = {-100, -100}, tankDX[2] = {0, 0}, tankDY[2] = {0, 0};
  int shotX[2] = {-100, -100}, shotY[2] = {-100, -100};
  int cursorFrame = -1;  // XO / Memory: the square the yellow frame is around
};
static GameView view;

static void drawTanks() {
  for (int i = 0; i < 2; i++)
    if (view.shotX[i] >= 0) G->fillCircle(view.shotX[i], view.shotY[i], 5, BG);
  bool need[2], erase[2];
  for (int i = 0; i < 2; i++) {
    bool first = view.tankX[i] < 0;
    bool moved = !first && (view.tankX[i] != tankX[i] || view.tankY[i] != tankY[i] || view.tankDX[i] != tankDX[i] ||
                            view.tankDY[i] != tankDY[i]);
    bool shotCut = false;  // an erased shot may have cut into this tank
    for (int k = 0; k < 2; k++)
      if (view.shotX[k] >= 0 && abs(view.shotX[k] - tankX[i]) < 26 && abs(view.shotY[k] - tankY[i]) < 26) shotCut = true;
    need[i] = first || moved || shotCut;
    erase[i] = moved;
  }
  for (int i = 0; i < 2; i++)  // erasing one tank's old box (+-19) may cut into the other tank or its barrel (+-18)
    if (erase[i] && abs(view.tankX[i] - tankX[1 - i]) < 38 && abs(view.tankY[i] - tankY[1 - i]) < 38) need[1 - i] = true;
  if ((need[0] || need[1]) && abs(tankX[0] - tankX[1]) < 38 && abs(tankY[0] - tankY[1]) < 38)
    need[0] = need[1] = true;  // touching tanks: redraw both, in the usual order (tank 2 on top)
  for (int i = 0; i < 2; i++) {
    if (!erase[i]) continue;
    int ox = view.tankX[i], oy = view.tankY[i], nx = tankX[i], ny = tankY[i];
    G->drawLine(ox, oy, ox + view.tankDX[i] * 18, oy + view.tankDY[i] * 18, BG);  // old barrel
    if (abs(nx - ox) >= 24 || abs(ny - oy) >= 24) {
      G->fillRect(ox - 12, oy - 12, 24, 24, BG);  // no overlap: the whole old body
    } else {  // only the strips of the old body that the new body does not cover
      if (nx > ox) G->fillRect(ox - 12, oy - 12, nx - ox, 24, BG);
      if (nx < ox) G->fillRect(nx + 12, oy - 12, ox - nx, 24, BG);
      if (ny > oy) G->fillRect(ox - 12, oy - 12, 24, ny - oy, BG);
      if (ny < oy) G->fillRect(ox - 12, ny + 12, 24, oy - ny, BG);
    }
  }
  for (int i = 0; i < 2; i++) {
    if (!need[i]) continue;
    G->fillRect(tankX[i] - 12, tankY[i] - 12, 24, 24, i ? RED : MINT);
    G->drawLine(tankX[i], tankY[i], tankX[i] + tankDX[i] * 18, tankY[i] + tankDY[i] * 18, WHITE);
    view.tankX[i] = tankX[i];
    view.tankY[i] = tankY[i];
    view.tankDX[i] = tankDX[i];
    view.tankDY[i] = tankDY[i];
  }
  for (int i = 0; i < 2; i++) {
    view.shotX[i] = -100;
    if (!shots[i].live) continue;
    G->fillCircle(shots[i].x, shots[i].y, 5, YELLOW);
    view.shotX[i] = shots[i].x;
    view.shotY[i] = shots[i].y;
  }
}

// XO / Memory cursor: a 3-pixel yellow frame in the gap around the square (4 columns for
// Memory, 3 for XO), moved by erasing the old frame. Far fewer pixels than recolouring squares.
static void cursorFrame(int i, int x0, int y0, int dx, int dy, int w, int h, uint16_t color) {
  int cols = game == 5 ? 4 : 3, x = x0 + i % cols * dx, y = y0 + i / cols * dy;
  for (int k = 1; k <= 3; k++) G->drawRect(x - k, y - k, w + 2 * k, h + 2 * k, color);
}
static void drawCursorFrame(int i, int x0, int y0, int dx, int dy, int w, int h) {
  if (view.cursorFrame == i) return;
  if (view.cursorFrame >= 0) cursorFrame(view.cursorFrame, x0, y0, dx, dy, w, h, BG);
  cursorFrame(i, x0, y0, dx, dy, w, h, YELLOW);
  view.cursorFrame = i;
}

// Draws the game through G (the screen, or the off-screen canvas for the repair).
static void drawGame() {
  if (!screenReady || game < 0 || !gameDirty) return;
  gameDirty = false;
  if (gameFull) {
    if (G == &tft) fillRows(BG);
    else G->fillScreen(BG);
    gameFull = false;
    view = GameView{};
    for (int i = 0; i < 240; i++) view.cellCache[i] = game == 2 ? BG : -999;  // Snake: empty squares are already BG
    view.stat.place(8, 26, 2);
  }
  String stat = game == 2 ? "Score " + String(scoreA) + " Best " + String(bestSnake) + " x" + String(1 + scoreA / 5)
                : game == 4 || game == 6 ? String(scoreA) + " : " + String(scoreB) + (game == 4 && !pongServe ? "  A: serve" : "")
                : game == 5 ? "Pairs " + String(scoreA + scoreB) + "/6  Moves " + String(moves)
                : game == 0 ? String("Turn: ") + (player == 1 ? "White (you)" : (modeChoice ? "Black" : "Black (BMO)"))
                            : "Turn: P" + String(player);
  if (stat != view.header) {
    if (!view.header.length()) {
      label(8, 5, gameNames[game], 2, MINT);
      label(348, 5, "B: menu", 2);
    }
    view.stat.set(stat, WHITE, BG);
    view.header = stat;
  }
  int* cellCache = view.cellCache;
  if (game == 0) {
    for (int i = 0; i < 64; i++) {
      int code = chess.b[i] + 8 + (i == cursor ? 32 : 0) + (i == selectedSquare ? 64 : 0);
      if (cellCache[i] == code) continue;
      cellCache[i] = code;
      int x = 104 + (i % 8) * 32, y = 52 + i / 8 * 32;
      G->fillRect(x, y, 32, 32, ((i % 8 + i / 8) & 1) ? SOFT : MINT);
      if (i == cursor || i == selectedSquare) G->drawRect(x, y, 32, 32, YELLOW);
      if (chess.b[i]) {
        const char* names = " PNBRQK";
        G->setFont(&fonts::Font0);
        G->setTextColor(chess.b[i] > 0 ? WHITE : INK);
        G->setTextSize(3);
        G->setCursor(x + 7, y + 4);
        G->print(names[abs(chess.b[i])]);
      }
    }
  }
  if (game == 1) {
    for (int i = 0; i < 9; i++) {
      int code = board[i];
      if (cellCache[i] == code) continue;
      cellCache[i] = code;
      int x = 126 + i % 3 * 76, y = 57 + i / 3 * 76;
      G->fillRoundRect(x, y, 70, 70, 8, SOFT);
      if (board[i]) label(x + 21, y + 15, board[i] == 1 ? "X" : "O", 4, board[i] == 1 ? YELLOW : MINT);
    }
    drawCursorFrame(cursor, 126, 57, 76, 76, 70, 70);
  }
  if (game == 3) {
    for (int i = 0; i < 42; i++) {
      int code = board[i] + (i % 7 == cursor && i < 7 ? 8 : 0);
      if (cellCache[i] == code) continue;
      cellCache[i] = code;
      int x = 100 + i % 7 * 40, y = 62 + i / 7 * 40;
      G->fillCircle(x + 20, y + 19, 17, board[i] == 1 ? YELLOW : board[i] == 2 ? RED : SOFT);
      if (i % 7 == cursor && i < 7) G->drawRect(x, y - 6, 40, 40, WHITE);
      else if (i < 7) G->drawRect(x, y - 6, 40, 40, BG);
    }
  }
  if (game == 5) {
    const char* chars = "ABCDEF";
    for (int i = 0; i < 12; i++) {
      int x = 64 + i % 4 * 88, y = 55 + i / 4 * 82;
      bool show = matched[i] || i == firstCard || i == secondCard;
      int code = cards[i] + (show ? 8 : 0) + (matched[i] ? 16 : 0);
      if (cellCache[i] == code) continue;
      cellCache[i] = code;
      G->fillRoundRect(x, y, 80, 72, 8, matched[i] ? MINT : show ? BLUE : SOFT);  // face up: light, readable
      label(x + 27, y + 22, show ? String(chars[cards[i]]) : "?", 3, show ? INK : WHITE);
    }
    drawCursorFrame(cursor, 64, 55, 88, 82, 80, 72);
  }
  if (game == 2) {
    for (int y = 0; y < 12; y++)
      for (int x = 0; x < 20; x++) {
        uint16_t color = BG;
        if (x == foodX && y == foodY) color = RED;
        for (int j = 0; j < snakeLen; j++)
          if (snakeX[j] == x && snakeY[j] == y) {
            color = j ? MINT : YELLOW;
            break;
          }
        if (cellCache[y * 20 + x] != color) {
          cellCache[y * 20 + x] = color;
          G->fillRect(40 + x * 20, 60 + y * 20, 18, 18, color);
        }
      }
  }
  if (game == 4) {  // Ping Pong: drawn exactly as in V19 (it plays well; kept unchanged on purpose)
    if (view.ballX >= 0) G->fillCircle(view.ballX, view.ballY, 6, BG);
    for (int i = 0; i < 2; i++) {
      int x = i ? 455 : 14;
      if (view.paddle[i] >= 0) G->fillRect(x, view.paddle[i] - 31, 11, 62, BG);
      G->fillRect(x, paddle[i] - 31, 11, 62, MINT);
      view.paddle[i] = paddle[i];
    }
    G->fillCircle(ballX, ballY, 6, YELLOW);
    view.ballX = ballX;
    view.ballY = ballY;
  }
  if (game == 6) drawTanks();
  if (winner || paused) {
    G->fillRect(48, 137, 384, 48, INK);
    label(60, 150, winner ? (winner == 3 ? "Draw! A: replay" : "P" + String(winner) + " wins! A: replay") : "Paused - Menu to resume", 2, YELLOW);
  }
}

// The game drawn whole into the off-screen canvas (for the screen repair during a game). The
// screen's own record of what it shows is kept, so the next frame still sends only changes.
static bool renderGameToCanvas() {
  if (game < 0 || gameFull || !canvasReady) return false;
  static GameView keep;
  keep = view;
  bool dirty = gameDirty;
  G = &canvas;
  gameFull = gameDirty = true;
  drawGame();
  G = &tft;
  view = keep;
  gameDirty = dirty;
  gameFull = false;
  return true;
}
