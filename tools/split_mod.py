#!/usr/bin/env python3
"""Runtime extraction for an unsplit mod.cpp (a branch made before the split) (Python standard library only).

Run from any directory: python3 tools/split_mod.py --source PATH --output MOD_DIR.
Use the unsplit source from the branch being integrated; member bodies are copied
verbatim. --check checks generated files without writing them. The script refuses
an already split input, missing group boundaries and unfamiliar default arguments.
Class-scope conditional methods and templates stay inline in the private header.
"""
import argparse
import re
from collections import Counter
from pathlib import Path


def masked(text):
    """Blank comments and literals, retaining offsets and newlines."""
    token = re.compile(r'//[^\n]*|/\*.*?\*/|R"([^ ()\\\t\n]{0,16})\(.*?\)\1"|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'', re.S)
    return token.sub(lambda m: ''.join('\n' if c == '\n' else ' ' for c in m[0]), text)


def closing(code, start, left='{', right='}'):
    depth = 0
    for i in range(start, len(code)):
        if code[i] == left:
            depth += 1
        elif code[i] == right:
            depth -= 1
            if depth == 0:
                return i
    raise ValueError('unbalanced ' + left)


# Boundaries are member names rather than line numbers, so nearby branch edits
# follow their feature. No member is cut across translation units.
GROUPS = [
    ('spawn', 'noteHandshake'),
    ('registry', 'patrolGate'),
    ('presence', 'othersStart'),
    ('social', 'aimNow'),
    ('interface', 'routeStart'),
    ('events', 'tickTravel'),
    ('replay', 'replayCallsUsable'),
    ('network', 'send'),
    ('tick', 'tickOnce'),
]


def split(source, include_dir):
    if 'struct Runtime final:ds::Transport {' not in source:
        raise ValueError('expected an unsplit Runtime definition')
    # The original class includes these fragments; resolve from the input branch.
    # Keep their fields/declarations in the fragments, so no inactive duplicate
    # method bodies remain after extraction.
    fragment_names = []
    def expand(m):
        name = m[1]
        fragment_names.append(name)
        return ('// split_mod fragment ' + name + ' begin\n'
                + (include_dir / name).read_text().rstrip('\n')
                + '\n// split_mod fragment ' + name + ' end')
    source = re.sub(r'^#include "(\w+_glue\.inc)"$',
                    expand, source, flags=re.M)
    code = masked(source)
    begin = code.index('struct Runtime final:ds::Transport {')
    namespace_begin = code.index('namespace {')
    brace = code.index('{', begin)
    end = closing(code, brace)
    nested_types = re.findall(r'^    (?:struct|class|enum(?:\s+class)?|using)\s+(\w+)', code[brace+1:end], re.M)
    # Top-level class preprocessor branches stay intact in the header, including
    # their small inline methods; their blocks must not be duplicated in parts.
    scopes = {}
    stack = []
    depth = 0
    for m in re.finditer(r'^.*(?:\n|$)', code[brace+1:end], re.M):
        line = m[0]
        pos = brace + 1 + m.start()
        directive = re.match(r'\s*#\s*(if\w*|else|elif|endif)\b', line)
        if directive and depth == 0:
            kind = directive[1]
            if kind.startswith('if'):
                stack.append(pos)
            elif kind == 'endif':
                stack.pop()
        scopes[pos] = bool(stack)
        depth += line.count('{') - line.count('}')
    methods = []
    i = brace + 1
    # Only a class-scope opening brace after a function parameter list is a
    # method. Nested types, lambdas and aggregate initializers remain untouched.
    while i < end:
        if code[i] == '{':
            close = closing(code, i)
            start = code.rfind('\n', brace, i) + 1
            signature = source[start:i]
            plain = code[start:i]
            for match in re.finditer(r'(?<![\w:])(?P<name>~?\w+)\s*\(', plain):
                if not plain.startswith('    ') or match['name'] in ('if', 'for', 'while', 'switch'):
                    continue
                paren = plain.index('(', match.start('name'))
                try:
                    stop = closing(plain, paren, '(', ')')
                except ValueError:
                    continue
                tail = plain[stop+1:].strip()
                if tail in ('', 'const', 'override', 'const override'):
                    line_start = code.rfind('\n', 0, start) + 1
                    conditional = scopes.get(start, scopes.get(line_start, False))
                    previous = code[:start].rstrip().split('\n')[-1].lstrip()
                    conditional |= 'template' in plain[:paren] or previous.startswith('template') or plain.lstrip().startswith('auto ')
                    methods.append((start, i, close+1, match['name'], conditional, paren, stop))
                    break
            i = close + 1
        else:
            i += 1
    names = [m[3] for m in methods]
    for _, boundary in GROUPS:
        if names.count(boundary) != 1:
            raise ValueError('missing or ambiguous feature boundary: ' + boundary)
    parts = {name: [] for name, _ in GROUPS}
    replacements = []
    group = GROUPS[0][0]
    report = []
    retained = []
    for start, opening, stop, name, conditional, paren, param_stop in methods:
        for label, boundary in GROUPS:
            if name == boundary:
                group = label
        line = source.count('\n', 0, start) + 1
        count = source.count('\n', start, stop) + 1
        if conditional:
            retained.append((name, line, count))
            continue
        signature = source[start:opening]
        declaration = signature.rstrip() + ';'
        replacements.append((start, stop, declaration))
        # Defaults belong only on declarations. All current defaults are scalar
        # expressions; reject unfamiliar ones rather than changing their tokens.
        params = signature[paren+1:param_stop]
        params = re.sub(r'=\s*(?:"(?:\\.|[^"\\])*"|\{\}|std::nullopt|nullptr|true|false|[0-9]+)(?=\s*[,)]|\s*$)', '', params)
        if '=' in masked(params):
            raise ValueError('unsupported default argument in ' + name)
        definition = signature[:paren+1] + params + signature[param_stop:]
        definition = re.sub(r'^    static\s+', '    ', definition)
        definition = re.sub(r'\s+override\b', '', definition)
        definition = re.sub(r'(?<![\w:])' + re.escape(name) + r'(?=\s*\()', 'Runtime::' + name, definition, count=1)
        # The return type precedes Runtime:: and therefore needs qualification.
        result, rest = definition.split('Runtime::' + name, 1)
        for nested in nested_types:
            result = re.sub(r'(?<![:\w])' + nested + r'\b', 'Runtime::' + nested, result)
        definition = result + 'Runtime::' + name + rest
        body = source[opening:stop]
        parts[group].append(definition + body + '\n')
        report.append((group, name, line, count))
    klass = source[begin:end+2]
    for start, stop, replacement in reversed(replacements):
        klass = klass[:start-begin] + replacement + klass[stop-begin:]
    fragments = {}
    for name in fragment_names:
        pattern = (r'// split_mod fragment ' + re.escape(name) + r' begin\n'
                   r'(.*?)\n// split_mod fragment ' + re.escape(name) + r' end')
        def restore(m):
            fragments[name] = m[1] + '\n'
            return '#include "' + name + '"'
        klass, count = re.subn(pattern, restore, klass, flags=re.S)
        if count != 1:
            raise ValueError('class fragment was not preserved: ' + name)
    prefix = source[:namespace_begin]
    helpers = source[namespace_begin+len('namespace {'):begin]
    # Definitions remain together and in their original order in mod.cpp. Only
    # declarations and the two shared types are placed in the private header.
    shared = '''
extern const diag::Host* diagnosticHost;
extern std::string error;
extern std::mutex lifecycle;
void checksum(uint8_t* b,size_t n);
void checksum(ds::Bytes& b);
void safePath(const std::filesystem::path& p);
std::string readConfig(const std::filesystem::path& p);
uint64_t nonce();
uint32_t currentThread();
extern PadShared padShared;
extern std::atomic<bool> chatTyping, spectatingNow, menuOpenNow;
extern std::atomic<unsigned> menuKey;
extern std::atomic<uint64_t> menuKeyFrom, menuKeyUntil;
bool rawKeyDown(unsigned vk);
bool modKey(unsigned vk);
'''
    types = []
    for typename in ('PadShared', 'Cache'):
        a = helpers.index('struct ' + typename)
        b = closing(masked(helpers), helpers.index('{', a)) + 2
        types.append(helpers[a:b])
        helpers = helpers[:a] + helpers[b:]
    # Hidden visibility keeps the old anonymous-namespace implementation private
    # on ELF. PE exports remain the explicit MOD_API functions.
    ns = '''namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
'''
    ns_end = '''
#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
'''
    header = '#pragma once\n' + prefix + ns + '\n'.join(types) + shared + klass + '\nextern Runtime* runtime;\n' + ns_end
    outputs = {'runtime.h': header, **fragments}
    for label, _ in GROUPS:
        contents = ''.join(parts[label])
        outputs['mod_runtime_' + label + '.cpp'] = '#include "runtime.h"\n\n' + ns + contents + ns_end
    # The original trailing Runtime pointer and C exports stay in one TU.
    suffix = source[end+2:]
    close_ns = suffix.index('\n}\nextern "C"')
    outputs['mod.cpp'] = '#include "runtime.h"\n\n' + ns + helpers + suffix[:close_ns] + ns_end + '\nusing namespace mod_runtime;\n' + suffix[close_ns+2:]
    # Every original conditional line occurs exactly once, except namespace
    # visibility scaffolding. This catches accidental duplication of mutants.
    directives = lambda s: Counter(x.strip() for x in re.findall(r'^[ \t]*#[ \t]*(?:if\w*|elif|else|endif)\b[^\n]*', s, re.M))
    original = directives(source)
    generated = directives(''.join(outputs.values()))
    # Ignore only our own visibility guards.
    guarded = len(outputs) - len(fragments)
    generated['#ifndef _WIN32'] -= guarded * 2
    generated['#endif'] -= guarded * 2
    if +original != +generated:
        raise ValueError('preprocessor block conservation failed: ' + str(original - generated) + str(generated - original))
    return outputs, report, retained


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    outputs, report, retained = split(args.source.read_text(), args.source.parent)
    for name, content in outputs.items():
        path = args.output / name
        if args.check:
            if not path.exists() or path.read_text() != content:
                raise SystemExit('generated file differs: ' + str(path))
        else:
            path.write_text(content)
        print(f'{name}: {len(content.splitlines())} lines')
    for group, name, line, count in report:
        print(f'{group}: {name} (expanded input {line}, {count} lines)')
    print('Retained conditional methods:', retained)


if __name__ == '__main__':
    main()
