r"""Draws the figures of the home page and of docs/getting-started.md.

Traced data comes from home.cpp. From the top of the repository, with rayx built in build/:

    g++ -std=c++20 -O2 -IIntern/rayx-lib/src -IExtern/glm Scripts/figures/home.cpp \
        -Lbuild/lib/release -lrayx -Wl,-rpath,$PWD/build/lib/release -o /tmp/home
    mkdir -p /tmp/data && /tmp/home /tmp/data
    python Scripts/figures/home.py /tmp/data
"""
import collections, csv, math, pathlib, sys
from figlib import *

DATA=pathlib.Path(sys.argv[1])

# the monochromator
rows=[list(map(float,r)) for r in csv.reader(open(DATA/'monochromator.csv'))]
S=.655; X=lambda z:14+z*S; Y=lambda y:118-y*S
f=F('home/monochromator',480,190,'a mirror, a grating and a slit that lets one of three photon energies pass on to the detector, traced with rayx')
paths=collections.defaultdict(list)
for p,o,e,y,z,dy,dz,t in rows: paths[int(p)].append((int(o),e,y,z,int(t)))
D=math.pi/180
def bar(y,z,ang,h,c='ink',w=4):
    f.line(X(z-h*math.cos(ang)),Y(y-h*math.sin(ang)),X(z+h*math.cos(ang)),Y(y+h*math.sin(ang)),c,w)
col={60:'b',100:'a',200:'c'}
for ps in paths.values():
    ps.sort()
    for (o,e,y,z,t),(o2,_,y2,z2,_) in zip(ps,ps[1:]): f.line(X(z),Y(y),X(z2),Y(y2),'mut' if o2<=2 else col[int(e)],1.1)
bar(0,200,12*D,38); bar(77.28,373.574,12*D,38)
e2=-6.48776*D; nz=e2+math.pi/2
c=(54.6818,572.293)
for sg in (1,-1):
    a=[(c[0]+sg*k*math.sin(nz),c[1]+sg*k*math.cos(nz)) for k in (5,42)]; f.line(X(a[0][1]),Y(a[0][0]),X(a[1][1]),Y(a[1][0]),'ink',4)
bar(42.2527,681.588,nz,30)
f.dot(X(0),Y(0),4.5,'ink')
f.text(X(0)-6,Y(0)+22,'source',sz=14); f.text(X(200),Y(0)+34,'mirror',a='middle',sz=14); f.text(X(373),Y(77)-24,'grating',a='middle',sz=14)
f.text(X(572),Y(54)+52,'slit',a='middle',sz=14); f.text(478,Y(42)+44,'detector',a='end',sz=14)
for k,(e,t) in enumerate(((60,'60 eV'),(100,'100 eV'),(200,'200 eV'))): f.line(150+k*88,178,170+k*88,178,col[e],2.5); f.text(176+k*88,183,t,sz=14)
o=(24,52); f.line(*o,o[0]+34,o[1],'mut',1.5,arrow=True); f.text(o[0]+40,o[1]+5,'z','mut'); f.line(*o,o[0],o[1]-34,'mut',1.5,arrow=True); f.text(o[0]+7,o[1]-28,'y','mut')
f.save()

# the first beamline
f=F('home/first-beamline',480,190,'side view of the first beamline: source, mirror, detector')
Z0,Y0=60,138; t=math.radians(9); L=190
mz=Z0+L; b=(math.cos(2*t),math.sin(2*t)); dz,dy=mz+L*b[0],Y0-L*b[1]
for k in (-1,0,1):
    a=.05*k; hz=mz+k*-14; hy=Y0-(hz-mz)*math.tan(t); f.line(Z0,Y0,hz,hy,'a',1.6)
    ex,ey=dz+k*13*math.sin(2*t)*-1,dy-k*13*math.cos(2*t)*1; f.line(hz,hy,ex,ey,'a',1.6)
f.line(mz-44*math.cos(t),Y0+44*math.sin(t),mz+44*math.cos(t),Y0-44*math.sin(t),'ink',5)
f.line(dz-34*math.sin(2*t)*1,dy-34*math.cos(2*t),dz+34*math.sin(2*t),dy+34*math.cos(2*t),'ink',5)
f.line(mz+30,Y0,mz+150,Y0,'mut',1.2,dash='4 4'); f.poly(arc(mz,Y0,112,0,18),'b',2); f.text(mz+118,Y0-12,'4°',sz=15)
f.dot(Z0,Y0,5,'ink'); f.text(Z0,Y0+26,'source',a='middle'); f.text(mz-6,Y0+36,'gold mirror, tilted by 2°',a='middle'); f.text(dz+2,dy-46,'detector',a='middle')
f.text((Z0+mz)/2-14,Y0-16,'1 m','mut',a='middle'); f.text(mz+78,Y0-52,'1 m','mut',a='middle')
o=(24,60); f.line(*o,o[0]+34,o[1],'mut',1.5,arrow=True); f.text(o[0]+40,o[1]+5,'z','mut'); f.line(*o,o[0],o[1]-34,'mut',1.5,arrow=True); f.text(o[0]+7,o[1]-28,'y','mut')
f.text(470,184,'angles not to scale','mut',a='end',sz=13)
f.save()
