"""List every game-code site an SMOO-Plus release writes to: the manifest the generator compiles checks from.

    python3 tools/mod_sites.py --src <dir of the release source tree> [--out data/mods/smoo-plus/0.6.0-pre.json]
    python3 tools/mod_sites.py --src <dir> --report     also print the undefined-call report

SMOO-Plus is a LibHakkun module (subsdk4). When the mod boots, its hkMain installs hooks: LibHakkun maps the game
module over an RW alias (svcMapProcessMemory 0x74) and writes instructions into its .text through
RoModule::writeRo (hk/ro/RoModule.cpp:78: memcpy into the alias, then clearCache). A static recomp only honours a
write where the generator compiled a check at that exact address, so the generator reads this manifest, compiles each
site as a check of the live instruction word, and runs the mod's replacement for it. The manifest is SYMBOLIC: mangled
symbol names and module offsets for the game versions the mod supports, resolved to addresses by the generator, which
has the game's NSO and symbol table. No game bytes are in the repo. The checked-in file is
data/mods/smoo-plus/0.6.0-pre.json; tools/test_mod_sites.py checks it.

FORMAT (one JSON object; deterministic, the same tree always gives the same file):
  mod, release            "SMOO-Plus", "0.6.0-pre"
  commit                  the release source commit the manifest was made from
  subsdk4_sha256          sha256 of the release's subsdk4 (how the recomp recognises the mod)
  game {version, main_build}
                          game 1.0.0, main build id 3ca12dfaaf9c82da (config/VersionList.sym @smo 100)
  hook_words              instruction words a hook overwrites at its target (1: one `B imm26`)
  trampoline              text: the trampoline backup layout (what the mod runs to call the original)
  notes                   text: the rules below, as read from the pinned LibHakkun
  sites                   one entry per write into game code, sorted by module, then target, then kind/write/source:
                            module  "main" (the game module: syms @smo/@rtld) or "sdk" (nnSdk)
                            kind    "hook"  LibHakkun trampoline/replace: a B (or RET) at the target, normally an
                                            entry point
                                    "patch" a raw b/bl/assembled instruction at the target, often mid-function
                            target  {"module": "main"|"sdk", "symbol": <mangled>} |
                                    {"module": ..., "symbol": <mangled>, "addend": N} |
                                    {"module": "main", "offset": N}   (main module offsets are game 1.0.0)
                            write   "trampoline" | "replace" | "ret" (a void replace: the target becomes RET in place) |
                                    "b" | "bl" | "insn:<asm>" (the asm as written in the source, `; `-joined)
                            words   instruction words written at the target
                            source  "path:line" in the mod source of the install call
                            when    "always" or the condition the install runs under
                          optional:
                            backup        "trampoline" (HkTrampoline keeps orig) | "none" (HkReplace loses it)
                            insns         several instructions of one insn: site, in order
                            writes        the words an assemble<...> block writes ("0x528003e2", ...)
                            alias         the R_ name the source used (R_hakoniwaSetNerveCount, ...)
                            symfile       the syms/ file the symbol's resolution came from
                            listed        (rare) the versions a symbol is listed for, when game 1.0.0 is not one
                            imprecise     the syms/ file lists the name twice without versions (the mod binds the
                                          last), with where it looked
                            exports_in    other modules whose export table carries the same mangled name
                            dynamic       syms/ does not list the name the R_ alias spells: a dynamic symbol the game's
                                          dynsym binds at load time
                            declared_in   (MOD_VARIABLES only) where a release's own hook variable is declared
  self_writes             writes into the mod's own module, not game code: {source, write: "rodata"|"none", note}
  unresolved              [{"source", "call", "reason"}] - install calls whose target is not a resolvable symbol or
                          literal offset; the run exits 1 and lists them (nothing is dropped silently)
  report                  [--report only] {undefined_functions_called_by_the_mod: {"game": {name: where},
                          "other": {name: where}}}: the functions the tree calls and does not define, the game's own
                          (mangled, lifted from main: not a site) apart from libc/ImGui/NVN (from nmain)

WHAT IS WRITTEN (this pin: sys/hakkun @ d1822702 + sys/addons @ the release, read line by line):
  hook   HkTrampoline / HkReplace (hk/hook/Trampoline.h, Replace.h) read ONE word at the target (mOrigInstr) and write
         ONE word there - `B <mod function>` (hk/hook/InstrUtil.h detail::writeUnconditionalBranch; cMaxBranchDistance
         is +-128 MB and the pool lies in the mod's own image, so there is no far-branch sequence). HkTrampoline keeps
         the original reachable through `orig`; HkReplace loses it. `hk::hook::replace([]() -> void {...})` and
         `HkReplace<void, ...>` get no `B <lambda>; RET` stub, so the target becomes a bare RET write.
  trampoline  detail::TrampolineBackup is two words in sTrampolinePool: the target's original word copied VERBATIM
         (no relocation: Trampoline.h "TODO: Relocate instruction, or at least abort if instruction needs to be
         relocated") and `B target+4`. Backups are 8-byte entries, the first at the pool start, executed from an RX
         alias of the pool (0x30 entries, config/config.cmake TRAMPOLINE_POOL_SIZE). The generator must run the site's
         ORIGINAL word: a hook is only sound where that word does not need relocating (entry words: stp, sub sp, ...).
  patch  hk::hook::writeBranch*/writeBranchLink* (InstrUtil.h: one b/bl word) and hk::hook::a64::assemble<"...">(
  ...).installAt*(...) (hk/hook/a64/Assembler.h AsmBlock: one word per instruction). A mid-function patch replaces a
         game instruction the mod does NOT re-execute: the generator must run the mod side inside the game function
         (its arguments, `lr` = the target), then continue with the instruction the patch replaced (the live word the
         check reads); a nop replaces a game instruction with none.
  data   No data write: every installAt* in the tree is a code write. `module->writeRo` outside LibHakkun's own hook
         writers is the mod writing its own module (diag.cpp's crash-report strings), listed in self_writes.
CONDITIONS: "when" is "always" for installs reached from hkMain on every boot; otherwise it says where it runs ("when
  the gameSystemInit hook runs (installed inside its replacement, not at boot)", "when insertCustomThingsInFactory()
  runs (hkMain, at boot)", "always; installed by tryInstallBootstrapHook() ..."). All of them are sites: the generator
  compiles the check, the write itself happens when the condition holds.
SYMBOLS: syms/**/*.sym (the sail symbol DB) resolved as sail resolves them for the loaded game version: a bare name is
  a dynamic (relocation) symbol, `= 0xOFF` an immediate in that module, `= "mangled"` a dynamic alias, `name + 0xN`
  arithmetic. Versioned names resolve only when the loaded version (100 = game 1.0.0) is listed; a name listed twice
  without versions binds to the last definition (sail's table holds one entry per name, marked "imprecise").
  syms/redirects.sym `R_` aliases resolve recursively to the base mangled symbol plus addend, or to a raw main offset.
  sail resolves an R_ at build time, so an alias can name a symbol syms/ does not list (syms/ is not the whole
  dynsym): the manifest keeps the exact name (marked "dynamic") and the generator resolves it from that module's
  dynamic symbol table.
UNRESOLVED: every install call whose target is a pointer expression (installAtPtr), a variable instead of a literal
  offset, a literal symbol the sym DB cannot resolve, or an assemble block nobody installs stops the run with its
  file:line. LibHakkun's and the addons' own generic template code (sys/) is not an install: its installAt*(expr)
  overloads are what the release's own calls are checked against.

HOW TO ADD A RELEASE (e.g. SMOO-Plus SR-1.0.0, the next release family, for game 1.0.0)
  1. Get the release's source at its tag or commit: git clone https://github.com/SMOO-Plus/SMOO-Plus, check out the
     tag, `git submodule update --init` so sys/hakkun and sys/addons are the release's own. Note the commit.
  2. sha256sum the release's `subsdk4` (from its release archive): that is the file the recomp loads.
  3. Read what the release pins: config/config.cmake (TRAMPOLINE_POOL_SIZE), sys/hakkun's hook headers (Trampoline.h,
     Replace.h, InstrUtil.h, Assembler.h) and sys/addons' installers. If a hook writes more than one word, a
     different branch shape, or a new kind of write (data, rodata, a pointer table), the format changes: update
     HOOK_WORDS / the write forms / NOTES, and this doc, first.
  4. Set RELEASE, COMMIT and SUBSDK4_SHA256 below (OUT_DIR + RELEASE make the --out default), run
     `python3 tools/mod_sites.py --src <tree>`. It exits 1 and lists every call it cannot resolve with its file:line:
     add the install shape (a writer in BRANCH_WRITERS, a new .installAt* in the walker, a hook variable to
     MOD_VARIABLES) - never drop a site.
  5. Check the summary: the counts per module/kind/write, the hook count against the mod's binary (~54 trampolines,
     ~6 replaces, ~50 mid-function patches for 0.6.0-pre per docs/SMOO-PLUS-PORT.md; LibHakkun's pool allows 0x30
     trampolines), and every "when". Add the release's known sites to tools/test_mod_sites.py EXPECTED and run
     `python3 tools/test_mod_sites.py --src <tree> --json <out>`.
  6. For another game version (1.4.1): set GAME_VERSION_KEY / GAME_VERSION (a config/VersionList.sym key), check
     that every symbol in the sites lists that version (the generator refuses one that does not), and keep the
     release's manifest in its own file: it is selected by the subsdk4 hash.
  7. Commit data/mods/smoo-plus/<release>.json with the source commit it came from, so the JSON and the binary it
     describes land together.
"""
import argparse
import bisect
import json
import os
import re
import sys

COMMIT = '48ec5e965c198cd593ba6d4f880a1e14d596ea29'
SUBSDK4_SHA256 = '03065ed42408b9f6885569ccef6a71ae6c4f27d878834f4f3bcc9bd07cf45ed8'
RELEASE = '0.6.0-pre'
OUT_DIR = 'data/mods/smoo-plus'

# The game the manifest is for: config/VersionList.sym version key (@smo 100), its name, and the main module's name.
GAME_VERSION_KEY = '100'
GAME_VERSION = '1.0.0'
GAME_MODULE = 'main'
GAME_MODULE_NAMES = ('smo', 'rtld')
GAME_SYM_MODULE = 'smo'

# LibHakkun @ d1822702 (the mod's sys/) with config/config.cmake TRAMPOLINE_POOL_SIZE 0x30.
HOOK_WORDS = 1
BACKUP_WORDS = 2
TRAMPOLINE = ('2 words per hook: the target\'s original word copied verbatim (not relocated: Trampoline.h "TODO: '
              'Relocate instruction") then `B target+4` (makeB(from = backup+4, to = target+4)); backups are 8-byte '
              'entries of sTrampolinePool (0x30 entries, config/config.cmake), the first at the pool start, executed '
              'from an RX alias of the pool. `orig` of an HkTrampoline jumps there, so it runs the original word and '
              'then returns to target+4. HkReplace has no backup: its original is never re-run.')

# Hook variables a release adds and this file does not declare: name -> (kind, template arguments, declared where).
# The template arguments put the result type first (a void result writes a RET over the target). Listing one keeps
# the run going even where its declaration is not in the tree; none is needed for 0.6.0-pre.
MOD_VARIABLES = {}

HOOK_CLASSES = ('HkTrampoline', 'HkTrampolineVarArgs', 'HkReplace', 'HkReplaceVarArgs')
# LibHakkun's own writers (their writeRo is the hook write and a site above, not a write of their own)
HAKKUN_HEADERS = ('sys/hakkun/include/hk/hook/InstrUtil.h', 'sys/hakkun/include/hk/hook/Replace.h',
                  'sys/hakkun/include/hk/hook/Trampoline.h', 'sys/hakkun/include/hk/hook/a64/Assembler.h')
TRAMPOLINE_CLASSES = ('HkTrampoline', 'HkTrampolineVarArgs')

INSTALLERS = re.compile(r'installAt(Sym|MainOffset|Offset|Ptr)\s*(?:<\s*(?:"([^"]*)"|([^>]*))>)?\s*\(')
INSTALLER_AFTER = re.compile(r'\s*\.\s*(installAt(?:Sym|MainOffset|Offset|Ptr))\s*(?:<\s*(?:"([^"]*)"|([^>]*))>)?\s*\(')
# One pass, left to right, over every call that writes code into a module:
#   group 1  hk::hook::writeBranch*/writeBranchLink* (group 2 = its <"symbol">); a declaration (no call) is skipped
#   group 3  hk::hook::a64::assemble<"..."> or group 5 assemble<R"(...)">, followed by .installAt*
WRITER = re.compile(
    r'\b(?:hk::hook::)?(?:'
    r'(writeBranch(?:Link)?(?:AtSym|AtMainOffset|AtPtr)?)\s*(?:<\s*"([^"]*)"\s*>)?\s*'
    r'(?![^(]*\b(?:Result|auto)\b[^;{}]*=[^;{}]*;)\('
    r'|a64::assemble\s*<\s*(?:"([^"]*)"|(R)"([^"]*)")\s*(?:,\s*[^>]*)?>\s*\(\s*\)'
    r')')

BRANCH_WRITERS = {
    'writeBranch': 'b', 'writeBranchAtSym': 'b', 'writeBranchAtMainOffset': 'b', 'writeBranchAtPtr': 'b',
    'writeBranchLink': 'bl', 'writeBranchLinkAtSym': 'bl', 'writeBranchLinkAtMainOffset': 'bl',
    'writeBranchLinkAtPtr': 'bl',
}

SPECIAL_REGS = {'sp': 31, 'wsp': 31, 'xzr': 31, 'wzr': 31, 'fp': 29, 'lr': 30, 'x31': 31, 'w31': 31}

HOOK_DECL = re.compile(r'\b(HkTrampolineVarArgs|HkTrampoline|HkReplaceVarArgs|HkReplace)\s*<')
HOOK_ASSIGN = re.compile(r'\b([A-Za-z_]\w*)\s*=\s*(?:hk::hook::)?(trampoline|replace)\s*[(<]')
LAMBDA_VOID = re.compile(r'\[\s*\]\s*\([^)]*\)\s*->\s*void\b')
# A function head at the start of a line: the name, one balanced argument list (no nested parentheses), the rest of
# the declaration (const, noexcept), then '{' on the same line. The argument list cannot contain '(', ';' or '{',
# and no head spans two lines, so the engine reads each line once.
FUNC_HEAD = re.compile(r'^([^;{}()\n]*?)([A-Za-z_]\w*)[ \t]*\([^;{}()\n]*\)[^;{}()\n]*\{', re.M)
KEYWORDS = set('if else for while do switch case return sizeof throw new delete catch try'.split())


class ResolveError(Exception):
    pass


def parse_int(text):
    return int(text.strip().lstrip('#').rstrip('uUlL'), 0)


def encode(mnemonic, ops):
    """The word hk::hook::a64::assemble writes for one instruction (Assembler.h IInstr::assemble)."""
    if mnemonic == 'nop' and not ops:
        return 0xD503201F
    if mnemonic == 'ret' and len(ops) <= 1:
        return 0xD65F0000 | ((reg_number(ops[0]) if ops else 30) << 5)
    if mnemonic in ('br', 'blr') and len(ops) == 1:
        return (0xD61F0000 if mnemonic == 'br' else 0xD63F0000) | (reg_number(ops[0]) << 5)
    if mnemonic == 'svc' and len(ops) == 1:
        imm = parse_int(ops[0])
        if not 0 <= imm < 1 << 16:
            raise ValueError('svc immediate out of range')
        return 0xD4000001 | (imm << 5)
    if mnemonic in ('mov', 'movz', 'movn') and len(ops) == 2:
        rd = reg_number(ops[0])
        width = 32 if ops[0][0].lower() == 'w' else 64
        try:
            imm = parse_int(ops[1]) & ((1 << width) - 1)
        except ValueError:
            rn = reg_number(ops[1])
            if mnemonic != 'mov':
                raise ValueError('movz/movn take an immediate')
            if rd == 31 or rn == 31:
                return 0x91000000 | ((1 if width == 64 else 0) << 31) | (rd << 5) | rn   # add rd, rn|sp, #0
            if width == 32:
                return 0x2A0003E0 | (rd << 16) | (rn << 5)                                # orr wd, wzr, wm
            return 0xAA0003E0 | (rd << 16) | (rn << 5)                                    # orr xd, xzr, xm
        if mnemonic == 'mov':
            # AssembleMov: movz, or movn when the complement has fewer set bits (Assembler.h MovImm).
            if bin(imm).count('1') > bin(imm ^ ((1 << width) - 1)).count('1'):
                mnemonic, imm = 'movn', imm ^ ((1 << width) - 1)
            else:
                mnemonic = 'movz'
        base = 0xD2800000 if mnemonic == 'movz' else 0x92800000
        if width == 32:
            base ^= 0x80000000
        for hw in (0, 16):
            if imm & 0xFFFF << hw:
                if imm & ~(0xFFFF << hw):
                    raise ValueError(f'{mnemonic} immediate spans more than 16 bits: {imm:#x}')
                return base | (hw // 16 << 21) | ((imm >> hw) & 0xFFFF) << 5 | rd
        return base | rd
    raise ValueError(f'form not supported: {mnemonic} {" ".join(ops)}')


def reg_number(token):
    token = token.lower()
    if token in SPECIAL_REGS:
        return SPECIAL_REGS[token]
    m = re.fullmatch(r'([xw])(\d+)', token)
    if not m or int(m.group(2)) > 30:
        raise ValueError(f'not a register: {token}')
    return int(m.group(2))


def assemble(text):
    """(instruction texts, words) of hk::hook::a64::assemble<"...">: one instruction per line or `;`, comma operands."""
    insns, words = [], []
    for line in re.split(r'[;\n]', text):
        line = line.strip()
        if '{}' in line:
            raise ValueError('argument placeholders are not supported')
        tokens = line.split(None, 1)
        if not tokens:
            continue
        mnemonic = tokens[0].lower()
        ops = [re.sub(r'\s+', '', op) for op in tokens[1].split(',')] if len(tokens) > 1 else []
        insns.append(' '.join([mnemonic] + ops))
        words.append(encode(mnemonic, ops))
    if not words:
        raise ValueError('empty assemble block')
    return insns, words


class Syms:
    """syms/**/*.sym + config/VersionList.sym: names -> module/version/offset, aliases -> base + addend or offset."""

    def __init__(self, src):
        self.src = src
        self.defs = {}          # name -> [(module, versions or None, offset or None, path)]
        self.aliases = {}       # R_ name -> (right side tokens, path)
        self.module_defs = {}   # module -> {line: name and right side} of what it defines or aliases
        self.build_ids = {}     # (module, version key) -> build id
        self.modules = self._version_list(os.path.join(src, 'config', 'VersionList.sym'))
        for module, versions in self.modules.items():
            for key, build in versions:
                if key == GAME_VERSION_KEY:
                    self.build_ids[(module, key)] = build
        for directory, dirs, names in os.walk(os.path.join(src, 'syms')):
            dirs.sort()
            for name in sorted(names):
                if name.endswith('.sym'):
                    self._parse(os.path.join(directory, name))

    @staticmethod
    def clean(line):
        for marker in ('//', '#'):
            pos = line.find(marker)
            if pos >= 0:
                line = line[:pos]
        return line.split()

    @classmethod
    def _version_list(cls, path):
        modules, current = {}, None
        with open(path) as f:
            for line in f:
                parts = cls.clean(line)
                if not parts:
                    continue
                if parts[0].startswith('@'):
                    current = parts[0][1:]
                    modules.setdefault(current, [])
                elif current and len(parts) == 3 and parts[1] == '=':
                    modules[current].append((parts[0], parts[2]))
        return modules

    def rel(self, path):
        return os.path.relpath(path, self.src).replace(os.sep, '/')

    def _parse(self, path):
        module, versions = None, None
        with open(path) as f:
            for line in f:
                parts = self.clean(line)
                if not parts:
                    continue
                if parts[0].startswith('@'):
                    head = parts[0][1:].split(':')
                    module = head[0]
                    versions = [v for v in head[1].split(',') if v] if len(head) > 1 else None
                    if module not in self.modules:
                        raise ResolveError(f'{self.rel(path)}: module @{module} is not in config/VersionList.sym')
                    continue
                if module is None:
                    raise ResolveError(f'{self.rel(path)}: symbol before a @module header: {parts[0]}')
                name, rhs = parts[0], parts[2:]
                self.module_defs.setdefault(module, set()).add(' '.join([name] + rhs))
                if name.startswith('R_'):
                    if not rhs:
                        raise ResolveError(f'{self.rel(path)}: empty alias {name}')
                    self.aliases[name] = (rhs, path)
                elif len(rhs) == 1 and rhs[0].lower().startswith('0x'):
                    self.defs.setdefault(name, []).append((module, versions, int(rhs[0], 16), path))
                elif not rhs:
                    self.defs.setdefault(name, []).append((module, versions, None, path))
                elif len(rhs) == 3 and rhs[1] in ('+', '-'):
                    self.aliases[name] = (rhs, path)
                else:
                    raise ResolveError(f'{self.rel(path)}: unsupported symbol line: {line.strip()}')

    def build_id(self, module, version_key):
        return self.build_ids.get((module, version_key))

    def pick(self, name):
        """The (module, versions, offset, path) sail resolves for the loaded game version."""
        candidates = self.defs[name]
        for candidate in candidates:
            if candidate[1] and GAME_VERSION_KEY in candidate[1]:
                return candidate
        versionless = [c for c in candidates if c[1] is None]
        if versionless:
            return versionless[-1]
        raise ResolveError(f'{name}: listed only for {sorted({v for c in candidates for v in c[1] or []})}, '
                           f'not {GAME_SYM_MODULE}:{GAME_VERSION_KEY}')

    def resolve(self, name, seen=()):
        """(module, symbol or None for a raw offset, addend, sym path) for a syms name or R_ alias."""
        if name in seen:
            raise ResolveError(f'alias cycle through {name}')
        if name in self.defs:
            module, _, offset, path = self.pick(name)
            return (module, None, offset, path) if offset is not None else (module, name, 0, path)
        if name in self.aliases:
            rhs, path = self.aliases[name]
            if len(rhs) == 1 and rhs[0].startswith('"'):
                try:
                    return self.resolve(rhs[0].strip('"'), seen + (name,))
                except ResolveError:
                    if not alias_symbol(self, name):
                        raise
                    return GAME_SYM_MODULE, alias_symbol(self, name), 0, path
            if len(rhs) == 1 and rhs[0].lower().startswith('0x'):
                return GAME_SYM_MODULE, None, int(rhs[0], 16), path
            if len(rhs) == 3 and rhs[1] in ('+', '-'):
                try:
                    module, symbol, addend, sym_path = self.resolve(rhs[0], seen + (name,))
                except ResolveError:
                    if not alias_symbol(self, name):
                        raise
                    return GAME_SYM_MODULE, alias_symbol(self, name), int(rhs[2], 16) * (-1 if rhs[1] == '-' else 1), path
                return module, symbol, addend + int(rhs[2], 16) * (-1 if rhs[1] == '-' else 1), sym_path
            raise ResolveError(f'{self.rel(path)}: unsupported alias right side: {" ".join(rhs)}')
        raise ResolveError(f'symbol not found in syms/: {name}')


def strip_comments(text):
    """Blank // and /* */ comments, keeping newlines and string literals so line numbers stay valid."""
    out, i, n = [], 0, len(text)
    while i < n:
        if text.startswith('//', i):
            j = text.find('\n', i)
            j = n if j < 0 else j
            out.append(' ' * (j - i))
            i = j
        elif text.startswith('/*', i):
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r'[^\n]', ' ', text[i:j]))
            i = j
        elif text[i] in '"\'':
            quote, j = text[i], i + 1
            while j < n and text[j] != quote:
                j += 2 if text[j] == '\\' else 1
            j = min(j + 1, n)
            out.append(text[i:j])
            i = j
        else:
            out.append(text[i])
            i += 1
    return ''.join(out)


def match_close(text, start):
    """Index of the ')' closing the '(' at text[start]."""
    depth = 0
    for i in range(start, len(text)):
        if text[i] == '(':
            depth += 1
        elif text[i] == ')':
            depth -= 1
            if depth == 0:
                return i
    raise ResolveError('unbalanced parentheses')


def split_args(text):
    args, depth, current = [], 0, ''
    for ch in text:
        if ch in '([{':
            depth += 1
        elif ch in ')]}':
            depth -= 1
        if ch == ',' and depth == 0:
            args.append(current.strip())
            current = ''
        else:
            current += ch
    if current.strip():
        args.append(current.strip())
    return args


class Source:
    def __init__(self, path, rel):
        self.rel = rel
        with open(path, errors='replace') as f:
            raw = f.read()
        self.text = strip_comments(raw)
        self._function_list = None
        self._function_starts = []

    def line(self, pos):
        return self.text.count('\n', 0, pos) + 1

    def where(self, pos):
        return f'{self.rel}:{self.line(pos)}'

    def functions(self):
        return [(m.start(), m.group(2)) for m in FUNC_HEAD.finditer(self.text) if m.group(2) not in KEYWORDS]

    def function_at(self, pos):
        """(name, start) of the function body that contains pos; bisect over the cached heads."""
        self.function_list()
        index = bisect.bisect_right(self._function_starts, pos) - 1
        return self._function_list[index] if index >= 0 else ('file scope', 0)

    def function_list(self):
        if self._function_list is None:
            starts = [0] + [start for start, _ in self.functions()]
            names = ['file scope'] + [name for _, name in self.functions()]
            self._function_list = list(zip(names, starts))
            self._function_starts = starts
        return self._function_list

    def libhakkun(self):
        """LibHakkun's or an addon's own source (sys/): its hooks are the generic templates, and a line of its own
        library code without a hook before installAt* is not an install."""
        return self.rel.startswith('sys/')

    def angle_end(self, start):
        depth = 0
        for i in range(start, len(self.text)):
            if self.text[i] == '<':
                depth += 1
            elif self.text[i] == '>':
                depth -= 1
                if depth == 0:
                    return i
        raise ResolveError(f'{self.rel}: unbalanced angle brackets at line {self.line(start)}')

    def hook_kinds(self):
        """Hook variable -> ('trampoline'|'replace', decl start, decl end, template arguments)."""
        kinds = {}
        for m in HOOK_DECL.finditer(self.text):
            end = self.angle_end(m.end() - 1)
            name = re.search(r'([A-Za-z_]\w*)\s*(?:=|;)', self.text[end + 1:])
            if name:
                kind = 'trampoline' if m.group(1) in TRAMPOLINE_CLASSES else 'replace'
                kinds[name.group(1)] = (kind, m.start(), end + 1 + name.start(), self.text[m.end():end])
        for m in HOOK_ASSIGN.finditer(self.text):
            end = match_close(self.text, m.end() - 1)
            kinds[m.group(1)] = (m.group(2), m.start(), end + 1, '')
        return kinds


class Walker:
    """Every install call in src/, include/ and sys/ (the mod's own code, its addons included)."""

    def __init__(self, src, syms):
        self.src = src
        self.syms = syms
        self.sites = []
        self.self_writes = []
        self.unresolved = []
        self.installs = 0
        self.defined = set()
        self.called = {}
        self.declared_at = {}   # hook variable -> source.where of its declaration (MOD_VARIABLES reporting)
        self.declared = {}   # hook variable -> (kind, template arguments)

    def files(self):
        for root in [os.path.join(self.src, d) for d in ('src', 'include')] + [os.path.join(self.src, 'sys')]:
            if not os.path.isdir(root):
                continue
            for directory, dirs, names in os.walk(root):
                dirs[:] = sorted(d for d in dirs if d not in ('sail', 'res', 'nix', '.github'))
                for name in sorted(names):
                    if name.endswith(('.cpp', '.hpp', '.h', '.cc', '.cxx')):
                        path = os.path.join(directory, name)
                        yield path, os.path.relpath(path, self.src).replace(os.sep, '/')

    def run(self):
        sources = list(self.files())
        for path, rel in sources:
            source = Source(path, rel)
            for _, fn in source.functions():
                self.defined.add(fn)
            current, uses = None, None
            for m in re.finditer(r'\b([A-Za-z_]\w*)\s*\(', source.text):
                fn, start = source.function_at(m.start())
                if start != current:
                    current, uses = start, self.called.setdefault((rel, fn), {})
                uses.setdefault(m.group(1), []).append(source.where(m.start()))
            for name, (kind, start, _, args) in source.hook_kinds().items():
                self.declared.setdefault(name, (kind, args))
                self.declared_at.setdefault(name, source.where(start))
        for path, rel in sources:
            self.scan(Source(path, rel))
        self.sites.sort(key=sort_key)
        self.self_writes.sort(key=lambda w: w['source'])
        return self

    def undefined_calls(self):
        """The functions the tree calls at boot and does not define, split in two: "game" (names sail binds, `_Z...`
        mangled: they come from the game's own modules, not a site) and "other" (libc, ImGui, NVN: from nmain, the
        mod's own imports)."""
        out = {'game': {}, 'other': {}}
        for (path, caller), uses in self.called.items():
            for name, lines in uses.items():
                if name in self.defined or name in NOT_CALLS or name.startswith(('HK_', '_HK')) or name.isupper():
                    continue
                bucket = out['game' if name.startswith('_Z') else 'other']
                bucket.setdefault(name, {}).setdefault(path, lines[0])
        return {k: [(name, sorted(paths.items())) for name, paths in sorted(v.items())] for k, v in out.items()}

    def scan(self, source):
        self.scan_writers(source)
        self.scan_installers(source)
        self.scan_write_ro(source)

    def scan_writers(self, source):
        """hk::hook::writeBranch*(...) calls and hk::hook::a64::assemble<"...">(...).installAt*(...) blocks, left to
        right. scan_installers then reads a hook variable's own .installAt*(...): handled marks what was consumed."""
        text = source.text
        self.handled = set()      # offsets of the install calls these writers own
        for m in WRITER.finditer(text):
            if m.group(1) is not None:
                self.scan_branch_writer(source, m)
                continue
            self.handled.add(m.start())
            pos = m.start()
            text_asm = m.group(3) if m.group(3) is not None else m.group(5)
            if not INSTALLER_AFTER.match(text, m.end()):
                # an assembled block nobody installs writes nothing (dead code: a commented-out install, a
                # LibHakkun template), listed in self_writes so it is not mistaken for a site
                line = text[text.rfind('\n', 0, pos) + 1:text.find('\n', pos)]
                if 'hk::hook::a64::assemble' in line or 'a64::assemble<' in line:
                    self.fail(source, pos, 'hk::hook::a64::assemble', 'an assembled block nobody installs')
                else:
                    self.self_writes.append({'source': source.where(pos), 'write': 'none',
                                             'note': f'an assembled block nobody installs, no write: {line.strip()[:100]}'})
                continue
            self.installs += 1
            try:
                insns, words = assemble(text_asm)
            except ValueError as error:
                self.fail(source, pos, 'hk::hook::a64::assemble', str(error))
                continue
            call = INSTALLER_AFTER.match(text, m.end())
            self.handled.add(call.start())
            self.add(source, pos, self.target(source, call, pos), 'patch', 'insn:' + '; '.join(insns), len(words),
                     insns=insns if len(insns) > 1 else None, words_value=words)

    def scan_branch_writer(self, source, m):
        """hk::hook::writeBranch*/writeBranchLink*(...): one b/bl word at a symbol, a main offset or a pointer."""
        text = source.text
        name = m.group(1)
        self.installs += 1
        pos = m.start()
        self.handled.add(pos)
        try:
            close = match_close(text, m.end() - 1)
        except ResolveError as error:
            self.fail(source, pos, name, str(error))
            return
        args = split_args(text[m.end():close])
        if name.endswith('AtSym'):
            self.add(source, pos, self.sym_target(source, pos, m.group(2), name), 'patch', BRANCH_WRITERS[name], 1)
        elif name.endswith('AtMainOffset'):
            self.add(source, pos, self.main_offset(source, pos, args, name), 'patch', BRANCH_WRITERS[name], 1)
        elif not source.libhakkun():
            self.fail(source, pos, name, f'{name}({args[0] if args else ""}) takes a pointer, not a symbol or offset')

    def scan_installers(self, source):
        """A hook variable's own .installAt*(...): target, kind (from any file), result type. The writers' own
        .installAt* calls (already in handled) are skipped: they are the a64::assemble sites."""
        text = source.text
        for m in INSTALLERS.finditer(text):
            if m.start() in self.handled:
                continue
            self.handled.add(m.start())
            start = text.rfind(';', 0, m.start())
            if start < 0:
                continue      # the template's own declaration/definition (LibHakkun, NvnBootstrapOverride.cpp): no
                              # statement before it, so there is no hook it could be installed on
            tail = text[start + 1:m.start()]
            name = receiver_of(tail)
            writer = next((w for w in WRITER.finditer(text, start + 1, m.start())), None)
            if not name and writer and 'assemble<' in text[writer.start():writer.end()]:
                continue      # hk::hook::a64::assemble<"...">().installAt*: the writer's own site, already handled
            if not name:
                if tail.rstrip().endswith('})'):
                    name = 'ret'          # hk::hook::replace([]() -> void {...}).installAt*: a RET in place
                elif 'trampoline(' in tail or 'assemble<' not in tail:
                    name = 'trampoline'   # hk::hook::trampoline(...).installAt*: made in the same statement
            if not name:
                if not source.libhakkun():
                    self.fail(source, m.start(), m.group(1), 'no hook variable before installAt')
                continue
            if name not in self.declared and name not in HOOK_CLASSES and name not in ('ret', 'trampoline') \
                    and name not in MOD_VARIABLES:
                self.fail(source, m.start(), m.group(1), f'"{name}" is not a hook variable declared in this tree')
                continue
            self.installs += 1
            target = self.target(source, m, m.start())
            if target is None:
                continue
            kind, args = self.declared.get(name, ('replace', '')) if name != 'trampoline' else ('trampoline', '')
            if name == 'ret' or (name == 'replace' and self.void_result(args, tail)):
                write = 'ret'      # no stub: LibHakkun writes RET over the target
            else:
                write = kind
            site = self.add(source, m.start(), target, 'hook', write, HOOK_WORDS)
            if site and name in MOD_VARIABLES:
                site['declared_in'] = self.declared_at.get(name)

    @staticmethod
    def void_result(args, statement):
        """A replace whose result type is void: HkReplace<void, ...>, or replace([]() -> void {...})."""
        if args and args.split(',')[0].strip() == 'void':
            return True
        return 'void' in statement and re.search(r'->\s*void', statement) is not None

    def scan_write_ro(self, source):
        """`module->writeRo(...)` = memcpy into a module's RW alias: LibHakkun's hook writers write the game's .text
        through it and are their sites above; everything else writes the mod's own module (the R prompts)."""
        for m in re.finditer(r'\b([A-Za-z_]\w*)\s*(?:->|\.)\s*writeRo\s*(?:<[^>]*>)?\s*\(', source.text):
            if source.rel in HAKKUN_HEADERS:
                continue
            fn, _ = source.function_at(m.start())
            if fn == 'setAbortMsg':
                self.self_writes.append({'source': source.where(m.start()), 'write': 'rodata',
                                         'note': 'diag.cpp setAbortMsg: the mod\'s own dynsym and strtab '
                                                 '(getSelfModule), used by BreakWithMessage for the crash report'})
            else:
                self.self_writes.append({'source': source.where(m.start()), 'write': 'rodata',
                                         'note': f'module->writeRo in {fn}: the mod\'s own module, not game code'})

    # ---- targets and sites -----------------------------------------------------------------------------------------
    def fail(self, source, pos, call, reason):
        """An install call whose target is not a symbol or literal offset. LibHakkun's own generic template code under
        sys/ is not an install: its installAt*(expr) overloads are what a release's own calls are checked against."""
        if not source.libhakkun():
            self.unresolved.append({'source': source.where(pos), 'call': call, 'reason': reason})

    def target(self, source, call, pos):
        if source.libhakkun() and call.group(1) in ('Ptr', 'Offset'):
            return None      # LibHakkun's own template code, overriding the generic installAt*
        name = call.group(1)
        method = name.removeprefix('installAt')
        symbol = (call.group(2) or call.group(3)) if method == 'Sym' else None
        if method == 'Sym':
            return self.sym_target(source, pos, symbol, 'installAtSym')
        if method == 'MainOffset':
            args = split_args(source.text[call.end():match_close(source.text, call.end() - 1)])
            return self.main_offset(source, pos, args, 'installAtMainOffset')
        if not source.libhakkun():
            self.fail(source, pos, f'installAt{method}', 'takes a pointer, not a symbol or offset')
        return None

    def main_offset(self, source, pos, args, call):
        if args and re.fullmatch(r'[A-Za-z_]\w*', args[0]):
            if source.libhakkun():
                return None  # LibHakkun's own template: installAtMainOffset(ptr offset)
            self.fail(source, pos, call, f'offset is a variable, not a literal: {args[0]}')
            return None
        if args and re.fullmatch(r'0x[0-9a-fA-F]+', args[0]):
            return {'_module': GAME_MODULE, 'offset': int(args[0], 16)}
        self.fail(source, pos, call, f'target is not a literal offset: {args[0] if args else ""!r}')
        return None

    def sym_target(self, source, pos, symbol, call):
        if not symbol or re.search(r'\s', symbol):
            if not source.libhakkun():
                self.fail(source, pos, call, f'target is not a literal symbol name: {symbol!r}')
            return None      # LibHakkun's own template: installAtSym<Symbol>()
        try:
            module, name, addend, path = self.syms.resolve(symbol)
        except ResolveError as error:
            self.fail(source, pos, call, f'<"{symbol}">: {error}')
            return None
        target = {'_module': GAME_MODULE if module in GAME_MODULE_NAMES else module,
                  '_symfile': self.syms.rel(path)}
        if name is None:
            target['offset'] = addend
        else:
            target['symbol'] = name
            if addend:
                target['addend'] = addend
            if name in self.syms.defs:
                _, versions, _, _ = self.syms.pick(name)   # raises unless the name lists game 1.0.0
                if versions is None and len(self.syms.defs[name]) > 1:
                    target['_imprecise'] = (f'{name} is listed {len(self.syms.defs[name])} times without versions in '
                                            f'{target["_symfile"]}; the mod binds the last definition')
            elif not name.startswith('_'):
                target['_dynamic'] = (f'syms/ does not list {name} (only the R_ alias names it): a dynamic symbol of '
                                      f'{module}, bound at load time from that module\'s dynamic symbol table')
        if symbol.startswith('R_'):
            target['_alias'] = symbol
        return target

    def add(self, source, pos, target, kind, write, words, insns=None, words_value=None):
        if target is None or '_module' not in target:
            return None
        site = {
            'module': target['_module'],
            'kind': kind,
            'target': {k: v for k, v in target.items() if not k.startswith('_')},
            'write': write,
            'words': words,
            'source': source.where(pos),
            'when': self.when(source, pos),
        }
        site['target'] = {'module': site['module']} | {k: v for k, v in site['target'].items() if k != 'module'}
        if insns:
            site['insns'] = insns
        if words_value:
            site['writes'] = [f'0x{word:08x}' for word in words_value]
        if write in ('trampoline', 'replace', 'ret'):
            site['backup'] = 'trampoline' if write == 'trampoline' else 'none'
        if target.get('_alias'):
            site['alias'] = target['_alias']
        if target.get('_imprecise'):
            site['imprecise'] = target['_imprecise']
        if target.get('_dynamic'):
            site['dynamic'] = target['_dynamic']
        if '_symfile' in target:
            site['symfile'] = target['_symfile']
        symbol = target.get('symbol')
        if symbol:
            home = 'main' if target['_module'] in GAME_MODULE_NAMES else target['_module']
            exports = [mod for mod in ('main', 'sdk')
                       if mod != home and any(export_of(line) == symbol
                                              for module in (GAME_MODULE_NAMES if mod == 'main' else (mod,))
                                              for line in self.syms.module_defs.get(module, ()))]
            if exports:
                site['exports_in'] = exports
        self.sites.append(site)
        return site

    def when(self, source, pos):
        fn, start = source.function_at(pos)
        owner = None
        for m in HOOK_ASSIGN.finditer(source.text):
            end = match_close(source.text, m.end() - 1)
            if m.start() < pos < end:
                owner = m.group(1)
        for m in HOOK_DECL.finditer(source.text):
            if m.start() > pos:
                continue
            end = source.angle_end(m.end() - 1)
            close = source.text.find(';', end)
            if end < pos < close:
                name = re.search(r'([A-Za-z_]\w*)\s*(?:=|;)', source.text[end + 1:])
                if name:
                    owner = name.group(1)
        if owner:
            return f'when the {owner} hook runs (installed inside its replacement, not at boot)'
        if fn == 'insertCustomThingsInFactory':
            return 'when insertCustomThingsInFactory() runs (hkMain, at boot)'
        if fn == 'hkMain':
            return 'always'
        callers = {f'{path}:{next(name for name, uses in uses.items() if uses)}'
                   for (path, caller), uses in self.called.items() if caller == fn and path != source.rel}
        if fn == 'file scope':
            return 'always' if not callers else \
                f'when the file is initialised ({", ".join(sorted(callers))} calls it)'
        return (f'always; installed by {fn}() in {source.where(start)}' if not callers else
                f'when {fn}() runs (called from {", ".join(sorted(callers))})')


def receiver_of(head):
    """The hook an .installAt*(...) call is made on, from the text between the previous ';' and the call: the
    identifier before the last '.' (obj.installAt*), or "trampoline"/"replace" for hk::hook::trampoline([]...)."""
    head = head.strip()
    if head.endswith('.'):
        before = head[:-1].rstrip()
        end = len(before)
        while end and (before[end - 1].isalnum() or before[end - 1] == '_'):
            end -= 1
        name = before[end:]
        if name:
            return name
    if 'trampoline(' in head or 'replace(' in head:
        return 'trampoline' if head.rfind('trampoline(') > head.rfind('replace(') else 'replace'
    return ''


def alias_symbol(syms, name):
    """The mangled name an R_ alias spells for a symbol syms/ does not list (its DB is not the whole dynsym): the right
    side is one quoted name, or `R_y + 0xN` whose R_y is one. sail resolves the alias at build time, so the source has
    the exact name; the generator finds it in the module's dynamic symbol table."""
    rhs = syms.aliases.get(name, (None, None))[0]
    if not rhs:
        return None
    token = rhs[0]
    if token.startswith('"') and token.endswith('"') and len(token) > 2:
        token = token[1:-1]
    elif token.startswith('R_'):
        return alias_symbol(syms, token)
    if not token.startswith('_'):
        return None      # a bare name is dynamic by definition (sail binds it from the dynsym)
    return token


def export_of(line):
    """The name a syms line makes visible to the module's exports: a bare (dynamic) symbol, or the target of `= "x"`."""
    parts = line.split()
    if len(parts) == 1:
        return parts[0]
    if len(parts) == 3 and parts[2].startswith('"'):
        return parts[2].strip('"')
    return None


def sort_key(site):
    """Module, then target (a symbol by name and addend; raw offsets last, by value), then kind, write, source."""
    target = site['target']
    address = (0, target['symbol'], target.get('addend', 0), 0) if 'symbol' in target else (1, '', 0, target['offset'])
    return (site['module'], address, site['kind'], site['write'], site['source'])


NOTES = ('Read from the mod\'s pinned LibHakkun (sys @ d1822702, sys/addons) and its source at the release commit.\n'
         'WHAT IS WRITTEN: a hook (HkTrampoline/HkReplace, hk/hook/Trampoline.h, Replace.h) reads one word at its '
         'target and writes one word there - `B <mod function>` (hk/hook/InstrUtil.h writeUnconditionalBranch: imm26, '
         'the pool is in the mod\'s own image, so there is no far branch) - through RoModule::writeRo '
         '(hk/ro/RoModule.cpp:78, an RW alias of the game\'s .text). The trampoline backup is the target\'s original '
         'word copied verbatim (not relocated) then `B target+4`. HkTrampoline keeps the original reachable (orig); '
         'HkReplace loses it. A void replace gets no stub and writes a RET (write "ret").\n'
         'PATCHES: writeBranch*/writeBranchLink* write one b/bl word; hk::hook::a64::assemble<"...">+installAt* '
         'writes one word per instruction ("writes" has the words). A patch at a symbol entry calls the mod at that '
         'entry; a patch with an addend or a raw offset is mid-function and replaces an instruction the mod does not '
         're-execute: the generator must run the mod side inside the game function and then continue with the '
         'instruction the patch replaced (it is the live word the check reads); a nop replaces it with none.\n'
         'CONDITIONAL: "when" is "always" for installs from hkMain on every boot; otherwise it names what installs it '
         '(nn::socket::Initialize is hooked from inside the GameSystem::init hook, after the game has booted; the Nvn '
         'addon installs nvnBootstrapLoader from tryInstallBootstrapHook, called at the end of hkMain). \n'
         'SYMBOLS: syms/**/*.sym as sail resolves them for game 1.0.0 (@smo:100, build 3ca12dfaaf9c82da): dynamic '
         'names, immediate offsets, `= "mangled"` aliases and `+ 0xN` arithmetic; R_ redirects give the base mangled '
         'symbol plus addend, or a raw main offset. A name listed twice without versions binds to the last entry '
         '(marked "imprecise"). An R_ alias may spell a name syms/ does not list (syms/ is not the whole dynsym): it '
         'is kept as the symbol and marked "dynamic". "exports_in" names the other modules whose export table carries '
         'the same name: the mod binds those through rtld too, and a lifted build takes them from that module.\n'
         'SELF: writes into the mod\'s own module (diag.cpp abort messages) are in self_writes, not sites.\n'
         'ORDER: sites sorted by module ("main", "sdk"), then target (symbol+addend; raw offsets last), then kind, '
         'write and source: the file is deterministic.')


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    parser.add_argument('--src', default=os.environ.get('SMOO_SRC'), help='SMOO-Plus source tree at the release commit')
    parser.add_argument('--out', default=os.path.join(OUT_DIR, f'{RELEASE}.json'))
    parser.add_argument('--report', action='store_true', help='also print the undefined-call report')
    args = parser.parse_args(argv)
    if not args.src or not os.path.isdir(os.path.join(args.src, 'syms')):
        parser.error('--src must be the SMOO-Plus source tree (syms/ inside)')

    syms = Syms(args.src)
    walker = Walker(args.src, syms).run()

    undefined = {kind: {name: ', '.join(f'{line} ({path})' for path, line in paths[:3]) for name, paths in calls}
                 for kind, calls in walker.undefined_calls().items()}
    manifest = {
        'mod': 'SMOO-Plus',
        'release': RELEASE,
        'commit': COMMIT,
        'subsdk4_sha256': SUBSDK4_SHA256,
        'game': {'version': GAME_VERSION, 'main_build': (syms.build_id(GAME_SYM_MODULE, GAME_VERSION_KEY) or '')[:16]},
        'hook_words': HOOK_WORDS,
        'trampoline': TRAMPOLINE,
        'notes': NOTES,
        'sites': walker.sites,
        'self_writes': walker.self_writes,
        'unresolved': walker.unresolved,
        'report': {'undefined_functions_called_by_the_mod': undefined} if args.report else {},
    }

    counts = {}
    for site in walker.sites:
        key = (site['module'], site['kind'], site['write'].split(':')[0])
        counts[key] = counts.get(key, 0) + 1
    print(f'{len(walker.sites)} sites, {len(walker.self_writes)} self_writes, {walker.installs} install calls')
    for key in sorted(counts):
        print(f'  {key[0]:4} {key[1]:6} {key[2]:10} {counts[key]}')
    if args.report:
        for kind, calls in undefined.items():
            print(f'  undefined {kind} ({len(calls)}):')
            for name, where in calls.items():
                print(f'    {name}  {where}')

    if walker.unresolved:
        print(f'{len(walker.unresolved)} install call(s) with an unresolved target:', file=sys.stderr)
        for entry in walker.unresolved:
            print(f'  {entry["source"]}: {entry["call"]}: {entry["reason"]}', file=sys.stderr)
        return 1

    os.makedirs(os.path.dirname(args.out) or '.', exist_ok=True)
    text = json.dumps(manifest, indent=1) + '\n'
    with open(args.out, 'w', newline='\n') as out:
        out.write(text)
    print(f'-> {args.out}')
    return 0


NOT_CALLS = set('''
if for while switch return sizeof decltype alignof static_cast reinterpret_cast const_cast dynamic_cast new delete
throw catch defined __asm__ asm typeid operator this nullptr true false void bool int unsigned long short char float
double auto const volatile static extern inline template typename struct class enum union namespace using
printf snprintf vsnprintf sscanf memcpy memset memmove strlen strncpy strcmp strstr srand malloc free va_start va_end
va_arg __builtin_memcpy __builtin_memset __builtin_strlen __builtin_strcmp time rand __cxa_guard_acquire
__cxa_guard_release'''.split())


if __name__ == '__main__':
    sys.exit(main())
