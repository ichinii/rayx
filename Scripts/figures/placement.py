"""The figures of docs/guide/placement.md: guide/placement-columns and guide/placement-toward.

Sketches, no traced data.
"""
from figlib import *

def add(*v): return tuple(sum(c) for c in zip(*v))


def columns():
    f=F('guide/placement-columns',480,270,'an element in the global frame: its local x, y, z axes are the first three columns of globalTransform, its position the fourth')
    G=(352,86); axes(f,G,(92,66,60),('x','y','')); p=pr(G,(0,0,60)); f.text(p[0]+4,p[1]+18,'z','ink',b=True); f.dot(*G,4,'ink'); f.text(G[0]-12,G[1]-62,'global','mut','end')
    th=math.radians(7); E=(0,0,250); c,s=math.cos(th),math.sin(th)
    X,Y,Z=(1,0,0),(0,c,-s),(0,s,c); o=pr(G,E)
    P=lambda a,b,d: pr(G,add(E,mul(X,a),mul(Y,b),mul(Z,d)))
    f.line(*G,*o,'mut',1.4,dash='5 4')
    f.poly([P(-42,0,-62),P(42,0,-62),P(42,0,62),P(-42,0,62)],'mut',1.2,close=True,fill='{grid}')
    for v,n,cn,L,dx,dy,an in ((X,'x','column 0',92,8,6,'start'),(Y,'y','column 1',88,-8,0,'end'),(Z,'z','column 2',118,-6,20,'middle')):
        p=pr(G,add(E,mul(v,L))); f.line(*o,*p,'a',2.2,arrow=True); f.text(p[0]+dx,p[1]+dy,cn,'a',an,14,b=True)
    f.dot(*o,4.5,'b'); f.text(o[0]+4,o[1]+62,'column 3: position','b','start',14,b=True); f.line(o[0]+22,o[1]+48,o[0]+3,o[1]+8,'b',1.2)
    f.save()


def toward():
    f=F('guide/placement-toward',480,250,'side view: the beam arrives along direction, the mirror is tilted by the grazing angle and deflects it by twice that angle towards toward')
    o=(190,190); th=math.radians(20); R=lambda a,L:(o[0]+L*math.cos(a),o[1]-L*math.sin(a))
    f.line(*R(th,-85),*R(th,85),'ink',4)
    f.line(30,190,*o,'a',2.4,arrow=True); f.line(*o,*R(2*th,210),'a',2.4,arrow=True)
    f.line(*o,430,190,'mut',1.2,dash='5 4')
    f.line(*o,*R(th+math.pi/2,120),'ink',1.8,arrow=True); q=R(th+math.pi/2,120); f.text(q[0]-8,q[1]+6,'normal, local y','ink','end')
    f.line(*o,o[0],62,'c',2,arrow=True); f.text(o[0]+8,68,'toward','c',b=True)
    f.text(34,180,'direction','a',b=True); q=R(2*th,210); f.text(q[0]+6,q[1]-6,'outgoing','a','middle',b=True)
    f.poly(arc(*o,112,0,20),'b',2); q=R(th/2,124); f.text(q[0],q[1]+5,'θ','b')
    f.poly(arc(*o,150,0,40),'b',2); q=R(th*1.15,160); f.text(q[0],q[1]+5,'2θ','b')
    q=R(th,-85); f.text(q[0]-6,q[1]+22,'mirror','ink','start'); f.dot(*o,4,'ink'); f.text(o[0]+6,o[1]+22,'position','ink')
    f.save()


columns()
toward()
