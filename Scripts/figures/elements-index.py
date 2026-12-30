"""The figures of docs/elements/index.md: elements/index-frame and elements/index-front.

Sketches, no traced data.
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


def front():
    """side views in the yz plane, z to the right and y up. Angles of the circles in degrees, from +z towards +y"""
    f=F('elements/index-front',480,262,'side views: a whole ball reflects rays from every direction and absorbs one from inside; the upper half of a ball and a hollow half ball reflect from above and absorb from below')
    R,cy=46,132
    def at(cx,r,a): return cx+r*math.cos(math.radians(a)),cy-r*math.sin(math.radians(a))
    def reflect(cx,a,i,L=40,inside=False):
        """a ray that is reflected at the angle a of the circle, at i degrees to its normal"""
        x,y=at(cx,R,a); n=a+180 if inside else a
        p,q=[(x+L*math.cos(math.radians(n+k)),y-L*math.sin(math.radians(n+k))) for k in (i,-i)]
        f.line(*p,x,y,'a',2.2); f.line(x,y,*q,'a',2.2,arrow=True)
    def absorb(x1,y1,x2,y2):
        f.line(x1,y1,x2,y2,'b',2.2); f.line(x2-5,y2-5,x2+5,y2+5,'b',2.4); f.line(x2-5,y2+5,x2+5,y2-5,'b',2.4)
    def origin(x,y): f.dot(x,y,3.5,'ink')
    def title(cx,t,u): f.text(cx,18,t,'ink','middle',15,b=True); f.text(cx,36,u,'mut','middle',13)

    cx=84; title(cx,'convex','UnlimitedArea')
    f.poly(arc(cx,cy,R,0,360),'ink',2.4,close=True,fill='{grid}')
    for a in (68,158,248,338): reflect(cx,a,28,36)
    absorb(cx-14,cy+10,*at(cx,R,25)); origin(cx,cy-R)

    cx=242; title(cx,'convex','with an area')
    f.poly(arc(cx,cy,R,180,360),'mut',1.3,dash='4 4'); f.poly(arc(cx,cy,R,0,180),'ink',2.4)
    reflect(cx,60,28); absorb(cx-14,cy+R+38,*at(cx,R,108)); origin(cx,cy-R)

    cx=400; title(cx,'concave','with or without an area')
    f.poly(arc(cx,cy,R,0,180),'mut',1.3,dash='4 4'); f.poly(arc(cx,cy,R,180,360),'ink',2.4)
    reflect(cx,-62,24,112,inside=True); absorb(cx-34,cy+R+38,*at(cx,R,250)); origin(cx,cy+R)

    y=250
    f.line(20,y-5,44,y-5,'a',2.2,arrow=True); f.text(50,y,'from the front: reflected','ink',sz=13)
    f.line(212,y-5,230,y-5,'b',2.2); f.line(228,y-10,238,y,'b',2.4); f.line(228,y,238,y-10,'b',2.4); f.text(246,y,'from behind: absorbed','ink',sz=13)
    f.dot(400,y-5,3.5,'ink'); f.text(410,y,'origin','ink',sz=13)
    f.save()


frame()
front()
