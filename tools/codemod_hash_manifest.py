#!/usr/bin/env python3
"""Code mods: a manifest's hash in hex, as runtime/codemod.c manifest_hash has it (the Makefile's CODEMOD_MANIFEST).

runtime/codemod.c hashes the generator's --sites file with gamebuild.c's hash2 (two FNV-1a 64 lanes with different seeds)
and takes the first lane, printed with %016llx: what the modded library's id carries (runtime/codemod.h
codemod_lib_id). One of the two lanes never reaches the id, so this prints that one. Run by python3, the system's; the
Makefile runs it on the manifest the `make gen CODEMOD=` gives (SITES=).
"""
import sys

SEED = (0xcbf29ce484222325, 0x84222325cbf29ce4)  # (codemod_hash_file: h[0], h[1])
PRIME = 0x100000001b3
ADD = 0x9e37  # (to the second lane only: gamebuild.c's hash2)
MASK = (1 << 64) - 1


def hash2(data):
    """gamebuild.c's hash2 over data: the two lanes."""
    h0, h1 = SEED
    for b in data:
        h0 = ((h0 ^ b) * PRIME) & MASK
        h1 = (((h1 ^ b) * PRIME) & MASK) + ADD & MASK
    return h0, h1


def main():
    if len(sys.argv) != 2:
        print('codemod_hash_manifest.py <manifest>', file=sys.stderr)
        return 2
    try:
        with open(sys.argv[1], 'rb') as f:
            data = f.read()
    except OSError as e:
        print(f'codemod_hash_manifest.py: {e}', file=sys.stderr)
        return 1
    print(f'{hash2(data)[0]:016x}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
