#include "snake_api.h"
using namespace sapi;
class Tactic : public SnakeTactic {
int g=0,w=0,h=0,hd=0,bs=0,ln=0,gr=0;bool t=true;
int nx(int c,int d)const{int x=c%w+Move::DX[d],y=c/w+Move::DY[d];if(t)return(y+h)%h*w+(x+w)%w;return x>=0&&x<w&&y>=0&&y<h?y*w+x:hd;}
int ds(int a,int c)const{int i=abs(a%w-c%w),j=abs(a/w-c/w);return t?min(i,w-i)+min(j,h-j):i+j;}
bool ok(const Perception&p,int c,int d)const{int m=p.marks[c];return m!=g&&(m<=bs||m>bs+ln||d>=ln+bs+1-m+gr);}
int rm(const Perception&p,const View<int>&b,int c,int cp,int s)const{const Scratch&o=p.marks;const Scratch&q=p.queue;
for(int i=0;i<ln;i++){if(o[b[i]]!=g)o[b[i]]=bs+1+i;}
o[hd]=g;if(!ok(p,c,1))return 0;o[c]=s;q[0]=c;int n=1,k=0,d=1,e=1;
while(k<n){if(k==e){d++;e=n;}int a=q[k++];for(int m=0;m<4;m++){int x=nx(a,m);if(o[x]!=s&&ok(p,x,d+1)){o[x]=s;q[n++]=x;if(n>cp)return cp;}}}
return n;}
public:
int decide(const Perception&p)override{
w=p.width;h=p.height;t=p.toroidal;const Scratch&o=p.marks;g=p.newMark();
const View<int>&b=p.myBody;hd=b[0];int tl=b[b.size()-1];bs=p.newMark();ln=0;int g0=p.previousReward==15.0f?1:0;
if(p.selfCollision||p.selfCollisionWarning){ln=b.size();for(int i=0;i<ln;i++){p.newMark();}}
if(p.newMark()<bs)return decide(p);
bool r3=p.enemyCollision;
if(r3){for(const Enemy&e:p.enemies){for(int c:e.body){o[c]=g;}if(!t){for(int d=0;d<4;d++){o[nx(e.body[0],d)]=g;}}}}
int tw=p.turnsWithoutFood,st=p.starvationTurns;bool hu=tw>p.starvationTurns*800/1500;int tg=tl,bk=1<<30;
for(int i=0;i<p.foods.size();i++){int f=p.foods[i],d=ds(hd,f),e=p.foodRivalDistance(i);
int k=d+(r3&&e<=d+1?800000:hu?0:e<d?8+2*(d-e):e==d?2:0);if(k<bk){bk=k;tg=f;}}
int cp=tw>st-150?1:tw>st-400?b.size()+8:b.size()*2+(r3?260:200);
int r0=-1,s0=0,bm=p.validMoves[0];
for(int m:p.validMoves){if(r0>=0&&p.nanosLeft()<=0)break;
int c=nx(hd,m);bool f=p.foods.contains(c);gr=g0+(f?1:0);int r=rm(p,b,c,cp,p.newMark()),z=0;
if(r3){z=8;for(const Enemy&e:p.enemies){z=min(z,ds(c,e.body[0]));}}
int s=(z<<21)+(f?1<<20:0)-(ds(c,tg)<<10)-(hu?0:ds(c,tl));
if(r>r0||(r==r0&&s>s0)){r0=r;s0=s;bm=m;}}
if(r0<1){for(int m:p.validMoves){int c=nx(hd,m);if(c!=hd&&p.bodies[c]==0)return m;}}
return bm;}
};
