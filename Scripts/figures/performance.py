"""Figures of docs/development/performance.md.

performance-lockstep and -threads show the scene of wavefront.cpp, performance-beam the telescope that performance.cpp traces. What is
measured by other means, registers and runtimes, is written down here, with how to measure it again.
"""
import colorsys

from csvdata import rows
from figlib import *
from plotlib import Plot

WAVEFRONT, TELESCOPE = rows('wavefront.csv'), rows('performance.csv')
SOURCE, M1, M2, SLIT, DETECTOR = range(5)
ABSORBED = 4
KERNEL = (('a', 'mirror'), ('b', 'slit'), ('c', 'detector'))  # one color per kernel, as in wavefront.py
KERNEL_OF = {M1: 'mirror', M2: 'mirror', SLIT: 'slit', DETECTOR: 'detector'}
WARP = 32


def legend(f, x, y, items):
    for color, text in items:
        box(f, x, y - 11, 13, 13, color, f'{{{color}}}')
        f.text(x + 19, y, text, 'mut', sz=13)
        x += 34 + 7 * len(text)


def lockstep():
    """what a warp of ten threads does if each follows one of the ten rays of wavefront.cpp to its end, and the same work in full warps"""
    N, color = 10, {'search': 'mut', **{name: c for c, name in KERNEL}}
    bounces, seen = [], {}
    for _, path, obj, kind, *_ in (r for r in WAVEFRONT if r[0] == 'nonsequential'):
        k = seen[path] = seen.get(path, -1) + 1
        if k == len(bounces): bounces.append({})
        bounces[k][int(path)] = (int(obj), int(kind))

    # one step per piece of code that any of the threads needs
    steps = []
    for k, row in enumerate(bounces):
        steps.append(('search', {path for path, (_, kind) in row.items() if kind != ABSORBED}))
        hits = bounces[k + 1] if k + 1 < len(bounces) else {}
        for name in ('mirror', 'slit', 'detector'):
            busy = {path for path, (obj, _) in hits.items() if KERNEL_OF[obj] == name}
            if busy: steps.append((name, busy))
    work = {name: sum(len(busy) for step, busy in steps if step == name) for name in color}
    packed = [(name, min(N, n - begin)) for name, n in work.items() for begin in range(0, n, N)]

    C, y0 = 17, 62
    f = F('development/performance-lockstep', 480, y0 + len(steps) * C + 48,
          'left: a warp of ten threads that follow ten rays. In most steps, most threads wait. Right: the same work in full warps takes half the steps')
    for x, title in ((14, 'a thread follows its ray'), (272, 'a thread per piece of work')): f.text(x, 20, title, b=True)
    L, R = 78, 306
    f.text(L + N * C / 2, 46, 'ten threads, one warp', 'mut', 'middle', 13)
    f.text(R + N * C / 2, 46, 'full warps', 'mut', 'middle', 13)
    f.line(278, y0 + 2, 278, y0 + len(steps) * C, 'mut', 1.4, arrow=True)
    f.text(284, y0 + len(steps) * C, 'time', 'mut', sz=13)
    for i, (name, busy) in enumerate(steps):
        y = y0 + i * C
        f.text(L - 8, y + 13, name, color[name], 'end', 13)
        for thread in range(N):
            if thread in busy: box(f, L + thread * C + 1, y + 1, C - 2, C - 2, color[name], f'{{{color[name]}}}')
            else: box(f, L + thread * C + 1, y + 1, C - 2, C - 2, 'grid')
    for i, (name, n) in enumerate(packed):
        for thread in range(N):
            box(f, R + thread * C + 1, y0 + i * C + 1, C - 2, C - 2, *((color[name], f'{{{color[name]}}}') if thread < n else ('grid',)))
    f.text(R, y0 + len(packed) * C + 22, f'{len(packed)} steps instead of {len(steps)}', sz=14, b=True)
    y = y0 + len(steps) * C + 32
    legend(f, 14, y, (('mut', 'search'), *KERNEL))
    box(f, 310, y - 11, 13, 13, 'grid')
    f.text(329, y, 'the thread waits', 'mut', sz=13)
    f.save()


def threads():
    """how many threads the shading of each bounce launches, of 10000 rays"""
    counts = {(int(k), int(obj)): int(n) for _, k, obj, n in (r for r in WAVEFRONT if r[0] == 'threads')}
    total, last = counts[0, SOURCE], max(k for k, _ in counts)
    f = F('development/performance-threads', 480, 268, 'the number of rays that hit something falls from bounce to bounce, and with it the number of threads')
    plot = Plot(f, 0.4, last + 0.6, 0, total, left=62)
    plot.frame([(k, str(k)) for k in range(1, last + 1)], [(v, f'{v:,}') for v in range(0, total + 1, 2500)], 'bounce', 'threads')
    for k in range(1, last + 1):
        x0, x1, base = plot.x(k - 0.36), plot.x(k + 0.36), 0
        for objects, color in (((M1, M2), 'a'), ((SLIT,), 'b'), ((DETECTOR,), 'c')):
            n = sum(counts.get((k, obj), 0) for obj in objects)
            if n == 0: continue
            top, bottom = plot.y(base + n), plot.y(base)
            f.add(f'<rect x="{x0:.1f}" y="{top:.1f}" width="{x1 - x0:.1f}" height="{bottom - top:.1f}" fill="{{{color}}}"/>')
            base += n
        if base < total: f.poly([(x0, plot.y(base) - 2), (x0, plot.y(total)), (x1, plot.y(total)), (x1, plot.y(base) - 2)], 'mut', 1.2, '4 4')
    legend(f, 200, 16, KERNEL)
    f.save()


# Registers per thread, as nvcc 12.9 reports them for sm_89. Measure again: build for CUDA with RAYX_KERNEL_DEBUG, non-sequential kernels
REGISTERS = (
    ('ink', (('megakernel', 195),)),
    ('mut', (('flat', 95), ('toroid', 114), ('cubic', 136), ('quadric', 138))),
    ('a', (('detector', 64), ('grating', 96), ('slit', 100), ('crystal', 114), ('zone plate', 118), ('mirror', 126), ('foil', 144))),
)


def warps_that_fit(registers):
    """on a processor (SM) of compute capability 8.9: 64 K registers, split over 4 schedulers with at most 12 warps each. Registers come in eights"""
    return 4 * min(12, 65536 // 4 // WARP // (-(-registers // 8) * 8))


def registers():
    """each kernel's warps, side by side in the register file of a processor"""
    H, left, width = 21, 128, 300
    total = sum(len(kernels) for _, kernels in REGISTERS)
    f = F('development/performance-registers', 480, 44 + total * H + 2 * 12 + 26,
          'the registers of a processor hold 8 warps of the megakernel, but 12 to 32 of the kernels of the wavefront')
    f.text(left - 8, 20, 'registers', a='end', b=True)
    f.text(left, 20, 'warps in the registers of one processor', b=True)
    y = 34
    for color, kernels in REGISTERS:
        for name, count in kernels:
            f.text(76, y + 14, name, 'ink', 'end', 13)
            f.text(left - 8, y + 14, str(count), 'mut', 'end', 13)
            n = warps_that_fit(count)
            quarter, w = width / 4, count / 512 * width / 4
            for q in range(4):
                box(f, left + q * quarter, y + 1, quarter - 3, H - 5, 'grid')
                for i in range(n // 4):
                    f.add(f'<rect x="{left + q * quarter + i * w * 0.96 + 0.8:.1f}" y="{y + 1.8:.1f}" width="{w * 0.96 - 1.6:.1f}" height="{H - 6.6:.1f}" fill="{{{color}}}"/>')
            f.text(left + width + 8, y + 14, str(n), 'ink', sz=14, b=True)
            y += H
        y += 12
    legend(f, left, y + 8, (('ink', 'megakernel'), ('mut', 'search'), ('a', 'shade')))
    f.save()


def beam():
    """where the 32 rays of a warp are, and what lies side by side in memory, before and after the first bounce"""
    parts = [(x, y, d) for _, x, y, d in (r for r in TELESCOPE if r[0] == 'part')]
    few = {}
    for _, row, _, path, part, x, y in (r for r in TELESCOPE if r[0] == 'row'): few.setdefault(int(row), []).append((int(path), int(part), x, y))
    where = {path: (x, y, part) for path, part, x, y in few[0]}

    def color(part):  # from blue to orange, in the order of the parts. Grey: the ray hits none
        if part < 0: return '{grid}'
        r, g, b = colorsys.hls_to_rgb((212 - 194 * (part - 1) / (len(parts) - 1)) / 360, 0.5, 0.72)
        return '#' + ''.join(f'{round(255 * v):02x}' for v in (r, g, b))

    def warp_of(row, warp): return [path for path, *_ in few[row][warp * WARP:(warp + 1) * WARP]]
    def parts_of(paths): return {where[path][2] for path in paths} - {-1}

    PANEL, CELL, LINE, left, right = 216, 6.75, 5.2, 14, 250
    f = F('development/performance-beam', 480, 0,
          'before the first bounce, the 32 rays of a warp are all over the 18 parts of a mirror. After it, they are on one part, and at the next mirror still side by side')

    def front(x0, row, warp, title):
        """the mirror as the light sees it, and on it the rays of one warp"""
        scale, chosen = PANEL / 6600, warp_of(row, warp)
        X, Y = (lambda x: x0 + PANEL / 2 + x * scale), (lambda y: 146 - y * scale)
        n = len(parts_of(chosen))
        f.text(x0, 18, title, b=True)
        f.text(x0, 36, f'a warp: 32 rays, {n} mirror{"s" if n > 1 else ""}', 'mut', sz=13)
        for k, (x, y, d) in enumerate(parts):
            f.add(f'<circle cx="{X(x):.1f}" cy="{Y(y):.1f}" r="{d / 2 * scale:.1f}" fill="{color(k + 1)}" fill-opacity="0.28" stroke="{color(k + 1)}" stroke-width="1.2"/>')
        for path in chosen:
            x, y, part = where[path]
            f.dot(X(x), Y(y), 3.2, 'ink' if part > 0 else 'mut')

    def memory(x0, y0, row, title, warp=None):
        """a line per warp, a cell per ray"""
        f.text(x0, y0 - 10, title, sz=13)
        cells = {}  # one path per color keeps the file small
        for i, (_, part, *_) in enumerate(few[row]):
            cells.setdefault(color(part), []).append(f'M{x0 + i % WARP * CELL:.2f} {y0 + i // WARP * LINE:.1f}h{CELL - 0.8:.2f}v{LINE - 0.8:.1f}h-{CELL - 0.8:.2f}z')
        for fill, paths in cells.items(): f.add(f'<path d="{"".join(paths)}" fill="{fill}"/>')
        if warp is not None: box(f, x0 - 2.5, y0 + warp * LINE - 2, WARP * CELL + 4, LINE + 2.8, 'ink')
        return y0 + -(-len(few[row]) // WARP) * LINE

    first, later = 0, min(range(len(few[1]) // WARP), key=lambda warp: len(parts_of(warp_of(1, warp))))
    front(left, 0, first, 'as the source made them')
    front(right, 1, later, 'one bounce later')
    bottom = memory(left, 278, 0, 'row 0', first)
    below = memory(right, 278, 1, 'row 1, at the 18 mirrors', later)
    below = memory(right, below + 30, 2, 'row 2, all at one second mirror')
    f.h = round(max(bottom, below) + 34)
    f.text(left, f.h - 8, 'a line is a warp, a color one of the 18 mirrors, grey a ray that hits none', 'mut', sz=13)
    f.save()


# ms on one core, the best of 12 traces: the last commit before the wavefront, 0d25145f, and with it, 853f281e. All attributes recorded
RUNTIMES = (
    ('beamline, 8 elements', 'sequential', 235, 158),
    ('', 'non-sequential', 397, 264),
    ('the same, a slit stops 90 %', 'sequential', 229, 118),
    ('', 'non-sequential', 374, 193),
    ('40 elements, anywhere', 'non-sequential', 201, 66),
    ('200 elements, anywhere', 'non-sequential', 177, 53),
)


def runtime():
    H, left, width = 24, 118, 300
    f = F('development/performance-runtime', 480, 40, 'the wavefront needs 30 to 67 percent of the time that RAYX needed before')
    y = 14
    for scene, mode, before, now in RUNTIMES:
        if scene:
            y += 20
            f.text(14, y, scene, sz=14, b=True)
            y += 8
        f.text(left - 8, y + 15, mode, 'mut', 'end', 13)
        box(f, left, y + 2, width, H - 7, 'grid', '{grid}')
        w = width * now / before
        f.add(f'<rect x="{left}" y="{y + 2}" width="{w:.1f}" height="{H - 7}" fill="{{a}}"/>')
        f.text(left + width + 10, y + 16, f'−{100 * (1 - now / before):.0f} %', 'ink', sz=14, b=True)
        y += H
    legend(f, left, y + 24, (('grid', 'before'), ('a', 'with the wavefront')))
    f.h = y + 36
    f.save()


lockstep()
threads()
registers()
beam()
runtime()
