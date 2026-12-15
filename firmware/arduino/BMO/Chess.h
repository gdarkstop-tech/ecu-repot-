#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
// Signed pieces: pawn knight bishop rook queen king. White moves toward row 0.
struct ChessPosition {
 int8_t b[64]={};int turn=1;uint8_t castle=15;int ep=-1;int half=0;
 void reset(){const int8_t back[]={4,2,3,5,6,3,2,4};memset(b,0,sizeof(b));for(int i=0;i<8;i++){b[i]=-back[i];b[8+i]=-1;b[48+i]=1;b[56+i]=back[i];}turn=1;castle=15;ep=-1;half=0;}
 bool attack(int f,int t) const {int p=b[f],a=abs(p);if(!p||f==t)return false;int dx=t%8-f%8,dy=t/8-f/8,ax=abs(dx),ay=abs(dy);if(a==1)return ax==1&&dy==(p>0?-1:1);if(a==2)return ax*ay==2;if(a==6)return ax<=1&&ay<=1;if(!((a==3&&ax==ay)||(a==4&&(!ax||!ay))||(a==5&&(ax==ay||!ax||!ay))))return false;int sx=(dx>0)-(dx<0),sy=(dy>0)-(dy<0);for(int k=f+sx+sy*8;k!=t;k+=sx+sy*8)if(b[k])return false;return true;}
 bool attacked(int t,int by)const{for(int i=0;i<64;i++)if(b[i]*by>0&&attack(i,t))return true;return false;}
 bool check(int side)const{for(int i=0;i<64;i++)if(b[i]==6*side)return attacked(i,-side);return true;}
 bool pseudo(int f,int t)const{if(f<0||f>=64||t<0||t>=64||f==t||b[f]*turn<=0||b[t]*turn>0||abs(b[t])==6)return false;int p=abs(b[f]),dx=t%8-f%8,dy=t/8-f/8,d=-turn;
 if(p==1){if(!dx&&!b[t]&&dy==d)return true;if(!dx&&!b[t]&&dy==2*d&&f/8==(turn==1?6:1)&&!b[f+8*d])return true;return abs(dx)==1&&dy==d&&(b[t]*turn<0||(!b[t]&&t==ep));}
 if(p==6&&dy==0&&abs(dx)==2){int base=turn==1?56:0;if(f!=base+4)return false;int bit=(turn==1?0:2)+(dx>0?0:1);if(!(castle&(1<<bit))||b[base+(dx>0?7:0)]!=4*turn||check(turn))return false;int s=dx>0?1:-1;for(int i=f+s;i!=base+(dx>0?7:0);i+=s)if(b[i])return false;ChessPosition mid=*this;mid.b[f+s]=mid.b[f];mid.b[f]=0;return !mid.check(turn);}
 return attack(f,t);}
 void apply(int f,int t){int p=b[f],cap=b[t],side=turn;int dx=t%8-f%8;if(abs(p)==1&&t==ep&&!cap&&dx)b[t+8*side]=0;if(abs(p)==6&&abs(dx)==2){int r=f/8*8+(dx>0?7:0);b[f+(dx>0?1:-1)]=b[r];b[r]=0;}if(abs(p)==6)castle&=side==1?12:3;const int rook[]={63,56,7,0};for(int k=0;k<4;k++)if(f==rook[k]||t==rook[k])castle&=~(1<<k);b[t]=p;b[f]=0;if(abs(p)==1&&(t/8==0||t/8==7))b[t]=5*side;ep=abs(p)==1&&abs(t-f)==16?(f+t)/2:-1;half=(abs(p)==1||cap)?0:half+1;turn=-turn;}
 bool legal(int f,int t)const{if(!pseudo(f,t))return false;ChessPosition q=*this;q.apply(f,t);return !q.check(turn);}
 bool hasMove()const{for(int f=0;f<64;f++)if(b[f]*turn>0)for(int t=0;t<64;t++)if(legal(f,t))return true;return false;}
 int score(int side)const{const int v[]={0,100,320,330,500,900,0};int n=0;for(int i=0;i<64;i++)if(b[i])n+=(b[i]>0?1:-1)*v[abs(b[i])];return n*side;}
 int search(int depth,int alpha,int beta)const{if(!depth)return score(turn);int best=-30000;bool any=false;for(int f=0;f<64;f++)if(b[f]*turn>0)for(int t=0;t<64;t++)if(legal(f,t)){any=true;ChessPosition q=*this;q.apply(f,t);int s=-q.search(depth-1,-beta,-alpha);if(s>best)best=s;if(s>alpha)alpha=s;if(alpha>=beta)return best;}return any?best:(check(turn)?-29000:0);}
};
