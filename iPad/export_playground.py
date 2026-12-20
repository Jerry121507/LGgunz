"""Create an offline Swift Playground archive. Run on a Mac with Python 3."""
from pathlib import Path
import tempfile
import zipfile
import sys
import prepare

root = Path(__file__).resolve().parent
destination = Path(sys.argv[1]) if len(sys.argv)>1 else root/'build'/'LGgunz-iPad-1.26.zip'
destination.parent.mkdir(parents=True,exist_ok=True)
prefix = 'LGgunz.swiftpm/'
with tempfile.TemporaryDirectory() as work:
    site = Path(work)/'Site'
    prepare.prepare(site)
    with zipfile.ZipFile(destination,'w',zipfile.ZIP_DEFLATED,compresslevel=5) as archive:
        archive.write(root/'Playground.manifest',prefix+'Package.swift')
        for path in [root/'App.swift',root/'OfflineGame.swift',*sorted((root/'Assets.xcassets').rglob('*'))]:
            if path.is_file() and not path.name.startswith('.'):
                archive.write(path,prefix+path.relative_to(root).as_posix())
        for path in sorted(site.rglob('*')):
            if path.is_file():
                archive.write(path,prefix+path.relative_to(site.parent).as_posix())
with zipfile.ZipFile(destination) as check:
    if check.testzip() is not None:
        raise IOError('Archive verification failed')
print(destination)
