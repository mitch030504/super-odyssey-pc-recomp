"""Checks of tools/mod_sites.py against the SMOO-Plus 0.6.0-pre source tree (read-only, no game files).

    python3 tools/test_mod_sites.py [--src <SMOO-Plus source tree>] [--json data/mods/smoo-plus/0.6.0-pre.json]

Without --src it takes --json (default data/mods/smoo-plus/0.6.0-pre.json) and checks the manifest in the repo: known
sites, then every site's target in the generator's form. With --src it also runs the tool on that tree (a temp file)
and checks the same sites against its output. Both are checked against the same expectations below. Exits non-zero if
a check fails.
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
import traceback

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mod_sites  # noqa: E402

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEFAULT_JSON = os.path.join(HERE, 'data', 'mods', 'smoo-plus', '0.6.0-pre.json')

MAIN_INIT = '_ZN16HakoniwaSequence4initERKN2al16SequenceInitInfoE'

# (description, module, source, kind, expected target keywords, write, words)
EXPECTED = [
    ('GameSystem::init hook, first install in hkMain',
     'main', 'src/main.cpp:708', 'hook', {'symbol': '_ZN10GameSystem4initEv'}, 'trampoline', 1),
    ('bl at main 0x20cb4c (ModeE3 play guide)',
     'main', 'src/main.cpp:753', 'patch', {'offset': 0x20cb4c}, 'bl', 1),
    ('nop at main 0x4DB934 (LifeUpMaxItem demo skip)',
     'main', 'src/main.cpp:793', 'patch', {'offset': 0x4DB934}, 'insn:nop', 1),
    ('nop at main 0x2D250C (notes demo skip)',
     'main', 'src/main.cpp:794', 'patch', {'offset': 0x2D250C}, 'insn:nop', 1),
    ('R_hakoniwaSetNerveCount = _ZN16HakoniwaSequence4initERKN2al16SequenceInitInfoE + 0x4e0, mov w2, #0x1f',
     'main', 'src/main.cpp:785', 'patch', {'symbol': MAIN_INIT, 'addend': 0x4e0}, 'insn:mov w2 #0x1f', 1),
    ('nvnBootstrapLoader hook in sdk (Nvn addon)',
     'sdk', 'sys/addons/Nvn/src/hk/gfx/NvnBootstrapOverride.cpp:144', 'hook', {'symbol': 'nvnBootstrapLoader'},
     'trampoline', 1),
    ('nn::socket::Initialize hook installed inside the GameSystem::init hook',
     'sdk', 'src/main.cpp:102', 'hook', {'symbol': '_ZN2nn6socket10InitializeEPvmmi'}, 'trampoline', 1),
]

# Sites whose "when" must not be "always" (installed at run time, inside another hook).
CONDITIONAL = {'src/main.cpp:102'}


class Checker:
    def __init__(self):
        self.failures = []
        self.passes = 0

    def check(self, condition, label):
        if condition:
            self.passes += 1
            print(f'  ok   {label}')
        else:
            self.failures.append(label)
            print(f'  FAIL {label}')

    def expect_equal(self, actual, expected, label):
        self.check(actual == expected, f'{label}: {actual!r}' + ('' if actual == expected else f' (wanted {expected!r})'))


def find(sites, module, source, kind):
    return [s for s in sites if s['module'] == module and s['source'] == source and s['kind'] == kind]


def check_sites(sites, checker, label):
    print(f'[{label}] known sites')
    for description, module, source, kind, target, write, words in EXPECTED:
        matches = find(sites, module, source, kind)
        if len(matches) != 1:
            checker.check(False, f'{description}: {len(matches)} sites at {module} {source} {kind}')
            continue
        site = matches[0]
        checker.check(True, f'{description}: {module} {source}')
        for key, value in target.items():
            checker.expect_equal(site['target'].get(key), value, f'  target {key}')
        checker.expect_equal(site['write'], write, '  write')
        checker.expect_equal(site['words'], words, '  words')
        if source in CONDITIONAL:
            checker.check(site['when'] != 'always' and site['when'], f'  when is a condition: {site["when"]!r}')
        else:
            checker.check(site['when'].startswith('always'), f'  when starts with always: {site["when"]!r}')


def check_manifest(manifest, checker, label):
    print(f'[{label}] manifest header and rules')
    checker.expect_equal(manifest['mod'], 'SMOO-Plus', 'mod')
    checker.expect_equal(manifest['release'], '0.6.0-pre', 'release')
    checker.expect_equal(manifest['commit'], '48ec5e965c198cd593ba6d4f880a1e14d596ea29', 'commit')
    checker.expect_equal(manifest['subsdk4_sha256'],
                         '03065ed42408b9f6885569ccef6a71ae6c4f27d878834f4f3bcc9bd07cf45ed8', 'subsdk4_sha256')
    checker.expect_equal(manifest['game'], {'version': '1.0.0', 'main_build': '3ca12dfaaf9c82da'}, 'game')
    checker.expect_equal(manifest['hook_words'], 1, 'hook_words')
    checker.check(isinstance(manifest['trampoline'], str) and 'B' in manifest['trampoline'], 'trampoline layout')
    checker.expect_equal(manifest['unresolved'], [], 'unresolved')

    keys = [mod_sites.sort_key(site) for site in manifest['sites']]
    checker.check(keys == sorted(keys), 'sites sorted by module, then target, then kind/write/source')
    duplicate = len(keys) != len(set(key[:2] for key in keys))
    checker.check(not duplicate, 'no target written twice')

    for site in manifest['sites']:
        target = site['target']
        where = f'{site["module"]} {site["source"]} {site["write"]}'
        checker.check(site['module'] in ('main', 'sdk'), f'{where}: module')
        checker.check(site['kind'] in ('hook', 'patch'), f'{where}: kind')
        checker.check(('symbol' in target) != ('offset' in target), f'{where}: one of symbol/offset')
        if 'offset' in target:
            checker.check(isinstance(target['offset'], int) and target['offset'] % 4 == 0, f'{where}: offset aligned')
        else:
            checker.check(target['symbol'].startswith(('_Z', 'nvnBootstrapLoader')) or
                          target['symbol'] in mod_sites.Syms.__dict__, f'{where}: mangled symbol')
            checker.check(target.get('addend', 0) % 4 == 0, f'{where}: addend aligned')
        checker.check(site['write'] in ('trampoline', 'replace', 'ret', 'b', 'bl') or
                      site['write'].startswith('insn:'), f'{where}: write form')
        checker.check(site['words'] >= 1, f'{where}: words')
        checker.check(':' in site['source'], f'{where}: source path:line')
        checker.check(bool(site['when']), f'{where}: when')

    hooks = [s for s in manifest['sites'] if s['kind'] == 'hook']
    checker.check(all(s['words'] == manifest['hook_words'] for s in hooks), 'every hook writes hook_words words')


def run_tool(src):
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, 'out.json')
        result = subprocess.run([sys.executable, os.path.join(HERE, 'tools', 'mod_sites.py'),
                                 '--src', src, '--out', out], capture_output=True, text=True)
        if result.returncode != 0:
            print(result.stdout + result.stderr)
            raise RuntimeError(f'mod_sites.py failed with exit {result.returncode}')
        print('[tools/mod_sites.py] ' + result.stdout.rstrip().replace('\n', '\n[tools/mod_sites.py] '))
        with open(out) as f:
            return json.load(f)


def resolve_checks(src, manifest, checker):
    print('[resolver] every site resolves through syms/')
    syms = mod_sites.Syms(src)
    for alias, (rhs, path) in sorted(syms.aliases.items()):
        try:
            module, symbol, addend, _ = syms.resolve(alias)
        except mod_sites.ResolveError as error:
            checker.check(False, f'{alias}: {error}')
            continue
        checker.check(True, f'{alias} -> {symbol or "offset"} {addend:#x} ({module})')
    checker.expect_equal(syms.build_id('smo', '100'), '3ca12dfaaf9c82da064d1698df79cda1', 'main build id 1.0.0')
    checker.expect_equal(mod_sites.parse_int('0x4e0'), 0x4e0, 'parse_int hex')


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--src', help='SMOO-Plus source tree at the release commit (runs the tool on it)')
    parser.add_argument('--json', default=DEFAULT_JSON)
    args = parser.parse_args(argv)
    checker = Checker()
    try:
        if args.src:
            check_sites(run_tool(args.src)['sites'], checker, 'tool output')
        with open(args.json) as f:
            manifest = json.load(f)
        check_manifest(manifest, checker, args.json)
        check_sites(manifest['sites'], checker, args.json)
        if args.src:
            resolve_checks(args.src, manifest, checker)
    except Exception:
        traceback.print_exc()
        checker.failures.append('exception')
    print(f'{checker.passes} checks pass, {len(checker.failures)} fail')
    for failure in checker.failures:
        print(f'  FAIL {failure}')
    return 1 if checker.failures else 0


if __name__ == '__main__':
    sys.exit(main())
