"""Restore this workspace's Windows 8.3 alias after Arduino canonicalization.

Only the Unicode path prefix changes. The pinned compiler, arguments, files and
exit status otherwise pass through unchanged; no official platform is edited.
"""
import subprocess
import sys

long_root, short_root, compiler, *arguments = sys.argv[1:]
def alias(value):
    return value.replace(long_root, short_root).replace(
        long_root.replace("\\", "/"), short_root.replace("\\", "/"))
sys.exit(subprocess.call([alias(compiler), *(alias(arg) for arg in arguments)]))
