"""The figures of docs/elements/curvatures.md: elements/curvatures-shapes and elements/curvatures-conics.

The shapes are sketches with exaggerated curvature. The profiles of the ellipsoid, the paraboloid and the hyperboloids
are computed from their focal property, the rays drawn through the foci. No traced data.
"""
from figlib import *

def patches():
    f=F('elements/curvatures-shapes',480,400,'surface patches, curvature exaggerated: cylinder bent along z, cylinder bent along x, cone, sphere, toroid, convex toroid')
    X,Z=48,62
    def patch(o,y,n,sub):
        N=6; q=[]
        for i in range(N):
            for k in range(N):
                x0,x1=[X*(2*(i+d)/N-1) for d in (0,1)]; z0,z1=[Z*(2*(k+d)/N-1) for d in (0,1)]
                q.append(((x0+x1)*math.sin(YAW)+(z0+z1)*math.cos(YAW),[(x0,z0),(x1,z0),(x1,z1),(x0,z1)]))
        for _,p in sorted(q): f.poly([pr(o,(x,y(x,z),z)) for x,z in p],'a',1,close=True,fill='{grid}')
        f.text(o[0],o[1]-88,n,'ink','middle',14,b=True); f.text(o[0],o[1]-71,sub,'mut','middle',13)
    c=[(78,106),(240,106),(402,106),(78,262),(240,262),(402,262)]
    patch(c[0],lambda x,z:z*z/200,'Cylinder','Meridional')
    patch(c[1],lambda x,z:x*x/95,'Cylinder','Sagittal')
    patch(c[2],lambda x,z:x*x/125/(1-.55*z/Z),'Cone','narrower downstream')
    patch(c[3],lambda x,z:(x*x+z*z)/200,'Sphere','one radius')
    patch(c[4],lambda x,z:x*x/95+z*z/400,'Toroid','Concave')
    patch(c[5],lambda x,z:-x*x/95-z*z/400,'Toroid','Convex')
    o=(66,350); axes(f,o,(42,28,42))
    f.text(150,350,'bent along z: meridional, in the plane of incidence','mut',sz=14); f.text(150,372,'bent along x: sagittal, across it','mut',sz=14)
    f.save()


def conics():
    f=F('elements/curvatures-conics',480,520,'an ellipsoid images one focus onto the other; a paraboloid turns rays from its focus into a parallel beam; a hyperboloid moves the focus of a converging beam, or the point a beam seems to come from')
    # local frame of the mirror, side view: z to the right, y up; the source at (-p cos, p sin)
    def draw(cx,cy,surf,p,q,th,title,sub,outpar):
        f.text(cx,18,title,'ink','middle',15,b=True); f.text(cx,37,sub,'mut','middle',13)
        T=lambda z,y:(cx+z,cy-y)
        zs=[-66+132*k/40 for k in range(41)]
        f.poly([T(z,surf(z)) for z in zs],'ink',3)
        F1=(-p*math.cos(th),p*math.sin(th)); F2=(q*math.cos(th),q*math.sin(th))
        for z in (-52,-26,0,26,52):
            y=surf(z); f.line(*T(*F1),*T(z,y),'a',1.5)
            if outpar:
                L=(100-z)/math.cos(th); f.line(*T(z,y),*T(100,y+L*math.sin(th)),'a',1.5,arrow=True)
            else: f.line(*T(z,y),*T(*F2),'a',1.5)
        f.dot(*T(*F1),4,'b'); return T(*F1),T(*F2)
    from math import sin,cos,sqrt
    def root(fn):  # smallest surface height above z by bisection
        def s(z):
            lo,hi=-30.0,60.0
            for _ in range(60):
                m=(lo+hi)/2
                if fn(z,m)>0: lo=m
                else: hi=m
            return (lo+hi)/2
        return s
    th=math.radians(42); p,q=125,105
    def el(z,y): return math.hypot(z+p*cos(th),y-p*sin(th))+math.hypot(z-q*cos(th),y-q*sin(th))-(p+q)
    A,B=draw(122,190,root(el),p,q,th,'Ellipsoid','focus to focus',False)
    f.dot(*B,4,'b'); f.text(A[0]-4,A[1]-10,'source','b','middle',14); f.text(B[0]+4,B[1]-10,'image','b','middle',14)
    f.text(34,152,'p','mut',i=True); f.text(194,152,'q','mut',i=True)
    r=125; ax=(cos(th),sin(th))
    def pa(z,y):  # distance to the focus minus distance to the directrix; path length to a plane across the axis is constant
        return math.hypot(z+r*cos(th),y-r*sin(th))-(z*ax[0]+y*ax[1])-r
    A,B=draw(362,190,root(pa),r,0,th,'Paraboloid','focus to parallel beam',True)
    f.text(A[0]-4,A[1]-10,'source','b','middle',14); f.text(274,152,'r','mut',i=True)
    def virtual(cx,cy,p,q,sub):
        """a hyperboloid with one virtual arm < 0, drawn dashed beyond the mirror"""
        f.text(cx,268,'Hyperboloid','ink','middle',15,b=True); f.text(cx,287,sub,'mut','middle',13)
        T=lambda z,y:(cx+z,cy-y)
        c1,k,s1=p*q/(p+q),(q-p)/(q+p),sin(th)
        def surf(z):  # x^2 + y^2 + z^2 - (z cos + y k sin)^2 - 4 f sin y = 0, the root next to 0
            a,b,c=1-(k*s1)**2,-2*z*k*s1*cos(th)-4*c1*s1,z*z*s1*s1
            return 2*c/(-b+math.copysign(sqrt(b*b-4*a*c),-b))
        f.poly([T(z,surf(z)) for z in [-50+100*i/40 for i in range(41)]],'ink',3)
        S,I=(-p*cos(th),p*sin(th)),(q*cos(th),q*sin(th))
        for z in (-38,-19,0,19,38):
            m=(z,surf(z)); toS=math.hypot(S[0]-m[0],S[1]-m[1]); toI=math.hypot(I[0]-m[0],I[1]-m[1])
            if p<0:
                f.line(*T(m[0]-78*(S[0]-m[0])/toS,m[1]-78*(S[1]-m[1])/toS),*T(*m),'a',1.5); f.line(*T(*m),*T(*S),'mut',1,dash='3 4'); f.line(*T(*m),*T(*I),'a',1.5)
            else:
                f.line(*T(*S),*T(*m),'a',1.5); f.line(*T(*m),*T(*I),'mut',1,dash='3 4'); f.line(*T(*m),*T(m[0]-78*(I[0]-m[0])/toI,m[1]-78*(I[1]-m[1])/toI),'a',1.5,arrow=True)
        f.dot(*T(*S),4,'b'); f.dot(*T(*I),4,'b'); return T(*S),T(*I)
    A,B=virtual(110,404,-145,85,'virtual source')
    f.text(A[0]-8,A[1]+4,'source','b','end',14); f.text(B[0]+2,B[1]-10,'image','b','middle',14)
    A,B=virtual(372,404,85,-145,'virtual image')
    f.text(A[0]-4,A[1]-10,'source','b','middle',14); f.text(B[0]+8,B[1]+4,'image','b',sz=14)
    for o in ((14,238),(254,238)):
        f.line(*o,o[0]+34,o[1],'ink',1.4,arrow=True); f.line(*o,o[0],o[1]-34,'ink',1.4,arrow=True); f.text(o[0]+39,o[1]+5,'z','ink',sz=14,b=True); f.text(o[0]+6,o[1]-28,'y','ink',sz=14,b=True)
    f.save()


patches()
conics()
