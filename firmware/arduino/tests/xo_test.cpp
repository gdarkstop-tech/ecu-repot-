#include <stdint.h>
#include <cassert>
#include <iostream>
#include "../BMO/BoardLogic.h"
int branches=0;void verify(uint8_t*b){int w=lineWinner(b,3,3,3);assert(w!=1);if(w){branches++;return;}for(int i=0;i<9;i++)if(!b[i]){b[i]=1;w=lineWinner(b,3,3,3);assert(w!=1);if(!w){int best=-100,k=-1;for(int j=0;j<9;j++)if(!b[j]){b[j]=2;int s=-xoSearch(b,1,9);b[j]=0;if(s>best){best=s;k=j;}}assert(k>=0);b[k]=2;verify(b);b[k]=0;}else branches++;b[i]=0;}}int main(){uint8_t b[9]={};verify(b);std::cout<<"XO Hard: all "<<branches<<" reachable human branches, no human win PASS\n";uint8_t c[42]={};c[0]=c[8]=c[16]=c[24]=1;assert(lineWinner(c,7,6,4)==1);std::cout<<"Connect Four diagonal PASS\n";}
