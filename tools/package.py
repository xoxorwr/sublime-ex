"""Zips the plugin into a .sublime-package, the same bytes every time: package.py FOLDER OUT"""
import os
import sys
import zipfile

root, out = sys.argv[1:]
names = [os.path.relpath(os.path.join(d, f), root) for d, _, files in os.walk(root) for f in files if "__pycache__" not in d]
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for name in sorted(names):
        with open(os.path.join(root, name), "rb") as f:
            z.writestr(zipfile.ZipInfo(name), f.read(), zipfile.ZIP_DEFLATED)
