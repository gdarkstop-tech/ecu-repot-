#pragma once
#include <stdint.h>
static int lineWinner(const uint8_t* b,int w,int h,int k){const int dx[]={1,0,1,1},dy[]={0,1,1,-1};for(int y=0;y<h;y++)for(int x=0;x<w;x++)if(b[y*w+x])for(int d=0;d<4;d++){int xx=x+(k-1)*dx[d],yy=y+(k-1)*dy[d];if(xx<0||xx>=w||yy<0||yy>=h)continue;bool ok=true;for(int j=1;j<k;j++)if(b[(y+j*dy[d])*w+x+j*dx[d]]!=b[y*w+x])ok=false;if(ok)return b[y*w+x];}bool full=true;for(int i=0;i<w*h;i++)if(!b[i])full=false;return full?3:0;}
static int xoSearch(uint8_t* b,int p,int depth){int w=lineWinner(b,3,3,3);if(w)return w==3?0:w==p?10+depth:-10-depth;if(!depth)return 0;int best=-100;for(int i=0;i<9;i++)if(!b[i]){b[i]=p;int s=-xoSearch(b,3-p,depth-1);b[i]=0;if(s>best)best=s;}return best;}
