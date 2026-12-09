import time
X=0,0,-1,1;Y=-1,1,0,0;AC='UP','DOWN','LEFT','RIGHT'
class A:
 def __init__(s):s.o=[];s.n=0;s.N={}
 def decide_action(s,p):
  t0=time.perf_counter();z=p['block_size'];w=p['width']//z;h=p['height']//z;t=p['active_rules']['toroidal_world']
  C=lambda c:c[1]//z*w+c[0]//z
  if len(s.o)!=w*h:s.o=[0]*(w*h);s.q=[0]*(w*h+1);s.N={}
  o=s.o;q=s.q
  if t not in s.N:
   L=[]
   for c in range(w*h):
    for d in range(4):x=c%w+X[d];y=c//w+Y[d];L.append(y%h*w+x%w if t else y*w+x if-1<x<w and-1<y<h else-1)
   s.N[t]=L
  N=s.N[t];b=[C(c)for c in p['my_body']];hd=b[0];tl=b[-1];v=p['my_score'];E=[[C(c)for c in e['body']]for e in p['enemies']]
  F=[C(c)for c in p['foods']];FS=set(F);s.n+=2;g=s.n-1;bs=s.n;ln=len(b)if v>98 else 0;s.n+=ln;g0=p['previous_reward']==15
  def nx(c,d):x=N[4*c+d];return x if x>=0 else hd
  def ds(a,c):
   i=abs(a%w-c%w);j=abs(a//w-c//w);return min(i,w-i)+min(j,h-j)if t else i+j
  def ok(c,d,r):m=o[c];return m!=g and(m<=bs or m>bs+ln or d>=ln+bs+1-m+r)
  def rm(c,cp,sg,r):
   for i in range(ln):
    if o[b[i]]!=g:o[b[i]]=bs+1+i
   o[hd]=g
   if not ok(c,1,r):return 0
   o[c]=sg;q[0]=c;n=1;k=0;d=1;e=1
   while k<n:
    if k==e:d+=1;e=n
    a=q[k];k+=1
    for m in range(4):
     x=nx(a,m)
     if o[x]!=sg and ok(x,d+1,r):
      o[x]=sg;q[n]=x;n+=1
      if n>cp:return cp
   return n
  r3=p['active_rules']['enemy_collision']
  if r3:
   for e in E:
    for c in e:o[c]=g
    if not t and e:
     for d in range(4):o[nx(e[0],d)]=g
  tw=p['turns_without_food'];st=p['starvation_turns'];hu=tw>800;tg=tl;bk=1<<30
  for f in F:
   d=ds(hd,f);e=min([ds(x[0],f)for x in E if x]or[1<<30])
   k=d+(800000 if r3 and e<=d+1 else 0 if hu else 8+2*(d-e)if e<d else 2 if e==d else 0)
   if k<bk:bk=k;tg=f
  cp=1 if tw>st-150 else len(b)+8 if tw>st-400 else len(b)*3//2+(140 if r3 else 100)
  r0=-1;s0=0;V=[AC.index(a)for a in p['valid_actions']];bm=V[0]
  for m in V:
   if r0>=0 and time.perf_counter()-t0>.008:break
   c=nx(hd,m);f=c in FS;s.n+=1;r=rm(c,cp,s.n,g0+f)
   u=min([8]+[ds(c,x[0])for x in E if x])if r3 else 0
   sc=(u<<21)+(f<<20)-(ds(c,tg)<<10)-(0 if hu else ds(c,tl))
   if r>r0 or r==r0 and sc>s0:r0=r;s0=sc;bm=m
  if r0<1:
   B=set(b).union(*E)
   for m in V:
    c=nx(hd,m)
    if c!=hd and c not in B:return AC[m]
  return AC[bm]
def create_agent():return A()
