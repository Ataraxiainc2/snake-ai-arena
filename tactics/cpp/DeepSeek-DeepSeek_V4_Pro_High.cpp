#include "snake_api.h"
using namespace sapi;
class Tactic : public SnakeTactic {
public:
int decide(const Perception& p) override {
w=p.width;h=p.height;t=p.toroidal&&!p.wallCollision;el=p.enemyCollision;
const View<int>&b=p.myBody;hd=b[0];int L=b.size();g=p.newMark();bs=p.newMark();
ln=(p.selfCollision||p.selfCollisionWarning)?L:0;nf=p.foods.size();fb=bs+ln+1;
for(int i=0;i<ln+nf;i++){p.newMark();}
if(p.newMark()<bs)return decide(p);
const Scratch&o=p.marks;
if(el){for(const Enemy&e:p.enemies){for(int c:e.body){o[c]=g;}for(int d=0;d<4;d++){int x=nx(e.body[0],d);if(x>=0)o[x]=g;}}}
int tg=hd,bk=1<<30;
for(int i=0;i<nf;i++){int k=ds(hd,p.foods[i]);if(k<bk){bk=k;tg=p.foods[i];}}
int cap=L*5/2+200;i64 fu=p.fuelLeft();
if(fu<(i64)cap*40)cap=static_cast<int>(fu/40);
if(cap<64)cap=64;
dn=0;int be=p.validMoves[0],mr=0;
for(int i=0;i<p.validMoves.size();i++){
rm(p,-1,cap>1000?cap:1000);int bm=bt;
if(bm<0){int z=1<<30;for(int m:p.validMoves){int c=nx(hd,m);if(c<0||(dn>>m&1))continue;int k=ds(c,tg)*2+(m==p.myDirection?0:1);if(k<z){z=k;bm=m;}}}
if(bm<0)break;
dn|=1<<bm;int r=rm(p,bm,cap);
if(r>=(p.turnsWithoutFood>p.starvationTurns-150?1:cap))return bm;
if(r>mr){mr=r;be=bm;}
}
if(mr<1){for(int m:p.validMoves){int c=nx(hd,m);if(c>=0&&p.bodies[c]==0)return m;}}
return be;
}
private:
int g=0,w=0,h=0,hd=0,bs=0,ln=0,nf=0,fb=0,bp=0,bt=0,dn=0,gr=0;bool t=true,el=false;
int nx(int c,int d)const{int x=c%w+Move::DX[d],y=c/w+Move::DY[d];if(t)return(y+h)%h*w+(x+w)%w;return x>=0&&x<w&&y>=0&&y<h?y*w+x:-1;}
int ds(int a,int c)const{int i=abs(a%w-c%w),j=abs(a/w-c/w);return t?min(i,w-i)+min(j,h-j):i+j;}
int rm(const Perception&p,int m,int cap){
const Scratch&o=p.marks;int s=p.newMark();
gr=(m>=0&&p.foods.contains(nx(hd,m)))?1:0;
for(int i=0;i<nf;i++){if(o[p.foods[i]]!=g)o[p.foods[i]]=fb+i;}
for(int i=0;i<ln;i++){int c=p.myBody[i],u=o[c];o[c]=(u==g||(u>=fb&&u<fb+nf))?g:bs+1+i;}
o[hd]=s;p.queue[0]=hd*4;bp=1<<30;bt=-1;
int n=1,k=0,d=0,e=1;
while(k<n){
if((k&63)==0&&p.fuelLeft()<=0)break;
if(k==e){d++;e=n;if(m<0&&d>=bp)break;}
int a=p.queue[k++],f=a&3;a>>=2;int ax=a%w,ay=a/w;
for(int j=0;j<4;j++){
if(d==0&&(m<0?!p.validMoves.contains(j)||(dn>>j&1):j!=m))continue;
int x=ax+Move::DX[j],y=ay+Move::DY[j];
if(t){x=(x+w)%w;y=(y+h)%h;}else if(x<0||x>=w||y<0||y>=h)continue;
x+=y*w;int v=o[x];
if(v!=s&&v!=g&&(v<=bs||v>bs+ln||d>=ln+bs+1-v+gr)){
if(d==0)f=j;
if(v>=fb&&v<fb+nf){int c=d+1,r=p.foodRivalDistance(v-fb);c=(el&&r<8)?c+800000:(r<c?c+8+2*(c-r):c);if(c<bp){bp=c;bt=f;}}
o[x]=s;p.queue[n++]=x*4+f;if(n>cap)return cap;
}
}
}
return n-1;
}
};