r"""Draws elements/foils-stack and foils-transmission.

The transmission is traced. From the top of the repository, with rayx built in build/:

    g++ -std=c++20 -O2 -IIntern/rayx-lib/src -IExtern/glm Scripts/figures/foils.cpp \
        -Lbuild/lib/release -lrayx -Wl,-rpath,build/lib/release -o /tmp/foils
    /tmp/foils /tmp
    python Scripts/figures/foils.py /tmp
"""
from figlib import F
from plotlib import PERCENT, Plot, read, stack

stack('elements/foils-stack', 'a foil: layer 0 of the coating faces +y, the ray goes straight on', foil=True)

f = F('elements/foils-transmission', 480, 290,
      'transmission of a 1 micrometre aluminium foil against photon energy, with absorption edges at 73 and 1560 eV')
p = Plot(f, 30, 5000, 0, 1, logx=True)
p.frame([(e, str(e)) for e in (30, 100, 300, 1000, 5000)], PERCENT, 'photon energy [eV]', 'transmission')
p.curve(read('aluminium.txt'), 'a')
p.label(80, .27, 'L edge, 73 eV', sz=14)
p.label(1480, .22, 'K edge,', a='middle', sz=14)
f.text(p.x(1480), p.y(.22) + 17, '1560 eV', a='middle', sz=14)
f.save()
