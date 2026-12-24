"""The figures of docs/elements/slope-errors.md: elements/slope-errors-tilt and elements/slope-errors-spot.

slope-errors-spot plots traced rays from slope-errors.csv, next to this script. To trace them again, compile slope-errors.cpp
against rayx::lib and write its output there:
    slope-errors > Scripts/figures/slope-errors.csv
"""
from figlib import *

def tilt():
    f=F('elements/slope-errors-tilt',480,215,'the sagittal slope error tilts the normal about local z, towards +x and -x; the meridional one about local x, towards +z and -z')
    w,h=44,70
    for ox,title,sub,ax in ((112,'saggitalRms','tilts about z',0),(352,'meridionalRms','tilts about x',2)):
        o=(ox,142); f.text(ox,18,title,'ink','middle',15,b=True); f.text(ox,37,sub,'mut','middle',14)
        f.poly([pr(o,p) for p in ((-w,0,-h),(w,0,-h),(w,0,h),(-w,0,h))],'mut',1.2,close=True,fill='{grid}')
        axes(f,o,(88,96,112))
        for t in (-24,-12,12,24):
            a=math.radians(t); v=[0,68*math.cos(a),0]; v[ax]=68*math.sin(a); f.line(*o,*pr(o,v),'b',1.8 if abs(t)==12 else 1.2,arrow=True)
        f.dot(*o,3.5,'ink')
    f.save()


def spot():
    rows=[l.split(',') for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'slope-errors.csv'))]
    f=F('elements/slope-errors-spot',480,262,'reflected directions of a pencil beam at 100 mrad: a meridional error of 10 arcsec spreads them by 20 arcsec rms vertically, a sagittal one by 2 arcsec horizontally')
    k=1.25; cy=136
    for n,(cx,t,u) in enumerate(((98,'meridional 10″','rms 20″ vertical'),(254,'sagittal 10″','rms 2″ horizontal'),(410,'both 10″',''))):
        f.text(cx,18,t,'ink','middle',14,b=True); f.text(cx,37,u,'mut','middle',13)
        R=62*k
        for v in (-50,0,50):
            f.line(cx-R*.88,cy-v*k,cx+R*.88,cy-v*k,'grid',1); f.line(cx+v*k,cy-R*1.1,cx+v*k,cy+R*1.1,'grid',1)
            f.text(cx+v*k,cy+R*1.1+16,f'{v}'.replace('-','−'),'mut','middle',13)
            if n==0: f.text(cx-R*.88-3,cy-v*k+4,f'{v}'.replace('-','−'),'mut','end',13)
        for r in rows:
            if int(r[0])==n:
                x,y=float(r[1]),float(r[2])
                if abs(y)<67: f.add(f'<circle cx="{cx-x*k:.1f}" cy="{cy-y*k:.1f}" r="1.5" fill="{{a}}" fill-opacity="0.55"/>')
    f.text(254,256,'deviation in arcsec, horizontal and vertical','mut','middle',13)
    f.save()


tilt()
spot()
