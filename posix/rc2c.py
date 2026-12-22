"""rc2c.py <file.rc> <out.c>: turns the resource script of a program into C tables for posix/kernel.c.
Knows what the scripts here contain: ICON, BITMAP, MENU, DIALOG and RCDATA (type 10)."""
import os
import re
import sys

STYLES = {'ES_PASSWORD': 0x20, 'ES_AUTOHSCROLL': 0x80}
source, target = sys.argv[1:3]
folder = os.path.dirname(source)


def read(name, mode='r'):
    with open(os.path.join(folder, name), mode, **({} if 'b' in mode else {'encoding': 'latin1'})) as f:
        return f.read()


ids = {'IDOK': 1, 'IDCANCEL': 2}
for m in re.finditer(r'^#define\s+(\w+)\s+(0x[0-9a-fA-F]+|\d+)', read('resource.h'), re.M):
    ids[m[1]] = int(m[2], 0)
text = re.sub(r'//.*|^\s*#.*|/\*.*?\*/', '', read(source if not folder else os.path.basename(source)), flags=re.M)
number = lambda s: ids[s] if s in ids else int(s, 0)
code, table = [], []


def entry(kind, name, data, size):
    numeric = name in ids or name.isdigit()
    table.append('    { %d, %d, %s, %s, %s },' % (kind, number(name) if numeric else 0,
                                                  'NULL' if numeric else '"%s"' % name, data, size))


def binary(label, data):
    lines = [data[i:i + 64] for i in range(0, len(data), 64)]
    code.append('static const char %s[] __attribute__((aligned(16))) =\n%s;' % (label, '\n'.join(
        '    "%s"' % ''.join('\\%03o' % b for b in line) for line in lines)))


for n, m in enumerate(re.finditer(r'^(\w+)\s+(ICON|BITMAP|10)\s+"([^"]+)"', text, re.M)):
    kind = {'ICON': 3, 'BITMAP': 2, '10': 10}[m[2]]
    data = read(m[3], 'rb')
    if kind == 2:
        data = data[14:]                        # without the file header, as in a real resource
    binary('data%d' % n, data)
    entry(kind, m[1], 'data%d' % n, len(data))

for n, m in enumerate(re.finditer(r'^(\w+)\s+MENU\s*\nBEGIN(.*?)^END', text, re.M | re.S)):
    items = ['    { "%s", %d, %d, 0 },' % (i[2], number(i[3]) if i[3] else 0, i[1] == 'POPUP')
             for i in re.finditer(r'(POPUP|MENUITEM)\s+"([^"]*)"(?:\s*,\s*(\w+))?', m[2])]
    code.append('static const MenuTemplate menu%d[] = {\n%s\n    { NULL, 0, 0, 0 }\n};' % (n, '\n'.join(items)))
    entry(4, m[1], 'menu%d' % n, 0)

for n, m in enumerate(re.finditer(r'^(\w+)\s+DIALOG\s+(\d+), (\d+), (\d+), (\d+)(.*?)BEGIN(.*?)^END', text, re.M | re.S)):
    items = []
    for i in re.finditer(r'(DEFPUSHBUTTON|PUSHBUTTON|EDITTEXT)\s+(?:"([^"]*)"\s*,\s*)?(\w+), (\d+), (\d+), (\d+), (\d+)(?:, (.*))?', m[7]):
        style = 1 if i[1] == 'DEFPUSHBUTTON' else 0
        for s in (i[8] or '').split('|'):
            style |= STYLES[s.strip()] if s.strip() else 0
        items.append('    { "%s", "%s", %d, %s, %s, %s, %s, 0x%x },' % (
            'EDIT' if i[1] == 'EDITTEXT' else 'BUTTON', i[2] or '', number(i[3]), i[4], i[5], i[6], i[7], style))
    items.sort(key=lambda s: 'EDIT' not in s)   # the cursor starts in the field
    title = re.search(r'CAPTION "([^"]*)"', m[6])
    code.append('static const DialogItem items%d[] = {\n%s\n};' % (n, '\n'.join(items)))
    code.append('static const DialogTemplate dialog%d = { "%s", %s, %s, %d, items%d };' % (
        n, title[1] if title else '', m[4], m[5], len(items), n))
    entry(5, m[1], '&dialog%d' % n, 0)

with open(target, 'w', newline='\n') as f:
    f.write('/* made by posix/rc2c.py from %s */\n#include "miniwin.h"\n\n%s\n\nconst Resource port_resources[] = {\n%s\n    { 0, 0, NULL, NULL, 0 }\n};\n'
            % (source, '\n\n'.join(code), '\n'.join(table)))
