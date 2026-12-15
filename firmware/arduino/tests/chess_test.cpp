#include <cassert>
#include <iostream>
#include "../BMO/Chess.h"
static unsigned perft(const ChessPosition& p,int depth){if(!depth)return 1;unsigned n=0;for(int f=0;f<64;f++)for(int t=0;t<64;t++)if(p.legal(f,t)){auto q=p;q.apply(f,t);n+=perft(q,depth-1);}return n;}
int main(){ChessPosition p;p.reset();assert(perft(p,1)==20);assert(perft(p,2)==400);assert(perft(p,3)==8902);assert(perft(p,4)==197281);std::cout<<"Chess start perft d1/d2/d3/d4: 20/400/8902/197281 PASS\n";
 p.apply(53,45);p.apply(12,28);p.apply(54,38);assert(p.legal(3,39));p.apply(3,39);assert(p.check(1)&&!p.hasMove());std::cout<<"Fool's mate PASS\n";
 p.reset();p.apply(52,36);p.apply(8,16);p.apply(36,28);p.apply(11,27);assert(p.legal(28,19));p.apply(28,19);assert(p.b[27]==0);std::cout<<"En passant PASS\n";
 p=ChessPosition{};p.b[60]=6;p.b[63]=4;p.b[4]=-6;p.turn=1;assert(p.legal(60,62));p.apply(60,62);assert(p.b[61]==4&&p.b[62]==6);std::cout<<"Castling PASS\n";
}
