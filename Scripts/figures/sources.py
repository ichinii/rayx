r"""Draws the figures of docs/sources/.

Traced data comes from sources.cpp. From the top of the repository, with rayx built in build/:

    g++ -std=c++20 -O2 -IIntern/rayx-lib/src -IExtern/glm Scripts/figures/sources.cpp \
        -Lbuild/lib/release -lrayx -Wl,-rpath,$PWD/build/lib/release -o /tmp/sources
    mkdir -p /tmp/data && /tmp/sources /tmp/data
    python Scripts/figures/sources.py /tmp/data
"""
import math, pathlib, sys
import numpy as np
from figlib import *

DATA=pathlib.Path(sys.argv[1])

# 1 frame, in 3d: the camera looks at the source from its front, right and above
f=F('sources/frame',480,240,'a right-handed frame, x to the right, y up, z towards you; phi turns a ray towards +x, psi towards -y')
def axes3(o,L):
    for v,n,dx,dy in (((1,0,0),'x',8,6),((0,1,0),'y',9,4),((0,0,1),'z',-14,12)):
        p=pr(o,mul(v,L[n])); f.line(*o,*p,'ink',1.8,arrow=True); f.text(p[0]+dx,p[1]+dy,n,'ink',b=True)
o=(118,118); f.text(10,18,'rays travel along z','mut')
for x in (-22,0,22):
    for y in (-22,0,22):
        if x or y: f.line(*pr(o,(x,y,0)),*pr(o,(x,y,118)),'a',1.6,arrow=True)
f.poly([pr(o,p) for p in ((-32,-32,0),(32,-32,0),(32,32,0),(-32,32,0))],'mut',1.2,close=True)
axes3(o,dict(x=100,y=82,z=152)); f.dot(*o,4,'ink')
o=(340,96); f.text(250,18,'angles of a ray','mut')
ph,ps=math.radians(68),math.radians(32); L=172
axes3(o,dict(x=112,y=68,z=138))
flat=mul(dirn(ph,0),L*math.cos(ps)); ray=mul(dirn(ph,ps),L)
f.poly([o,pr(o,flat),pr(o,ray)],'mut',1.2,dash='4 4')
f.poly([pr(o,mul(dirn(ph*k/30,0),62)) for k in range(31)],'b',2.4)
f.poly([pr(o,mul(dirn(ph,ps*k/30),112)) for k in range(31)],'c',2.4)
f.line(*o,*pr(o,ray),'a',2.6,arrow=True)
q=pr(o,mul(dirn(ph*.5,0),76)); f.text(q[0]-2,q[1]+12,'φ','ink','middle',17)
q=pr(o,mul(dirn(ph,ps*.5),124)); f.text(q[0]+22,q[1]+6,'ψ','ink','start',17)
f.dot(*o,4,'ink')
f.save()

# 2 random against grid
d=np.loadtxt(DATA/'spots.csv',delimiter=',')
f=F('sources/random-grid',480,285,'400 rays on a detector: random from a PointSource, a regular grid from a ProductSource')
for k,(ox,t,s,c) in enumerate(((36,'PointSource','random','a'),(262,'ProductSource','grid','b'))):
    f.text(ox,18,t,'ink',b=True); f.text(ox,37,s,'mut'); S=190; X=ox; Y=48
    f.add(f'<rect x="{X}" y="{Y}" width="{S}" height="{S}" fill="none" stroke="{{grid}}"/>')
    for _,x,y in d[d[:,0]==k]: f.dot(X+S/2+x*S*0.92,Y+S/2-y*S*0.92,2.1,c)
    for v in (-.5,0,.5): f.text(X+S/2+v*S*0.92,Y+S+18,f'{v:g}'.replace('-','−'),'mut','middle',13)
    f.text(X+S/2,Y+S+36,'x [mm]','mut','middle',13)
    if k==0:
        f.text(X-6,Y+S/2-46,'y','mut','end',13)
        for v in (-.5,0,.5): f.text(X-5,Y+S/2-v*S*0.92+4,f'{v:g}'.replace('-','−'),'mut','end',13)
f.save()

# 3 distributions
d=np.loadtxt(DATA/'dists.csv',delimiter=',')
f=F('sources/distributions',480,342,'histograms of values drawn from each distribution')
names=['Uniform','Gaussian','WeightedValues','WeightedValues, smooth']
for k in range(4):
    ox=12+(k%2)*240; oy=14+(k//2)*177; W=212; H=95; base=oy+20+H
    v=d[d[:,0]==k][:,1]; sx=lambda x: ox+W/2+x*W/2/1.7
    f.text(ox,oy+4,names[k],'ink',b=True)
    if k==2:
        u,n=np.unique(v,return_counts=True)
        for a,b in zip(u,n/n.max()): f.add(f'<rect x="{sx(a)-3:.1f}" y="{base-b*H*.85:.1f}" width="6" height="{b*H*.85:.1f}" fill="{{a}}"/>')
    else:
        h,e=np.histogram(v,bins=34,range=(-1.7,1.7)); w=W/34
        m=h.max() if k!=0 else h.max()*1.25
        for q,z in zip(h,e): 
            if q: f.add(f'<rect x="{sx(z)+.4:.1f}" y="{base-q/m*H*.85:.1f}" width="{w-.8:.1f}" height="{q/m*H*.85:.1f}" fill="{{a}}"/>')
    f.line(ox,base,ox+W,base,'mut',1)
    if k==0:
        f.line(sx(-1),base+14,sx(1),base+14,'mut',1.2,arrow=True); f.line(sx(1),base+14,sx(-1),base+14,'mut',1.2,arrow=True); f.text(sx(0),base+31,'width','mut','middle',14)
    elif k==1:
        f.line(sx(0),base+14,sx(.5),base+14,'mut',1.2,arrow=True); f.line(sx(0),base+8,sx(0),base+20,'mut',1.2); f.text(sx(0),base+34,'mean','mut','end',14); f.text(sx(.55),base+19,'std. deviation','mut','start',14)
    else:
        for x,t in ((-1,'v₀'),(0,'v₁'),(.5,'v₂'),(1,'v₃')): f.line(sx(x),base,sx(x),base+5,'mut',1); f.text(sx(x),base+20,t,'mut','middle',14)
f.save()

# 4 waves
f=F('sources/waves',480,185,'spherical, plane and converging wave')
def lab(ox,a,b): f.text(ox+75,155,a,'ink','middle',b=True); f.text(ox+75,175,b,'mut','middle',13)
cy=75
ox=5; 
for a in (-24,-12,0,12,24): f.line(ox+10,cy,ox+10+138*math.cos(math.radians(a)),cy-138*math.sin(math.radians(a)),'a',1.6,arrow=True)
for r in (45,75,105): f.poly(arc(ox+10,cy,r,-28,28),'b',2)
f.dot(ox+10,cy,4,'ink'); lab(ox,'spherical','fixed origin')
ox=165
for y in (-50,-25,0,25,50): f.line(ox+10,cy+y,ox+145,cy+y,'a',1.6,arrow=True); f.dot(ox+10,cy+y,3,'ink')
for x in (45,75,105): f.line(ox+x,cy-58,ox+x,cy+58,'b',2)
lab(ox,'plane','angles 0')
ox=325; c=ox+118
for a in (-24,-12,0,12,24):
    x,y=c-105*math.cos(math.radians(a)),cy+105*math.sin(math.radians(a)); f.line(x,y,c+32*math.cos(math.radians(a)),cy-32*math.sin(math.radians(a)),'a',1.6,arrow=True); f.dot(x,y,3,'ink')
for r in (85,60,35): f.poly(arc(c,cy,r,152,208),'b',2)
f.dot(c,cy,4,'ink'); lab(ox,'converging','negative shift')
f.save()

# 5 product order
f=F('sources/product-order',480,250,'nine rays from two independent distributions, three rays from two coupled ones')
for k,(ox,t,s) in enumerate(((50,'independent','3 × 3 = 9 rays'),(290,'coupled','3 rays'))):
    f.text(ox-10,18,t,'ink',b=True); f.text(ox-10,37,s,'mut'); st=62; X=lambda i: ox+18+i*st; Y=lambda j: 188-j*st
    f.line(ox-10,212,ox+165,212,'mut',1.2,arrow=True); f.text(ox+160,232,'x','mut','middle'); f.line(ox-10,212,ox-10,48,'mut',1.2,arrow=True); f.text(ox-22,62,'φ','mut','middle')
    pts=[(i,j,i+3*j) for j in range(3) for i in range(3)] if k==0 else [(i,i,i) for i in range(3)]
    f.poly([(X(i),Y(j)) for i,j,_ in pts],'grid',2)
    for i,j,n in pts: f.dot(X(i),Y(j),14,'b'); f.add(f'<text x="{X(i)}" y="{Y(j)+5.5}" font-size="16" font-weight="600" text-anchor="middle" fill="#14161a">{n}</text>')
f.save()

# 6 undulator
L=3; E=np.linspace(100,2000,120); lam=1239.84198/E*1e-9
S=[(np.sqrt(2*lam*L)/(2*np.pi)*1e6,3/(4*np.pi)*np.sqrt(lam*L)*1e6),(np.sqrt(lam/2/L)*1e6,.53*np.sqrt(lam/L)*1e6)]
f=F('sources/undulator-sigma',480,262,'size and divergence of the radiation of a 3 m undulator against the photon energy')
f.line(14,14,36,14,'a',2.5); f.text(42,19,'Standard'); f.line(130,14,152,14,'b',2.5); f.text(158,19,'Accurate')
for k,(ox,t) in enumerate(((36,'size σ [µm]'),(282,'divergence σ′ [µrad]'))):
    W,H=190,150; y0=218; f.text(ox-22,48,t,'ink',b=True); mx=[50,50][k]
    for v in range(0,mx+1,10):
        y=y0-v/mx*H; f.line(ox,y,ox+W,y,'grid' if v else 'mut',1); f.text(ox-6,y+4,str(v),'mut','end',13) if v%20==0 else None
    for v in (500,1000,2000): f.text(ox+v/2000*W-(8 if v==2000 else 0),y0+18,str(v),'mut','middle',13)
    f.text(ox+W/2,y0+37,'photon energy [eV]','mut','middle',13)
    for s,c in zip(S[k],'ab'): f.poly([(ox+e/2000*W,y0-v/mx*H) for e,v in zip(E,s) if v<=mx],c,2.2)
f.save()

# 7 dipole geometry, from above: x to the right, z down the page
f=F('sources/dipole-geometry',480,300,'seen from above, the arc bends towards -x for clockwise and towards +x for counterclockwise electrons, rays leave along its tangent')
for ox,t,sg in ((0,'Clockwise',-1),(240,'Counterclockwise',1)):
    f.text(ox+10,18,t,'ink',b=True); f.text(ox+10,37,'bends towards '+('−x' if sg<0 else '+x'),'mut')
    x0,y0=ox+(130 if sg<0 else 100),140; R=170
    P=lambda ph: (x0+sg*R*(1-math.cos(ph)), y0+sg*R*math.sin(ph))
    f.line(x0,y0,x0,284,'mut',1.2,dash='4 4'); f.text(x0+8,284,'z','ink',b=True)
    f.line(x0,y0,x0+62,y0,'mut',1.5,arrow=True); f.text(x0+68,y0+5,'x','ink',b=True)
    q=[P(math.radians(a)*sg) for a in np.linspace(-27,29,40)]
    f.poly(q,'ink',2.5); f.line(*q[-3],*q[-1],'ink',2.5,arrow=True); f.text(q[0][0]+(-14 if sg<0 else 14),q[0][1]+4,'e⁻','ink','middle')
    for a in (-15,0,15):
        ph=math.radians(a); p=P(ph); f.line(p[0],p[1],p[0]+92*math.sin(ph),p[1]+92*math.cos(ph),'a',2,arrow=True); f.dot(*p,3.5,'ink')
f.save()

# 8 dipole psi
d=np.loadtxt(DATA/'dipole.csv',delimiter=',')
f=F('sources/dipole-psi',480,470,'vertical angles are narrower at high photon energy, the light is linear in the orbit plane and circular far off it')
ox,W,H=40,425,150; sx=lambda p: ox+W/2+p*W/2/1.25; y0=195
f.text(10,18,'rays per angle','ink',b=True)
for i,(y,c,t) in enumerate(((.1,'a','0.1 E_c'),(1.,'b','E_c'),(4.,'c','4 E_c'))):
    x=ox+80+i*112+40; f.line(x,14,x+22,14,c,2.5); f.text(x+28,19,t)
    v=d[(d[:,0]==0)|(d[:,0]==1)|(d[:,0]==2)]; v=v[v[:,1]==y][:,2]; h,e=np.histogram(v,bins=62,range=(-1.24,1.24),density=True); m=0.5*(e[1:]+e[:-1])
    f.poly([(sx(a),y0-b/4.9*H) for a,b in zip(m,h)],c,2.2)
def ax(y,lab=True):
    f.line(ox,y,ox+W,y,'mut',1)
    for p in (-1,-.5,0,.5,1): f.line(sx(p),y,sx(p),y+5,'mut',1); f.text(sx(p),y+20,f'{p:g}'.replace('-','−'),'mut','middle',13)
ax(y0); f.text(sx(0),y0+38,'ψ [mrad]','mut','middle',13); f.text(sx(-1),y0-12,'up','mut','middle',13); f.text(sx(1),y0-12,'down','mut','middle',13)
f.text(10,262,'circular polarization V / I at E_c','ink',b=True); f.line(ox,284,ox+22,284,'a',2.5); f.text(ox+28,289,'Clockwise'); f.line(ox+130,284,ox+152,284,'b',2.5); f.text(ox+158,289,'Counterclockwise')
yc=365; h2=55
for v in (-1,0,1): f.line(ox,yc-v*h2,ox+W,yc-v*h2,'grid',1); f.text(ox-6,yc-v*h2+4,f'{v}'.replace('-','−'),'mut','end',13)
for k,c in ((1,'a'),(4,'b')):
    q=d[d[:,0]==k]; e=np.linspace(-.9,.9,61); idx=np.digitize(q[:,2],e)
    pts=[(sx(.5*(e[j-1]+e[j])),yc-q[idx==j][:,3].mean()*h2) for j in range(1,61) if (idx==j).sum()>5]; f.poly(pts,c,2.2)
ax(yc+h2+8); f.text(sx(0),yc+h2+46,'ψ [mrad]','mut','middle',13)
f.save()
