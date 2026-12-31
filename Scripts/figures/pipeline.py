"""Figure of docs/development/pipeline.md: pipeline-random-numbers. A drawing, no data needed."""
from figlib import *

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
