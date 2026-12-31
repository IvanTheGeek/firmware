#!/usr/bin/env python3
"""tools/check_device_docs.py starts, and reads the machines of machines.json.

It runs on a small tree of its own, since what it says of the real one changes with every page.
"""
import json
import os
import subprocess
import sys
import tempfile

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools', 'check_device_docs.py')
AB = {'machine': 'AB_1', 'friendly_name': 'AB 1', 'pcb': 'PCB_AB_V1_0'}
CD = {'machine': 'CD-2', 'friendly_name': 'CD 2', 'pcb': 'PCB_AB_V1_0'}
failed = 0


def check(cond, what, said):
    global failed
    if not cond:
        failed += 1
        print('  FAIL: %s\n%s' % (what, said))


def run(machines, page):
    with tempfile.TemporaryDirectory() as root:
        for d in ('doc/devices/photos', 'machine/pcb'):
            os.makedirs(os.path.join(root, d))
        for name, text in (('machine/machines.json', machines), ('machine/pcb/PCB_AB_V1_0.c', ''),
                           ('doc/devices/PCB-AB-V1.0.md', page), ('doc/supported_devices.md', '')):
            with open(os.path.join(root, name), 'w', encoding='utf-8') as f:
                f.write(text)
        r = subprocess.run([sys.executable, TOOL, '--root', root], capture_output=True, text=True)
        return r.stdout + r.stderr


out = run(json.dumps([AB, CD]), 'make MACHINE=AB_1 or make MACHINE=CD-2\n')
check('1 docs, 1 pcb definitions, 2 machine targets' in out, 'both machines are found', out)
check('which has no entry' not in out, 'and so are their names on the page, one with a "-"', out)
out = run(json.dumps([AB]), 'make MACHINE=AB_1 or make MACHINE=CD-2.\n')
check('names MACHINE=CD-2, which has no entry' in out, 'a page that names a machine that is not there', out)
for what, machines in (('no JSON', '[{'), ('a row without a name', '[{"pcb": "PCB_AB_V1_0"}]'),
                       ('a name that stands there twice', json.dumps([AB, AB]))):
    out = run(machines, '')
    check('machine-config-invalid' in out and 'Traceback' not in out, 'machines.json with %s' % what, out)
print('check_device_docs: %s' % ('%d check(s) failed' % failed if failed else 'all checks passed'))
sys.exit(failed != 0)
