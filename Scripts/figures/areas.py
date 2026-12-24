"""The figure of docs/elements/areas.md: elements/areas-shapes.

A sketch, no traced data.
"""
from figlib import *

def areas():
    f=F('elements/areas-shapes',480,300,'the three limited areas, seen from +y: rectangle, ellipse, and trapezoid with its topWidth at -z')
    cy=165; H=62
    def dim(x1,y1,x2,y2,t,tx,ty,a='middle'):
        f.line(x1*.9+x2*.1,y1*.9+y2*.1,x1*.1+x2*.9,y1*.1+y2*.9,'mut',1.1); f.line((x1+x2)/2,(y1+y2)/2,x1,y1,'mut',1.1,arrow=True); f.line((x1+x2)/2,(y1+y2)/2,x2,y2,'mut',1.1,arrow=True); f.text(tx,ty,t,'ink',a,13)
    def ax(cx):
        f.line(cx,cy,cx+68,cy,'ink',1.4,arrow=True); f.line(cx,cy,cx,cy+94,'ink',1.4,arrow=True); f.dot(cx,cy,3,'ink')
        f.text(cx+66,cy-7,'x','ink','middle',14,b=True); f.text(cx+7,cy+94,'z','ink',sz=14,b=True)
    for cx,n in ((78,'RectArea'),(238,'EllipseArea'),(402,'TrapezoidArea')): f.text(cx,18,n,'ink','middle',15,b=True)
    f.poly([(78-46,cy-H),(78+46,cy-H),(78+46,cy+H),(78-46,cy+H)],'a',2,close=True,fill='{grid}'); ax(78)
    dim(32,cy-H-12,124,cy-H-12,'width',78,cy-H-20); dim(18,cy-H,18,cy+H,'height',28,cy+H+20,'middle')
    f.poly([(238+46*math.cos(t/30*math.pi),cy+H*math.sin(t/30*math.pi)) for t in range(60)],'a',2,close=True,fill='{grid}'); ax(238)
    dim(192,cy-H-12,284,cy-H-12,'horizontal-',238,cy-H-36); f.text(238,cy-H-20,'Diameter','ink','middle',13)
    dim(178,cy-H,178,cy+H,'vertical-',190,cy+H+20); f.text(190,cy+H+36,'Diameter','ink','middle',13)
    f.poly([(402-26,cy-H),(402+26,cy-H),(402+56,cy+H),(402-56,cy+H)],'a',2,close=True,fill='{grid}'); ax(402)
    dim(376,cy-H-12,428,cy-H-12,'topWidth',402,cy-H-20); dim(332,cy-H,332,cy+H,'height',330,cy+H+20)
    dim(346,cy+H+12+26,458,cy+H+12+26,'bottomWidth',402,cy+H+56)
    f.text(240,296,'','mut'); f.save()


areas()
