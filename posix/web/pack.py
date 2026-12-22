"""pack.py <out.js> <folder in the program's file system> <file or folder>...
pack.py <out.js> - <program.wasm>
Makes a data file for run.html.  It is a script with the data as base64, because a page that was opened from the disk may
load scripts but no other files.  From the folder of an issue it leaves out what no program here reads: the original
programs and the folders that are only there for the reader of the magazine."""
import base64
import json
import os
import sys

SKIP_FOLDERS = {'binaries', 'files', 'addition', 'viewer'}
SKIP_FILES = ('.exe', '.dll', '.com', '.id0', '.id1', '.id2', '.nam', '.til', '.idb', '.i64')

out, base, *sources = sys.argv[1:]


def write(data):
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, 'wb') as f:
        f.write(b'received("' + base64.b64encode(data) + b'");\n')


if base == '-':
    with open(sources[0], 'rb') as f:
        write(f.read())
    sys.exit()
files = []
for source in sources:
    if os.path.isfile(source):
        files.append((base + '/' + os.path.basename(source), source))
        continue
    for folder, folders, names in os.walk(source):
        folders[:] = sorted(f for f in folders if f.lower() not in SKIP_FOLDERS)
        inner = os.path.relpath(folder, source).replace(os.sep, '/')
        for name in sorted(names):
            if not name.lower().endswith(SKIP_FILES):
                files.append((base + '/' + ('' if inner == '.' else inner + '/') + name, os.path.join(folder, name)))
data = []
for _, path in files:
    with open(path, 'rb') as f:
        data.append(f.read())
index = json.dumps([[name, len(d)] for (name, _), d in zip(files, data)]).encode()
write(b'%08x' % len(index) + index + b''.join(data))
