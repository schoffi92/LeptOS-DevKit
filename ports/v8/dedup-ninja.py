#!/usr/bin/env python3
"""dedup-ninja.py - after gyp, before ninja: drop the target-toolset copies of
V8's code generator actions (torque, the bytecode builtins list, the regexp
special cases, the postmortem metadata, the inspector protocol), which run
the same host program or script as the host copies and write the same
files. With both, ninja has two rules for each file and
runs them in turn, so every build dirties everything that includes them.

    dedup-ninja.py <out>/Release
"""
import os
import sys

TARGETS = ['run_torque', 'generate_bytecode_builtins_list', 'run_gen-regexp-special-case',
           'postmortem-metadata', 'v8_base_without_compiler']


MARK = '# dedup-ninja.py: the target copy of the action is dropped'


def statement(lines, i):
    """The statement starting at line i, joined, and its last line."""
    j = i
    while lines[j].endswith('$'):
        j += 1
    return ' '.join(l[:-1] if l.endswith('$') else l for l in lines[i:j + 1]), j


def dedup(path):
    text = open(path).read()
    if MARK in text:
        return 1                       # done before
    lines = text.split('\n')
    rules = set()
    for i, l in enumerate(lines):
        if l.startswith('rule '):
            rules.add(statement(lines, i)[0].split()[1])
    out, i, dropped = [], 0, 0
    while i < len(lines):
        line = lines[i]
        if line.startswith('build '):
            stmt, j = statement(lines, i)
            rule = stmt.split(':', 1)[1].split()[0] if ':' in stmt else ''
            if rule in rules:          # this file's own action: the copy
                j += 1
                while j < len(lines) and lines[j].startswith(' '):
                    j += 1             # its variables
                i = j
                dropped += 1
                continue
        out.append(line)
        i += 1
    if dropped >= 1:
        out.insert(0, MARK)
    open(path, 'w').write('\n'.join(out))
    return dropped  # only actions: a file's compile steps use the global rules


def main():
    release = sys.argv[1]
    for t in TARGETS:
        path = os.path.join(release, 'obj', 'tools', 'v8_gypfiles', t + '.ninja')
        n = dedup(path)
        if n < 1:
            sys.exit('dedup-ninja.py: %s: no action found to drop' % path)


if __name__ == '__main__':
    main()
