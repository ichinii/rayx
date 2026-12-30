"""Draws the figures of the documentation again and says which ones changed.

    python Scripts/figures/all.py                    # all of them
    python Scripts/figures/all.py mirrors guide      # only those of mirrors.py and guide.py

Needs numpy and, for the traced figures, a Release build of rayx (Linux), by default in build/:

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

Each script beside this one draws the figures of a page or folder. If a C++ program of the same name exists, it traces the data: it is
compiled against rayx, which is brought up to date first, and writes either to a directory it is given or to stdout. The latter is
kept as <name>.csv, so that the figure can be drawn without rayx.

The figures are written in place. Look at those that changed, then commit them or take them back with git.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
FIGURES = ROOT / 'docs' / 'res'
NO_FIGURES = {'all', 'figlib', 'plotlib', 'csvdata'}


def run(command, **options):
    """stops with the program's own message if it fails"""
    result = subprocess.run([str(part) for part in command], text=True, capture_output=True, **options)
    if result.returncode != 0: sys.exit(f'\n{" ".join(map(str, command))}\nfailed:\n{(result.stderr or result.stdout).strip()}')
    return result.stdout


def build_library(build):
    if not (build / 'CMakeCache.txt').exists():
        sys.exit(f'no build of rayx in {build}. Configure one, as the first lines of this script say, or name it with --build')
    print('building rayx', flush=True)
    run(['cmake', '--build', build, '--target', 'rayx-lib'])
    directory = build / 'lib' / 'release'
    if not (directory / 'librayx.so').exists(): sys.exit(f'{directory}/librayx.so is missing: is this a Release build with a shared library?')
    return directory


def trace(source, library, data):
    """compiles and runs a data program. Returns the arguments its script needs"""
    program = data / source.stem
    run([os.environ.get('CXX', 'g++'), '-std=c++20', '-O2', '-DGLM_FORCE_XYZW_ONLY', '-I', ROOT / 'Intern/rayx-lib/src', '-I', ROOT / 'Extern/glm',
         source, '-L', library, '-lrayx', f'-Wl,-rpath,{library}', '-o', program])
    if 'argv' in source.read_text():
        output = data / f'{source.stem}-data'
        output.mkdir()
        run([program, output])
        return [output]
    # written only once it is complete: a failed trace leaves the old data
    rows = run([program])
    source.with_suffix('.csv').write_text(rows)
    return []


def snapshot():
    files = [*FIGURES.rglob('*.svg'), *HERE.glob('*.csv')]
    return {file.relative_to(ROOT): file.read_bytes() for file in files}


def main():
    names = sorted(file.stem for file in HERE.glob('*.py') if file.stem not in NO_FIGURES)
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('names', nargs='*', metavar='name', help=f'of {", ".join(names)}')
    parser.add_argument('--build', type=Path, default=ROOT / 'build', help='the build directory of rayx')
    arguments = parser.parse_args()
    if unknown := set(arguments.names) - set(names): parser.error(f'no such script: {", ".join(sorted(unknown))}')
    names = arguments.names or names

    # only what goes to docs/res is compared
    environment = {key: value for key, value in os.environ.items() if key != 'FIGOUT'}
    before = snapshot()
    library = build_library(arguments.build.resolve()) if any((HERE / f'{name}.cpp').exists() for name in names) else None
    with tempfile.TemporaryDirectory() as data:
        for name in names:
            source = HERE / f'{name}.cpp'
            print(f'{name}{": tracing" if source.exists() else ""}', flush=True)
            inputs = trace(source, library, Path(data)) if source.exists() else []
            run([sys.executable, HERE / f'{name}.py', *inputs], env=environment)

    after = snapshot()
    changed = sorted(str(file) for file in after if after[file] != before.get(file))
    print(f'\n{len(changed)} files changed' + (':' if changed else ''))
    for file in changed: print(f'  {file}')


if __name__ == '__main__':
    main()
