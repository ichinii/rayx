"""The figure of docs/elements/index.md: elements/index-frame.

A sketch, no traced data.
"""
from figlib import *

def frame():
    f=F('elements/index-frame',480,250,'the local frame of an element: the surface in the xz plane, the normal along y, a ray arriving at grazing angle theta and leaving at theta')
    o=(226,146); w,h=62,130
    c=[pr(o,p) for p in ((-w,0,-h),(w,0,-h),(w,0,h),(-w,0,h))]
    f.poly(c,'mut',1.2,close=True,fill='{grid}')
    axes(f,o,(150,118,190))
    th=math.radians(28); L=150
    a=pr(o,(0,L*math.sin(th),-L*math.cos(th))); b=pr(o,(0,(L+25)*math.sin(th),(L+25)*math.cos(th)))
    f.line(*o,*pr(o,(0,0,-150)),'mut',1.2,dash='4 4')
    for s in (1,-1):
        f.poly([pr(o,(0,70*math.sin(t*th/12),s*70*math.cos(t*th/12))) for t in range(13)],'b',2)
    f.line(*a,*o,'a',2.4,arrow=True); f.line(*o,*b,'a',2.4,arrow=True)
    p=pr(o,(0,95*math.sin(th/2),-95*math.cos(th/2))); f.text(p[0]-3,p[1]+5,'θ','b')
    p=pr(o,(0,92*math.sin(th/2),92*math.cos(th/2))); f.text(p[0]-7,p[1]+5,'θ','b')
    f.text(a[0]+8,a[1]+8,'ray in','a'); f.text(b[0]-10,b[1]-10,'ray out','a','middle')
    f.dot(*o,4,'ink'); q=pr(o,(0,118,0)); f.text(q[0]-10,q[1]+8,'normal','mut','end')
    p=pr(o,(w,0,h)); f.text(p[0]+6,p[1]+14,'area','mut')
    f.save()


frame()
