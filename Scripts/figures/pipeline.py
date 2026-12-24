"""Figures of docs/development/pipeline.md: pipeline-events, pipeline-random-numbers. Drawings, no data needed."""
from figlib import *

def box(f, x, y, w, h, c, fill='none'):
    f.poly([(x, y), (x + w, y), (x + w, y + h), (x, y + h)], c, 1.3, close=True, fill=fill)


# the event slots of a batch, before and after compaction
f=F('development/pipeline-events',480,372,'The event buffer of a batch: one row per event number, one column per ray. The compactor moves the filled slots to the front, row by row.')
f.text(14,20,'as the kernel leaves it',b=True)
C, X0, Y0 = 44, 120, 62  # width of a column, the first slot
n = [3, 1, 3, 2, 4, 2]  # events per ray
order=[]
f.text(X0+3*C,44,'ray (gid)','mut','middle',14)
for r in range(6):
    f.text(X0+r*C+C/2,58,str(r),'mut','middle',13)
for k in range(4):
    f.text(X0-10,Y0+k*30+20,f'event {k}','ink','end',14)
    for r in range(8):
        x=X0+r*C
        y=Y0+k*30
        if r<6 and k<n[r]:
            box(f,x+2,y+2,C-4,26,'a','{a}')
            f.text(x+C/2,y+20,f'{r}.{k}','bg','middle',13,b=True)
            order.append((r,k))
        else: box(f,x+2,y+2,C-4,26,'grid')
f.text(X0+7*C,58,'padding','mut','middle',13)
f.text(X0+2,Y0+4*30+18,'outlined: an empty slot, its flag is false','mut',sz=13)
f.line(240,206,240,238,'ink',1.8,arrow=True)
f.text(252,227,'EventCompactor','ink',sz=14)
f.text(14,262,'after compaction',b=True)
for i,(r,k) in enumerate(order):
    x=14+(i%9)*50
    y=274+(i//9)*32
    box(f,x+1,y,46,26,'a','{a}')
    f.text(x+24,y+18,f'{r}.{k}','bg','middle',13,b=True)
f.text(14,358,'2.1 is event 1 of ray 2','mut',sz=13)
f.save()

# the counter of the random numbers
f=F('development/pipeline-random-numbers',480,236,'The range of a 64 bit counter is split evenly over the rays. The seed shifts all stretches. A ray draws from the start of its stretch.')
f.text(14,22,'the 64 bit counter, split over all rays of the trace',b=True)
x0,w,y=14,452,40
n=4
s=w/n
for i in range(n):
    box(f,x0+i*s,y,s,30,'ink')
    f.text(x0+i*s+s/2,y+20,f'ray {i}','ink','middle',15)
    box(f,x0+i*s,y,18,30,'a','{a}')
f.text(x0,94,'blue: what a ray really draws, far less than its stretch','mut',sz=13)
f.line(x0+2*s,102,x0+2*s,132,'ink',1.6,arrow=True)
f.text(14,152,'ray 2 draws one number after the other',b=True)
lab=['x','y','φ','ψ','energy','tilt','…']
cw=[52,52,52,52,76,60,40]
x=14
for l,c in zip(lab,cw):
    box(f,x,164,c-4,28,'a')
    f.text(x+c/2-2,183,l,'ink','middle',14)
    x+=c
f.text(14,214,'at the source','mut',sz=13)
f.text(298,214,'at an element','mut',sz=13)
f.save()
