#!/usr/bin/env python3
import os, zipfile
import sys
src = sys.argv[1] if len(sys.argv) > 1 else 'dist'
out = os.path.expanduser('~/workspace/your_files/' + (sys.argv[2] if len(sys.argv) > 2 else 'brain-doubutsu-quiz-pwsh5.zip'))
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for root, dirs, files in os.walk(src):
        dirs.sort()
        for d in dirs:
            p = os.path.join(root, d)
            z.write(p, os.path.relpath(p, src) + '/')
        for f in sorted(files):
            p = os.path.join(root, f)
            z.write(p, os.path.relpath(p, src), compress_type=zipfile.ZIP_STORED if f=='photos.bin' else zipfile.ZIP_DEFLATED)
print('wrote', out)
