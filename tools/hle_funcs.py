"""The functions the runtime implements by name (HLE_FUNC("...") in runtime/**/*.c), in one place.

gen.py gives a code mod's sdk those bodies instead of the console's (docs/SMOO-PLUS-PORT.md): the mod finds the SDK's
functions itself (LibHakkun's symbol database) and calls them. It used to collect the names by walking ../runtime, which
only a source checkout has; a packaged build (odysseygen) has no runtime/ next to the generator and silently got none,
so the mod's nvnBootstrapLoader ran the console's code against the runtime's stubs. The packages now run this script at
package time (Makefile dist, tools/linux/package.sh, tools/bundle_macos.sh) and ship its list as
gamelib-src/hle_funcs.txt; gen.py reads it with --hle-funcs.

    python3 tools/hle_funcs.py <runtime dir> <out file>   # a package: gamelib-src/hle_funcs.txt
    python3 tools/hle_funcs.py <runtime dir>              # print them
"""
import os
import re
import sys

# gen.py's pattern and files: HLE_FUNC("symbol", ...) in the runtime's .c files (hle.h's macro)
HLE_FUNC_RE = re.compile(r'HLE_FUNC\("([^"]+)"')

HEADER = ('# The functions the runtime implements itself (HLE_FUNC("...") in runtime/**/*.c), for gen.py --hle-funcs:\n'
          '# a code mod\'s sdk gets these bodies instead of the console\'s (tools/hle_funcs.py writes this file).\n')


def hle_func_names(runtime_dir):
    """The sorted names of every function the runtime implements by name: HLE_FUNC("...") in <runtime_dir>/**/*.c."""
    names = set()
    for root, _, files in os.walk(runtime_dir):
        for f in files:
            if f.endswith('.c'):
                with open(os.path.join(root, f), errors='replace') as h:
                    names.update(HLE_FUNC_RE.findall(h.read()))
    return sorted(names)


def read_names(path):
    """The names in a file this script wrote (one per line; '#' lines are comments) - gen.py --hle-funcs."""
    names = []
    with open(path, errors='replace') as f:
        for line in f:
            line = line.strip()
            if line and not line.startswith('#'):
                names.append(line)
    return names


def main(argv):
    if len(argv) not in (2, 3):
        print('usage: tools/hle_funcs.py <runtime dir> [<out file>]', file=sys.stderr)
        return 2
    rt = argv[1]
    if not os.path.isdir(rt):
        print(f'hle_funcs.py: {rt}: no such folder (the runtime\'s sources: the checkout\'s runtime/)', file=sys.stderr)
        return 1
    names = hle_func_names(rt)
    if not names:
        print(f'hle_funcs.py: {rt}: no HLE_FUNC("...") in its .c files: a package would ship an empty list', file=sys.stderr)
        return 1
    text = ''.join(n + '\n' for n in names)
    if len(argv) == 2:
        sys.stdout.write(text)
        return 0
    try:
        with open(argv[2], 'w', newline='\n') as f:  # (LF: the file is read by line on every platform)
            f.write(HEADER + text)
    except OSError as e:
        print(f'hle_funcs.py: {argv[2]}: {e}', file=sys.stderr)
        return 1
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
