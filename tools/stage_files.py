"""Update generated handheld files without overwriting a hard-linked source."""
from pathlib import Path
import shutil
import sys
import tempfile


def copy_changed(source, target):
    if source.is_dir():
        for child in source.iterdir():
            copy_changed(child, target / child.name)
        return
    stat = source.stat()
    if target.is_file():
        old = target.stat()
        if (stat.st_size, stat.st_mtime_ns) == (old.st_size, old.st_mtime_ns):
            return
    target.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=target.parent) as tmp:
        path = Path(tmp) / 'copy'
        shutil.copy2(source, path)
        path.replace(target)


if __name__ == '__main__':
    root, dest = map(Path, sys.argv[1:3])
    for name in sys.argv[3:]:
        copy_changed(root / name, dest / name)
