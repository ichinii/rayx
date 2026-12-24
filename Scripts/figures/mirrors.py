r"""Draws elements/mirrors-stack, mirrors-gold and mirrors-multilayer.

The reflectivities are traced. From the top of the repository, with rayx built in build/:

    g++ -std=c++20 -O2 -IIntern/rayx-lib/src -IExtern/glm Scripts/figures/mirrors.cpp \
        -Lbuild/lib/release -lrayx -Wl,-rpath,build/lib/release -o /tmp/mirrors
    /tmp/mirrors /tmp
    python Scripts/figures/mirrors.py /tmp
"""
from figlib import F
from plotlib import PERCENT, Plot, read, stack

stack('elements/mirrors-stack', 'a mirror: layer 0 faces vacuum, the last layer lies on the substrate', foil=False)

f = F('elements/mirrors-gold', 480, 290,
      'reflectivity of a bare gold mirror against photon energy at grazing angles of 0.5, 1 and 2 degrees')
p = Plot(f, 50, 20000, 0, 1, logx=True)
p.frame([(e, str(e)) for e in (100, 1000, 10000)], PERCENT, 'photon energy [eV]', 'reflectivity')
rows = read('gold.txt')  # angle in degrees, energy, reflectivity
for angle, color in ((0.5, 'a'), (1, 'b'), (2, 'c')):
    p.curve([(e, r) for a, e, r in rows if abs(a - angle) < 1e-6], color)
p.label(4600, .80, '0.5°', b=True)
p.label(800, .71, '1°', b=True)
p.label(560, .51, '2°', b=True)
f.save()

f = F('elements/mirrors-multilayer', 480, 270,
      'reflectivity of a molybdenum silicon multilayer near normal incidence, 80 to 105 eV')
p = Plot(f, 80, 105, 0, .8)
p.frame([(e, str(e)) for e in range(80, 106, 5)], PERCENT[:5], 'photon energy [eV]', 'reflectivity')
p.curve([(e, r) for _, e, r in read('multilayer.txt')], 'a')
p.label(95.2, .71, '40 × (Si 4.1 nm,', sz=14)
f.text(p.x(95.2), p.y(.71) + 18, 'Mo 2.8 nm) on Si', sz=14)
f.save()
