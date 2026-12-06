import time
D='UP','DOWN','LEFT','RIGHT'
DX=0,0,-1,1
DY=-1,1,0,0
class A:
 def __init__(s):s.n={}
 def decide_action(s,p):
  t0=time.perf_counter();S=p['block_size'];w=p['width']//S;h=p['height']//S;r=p['active_rules'];t=r['toroidal_world'];n=s.n
  C=lambda z:z[1]//S*w+z[0]//S
  def nb(c):
   o=c*2+t
   if o not in n:
    x=c%w;y=c//w;n[o]=tuple((y+j)%h*w+(x+i)%w if t else(y+j)*w+x+i if 0<=x+i<w and 0<=y+j<h else-1 for i,j in zip(DX,DY))
   return n[o]
  def ds(a,c):
   i=abs(a%w-c%w);j=abs(a//w-c//w)
   return min(i,w-i)+min(j,h-j)if t else i+j
  b=[C(z)for z in p['my_body']];hd=b[0];tl=b[-1];v=p['my_score'];ln=len(b)if v>98 else 0
  g0=p['previous_reward']==15;T={}
  for i in range(ln-1,-1,-1):T[b[i]]=i
  el=v>298 or r['enemy_collision'];X=set();H=[]
  for e in p['enemies']:
   q=C(e['head']);H+=[q]
   if el:X.update(map(C,e['body']));X.update(nb(q))
  F=set(map(C,p['foods']));tg=tl;bk=1<<60
  for f in F:
   d=ds(hd,f);e=min([ds(q,f)for q in H]or[1<<30])
   k=d+(800000 if el and e<8 else 8+2*(d-e)if e<d else 2 if e==d else 0)
   if k<bk:bk=k;tg=f
  L=len(b);cap=L*2+100 if 199<v<300 else L*3//2+120;tw=p['turns_without_food'];hu=tw>800;sv=tw>p['starvation_turns']-150;md=p['my_direction']
  V=p['valid_actions'];best=V[0];K=None;N=nb(hd)
  for m in V:
   if K and time.perf_counter()-t0>.008:break
   c=N[D.index(m)];f=c in F;g=g0+f;r=cap
   if ln:
    r=0
    if c>=0 and not(c in X or c in T and ln-T[c]+g>1):
     U={c};Q=[c];d=1
     while Q and len(U)<=cap:
      d+=1;M=[]
      for a in Q:
       for z in nb(a):
        if z>=0 and z not in U and not(z in X or z in T and d<ln-T[z]+g):U.add(z);M.append(z)
      Q=M
     r=min(len(U),cap)
   c=hd if c<0 else c
   a=((r>0 if sv else 2*r>=ln)if hu else r,f and not hu,-ds(c,tg),0 if hu else-ds(c,tl),-(m!=md))
   if K is None or a>K:K=a;best=m
  return best
def create_agent():return A()
