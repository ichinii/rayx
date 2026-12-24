"""Figure of docs/development/model-layers.md: model-layers-buffers. A drawing, no data needed."""
from figlib import *

def box(f, x, y, w, h, c, fill='none'):
    f.poly([(x, y), (x + w, y), (x + w, y + h), (x, y + h)], c, 1.3, close=True, fill=fill)


# how behaviors, coatings and materials point to each other on the device
f=F('development/model-layers-buffers',480,258,'One behavior per element lies in one device buffer. A coated mirror points to a second buffer with its layers, and the layers index the material table.')
f.text(14,22,'surfaceElementBehaviors',b=True)
for i,l in enumerate(['mirror','detector','mirror']):
    box(f,14+i*104,34,100,30,'a' if l=='mirror' else 'mut')
    f.text(64+i*104,54,l,'ink','middle',15)
f.text(334,54,'one per element','mut',sz=13)
f.line(26,64,26,114,'ink',1.6,arrow=True)
f.line(234,64,234,114,'ink',1.6,arrow=True)
f.text(40,100,'coatings[0]',b=True)
f.text(248,100,'coatings[1]',b=True)
for i,l in enumerate(['C','Pt']):
    box(f,14+i*62,118,58,30,'b')
    f.text(43+i*62,138,l,'ink','middle',15)
box(f,222,118,58,30,'b')
f.text(251,138,'Pt','ink','middle',15)
f.text(296,138,'one buffer per coating','mut',sz=13)
for i,(l,wd) in enumerate([('Si',110),('C',110),('Pt',110)]):
    box(f,14+i*114,194,wd,30,'c')
    f.text(14+i*114+55,214,l,'ink','middle',15)
f.line(43,148,175,190,'ink',1.6,arrow=True)
f.line(105,148,278,190,'ink',1.6,arrow=True)
f.line(251,148,306,190,'ink',1.6,arrow=True)
f.text(364,214,'one table for all','mut',sz=13)
f.text(14,246,'materialEnergies, materialRefractiveIndices',b=True)
f.save()
