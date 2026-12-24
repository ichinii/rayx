"""Draws guide/materials-gold: delta and beta of gold, from the table Data/nff/au.nff and rayx's formula.

    python Scripts/figures/materials.py
"""
import os

from figlib import F
from plotlib import Plot

DENSITY, MOLAR_MASS = 19.32, 196.966569  # rayx's materials::bulk::Au
CONSTANT = 415.252                       # ScatteringFactorToIndex in Material/ScatteringFactorDatabase.cpp
TABLE = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'Data', 'nff', 'au.nff')

delta, beta = [], []
with open(TABLE) as table:
    next(table)
    for line in table:
        if not line.strip(): continue
        energy, f1, f2 = map(float, line.split())
        if f1 < -9000: continue  # no value
        scale = CONSTANT * DENSITY / (MOLAR_MASS * energy**2)
        delta.append((energy, scale * f1))
        beta.append((energy, scale * f2))

f = F('guide/materials-gold', 480, 300,
      'delta and beta of gold against photon energy from 30 eV to 30 keV, both falling steeply, with steps at the absorption edges')
p = Plot(f, 29, 30000, 1e-8, 1, logx=True, logy=True)
p.frame([(e, str(e)) for e in (100, 1000, 10000)],
        [(1, '1'), (1e-2, '10⁻²'), (1e-4, '10⁻⁴'), (1e-6, '10⁻⁶'), (1e-8, '10⁻⁸')], 'photon energy [eV]', 'δ, β of gold')
p.curve(delta, 'a')
p.curve(beta, 'b')
p.label(6500, 2.2e-4, 'δ', sz=17, b=True)
p.label(4200, 5e-7, 'β', sz=17, b=True)
f.save()
