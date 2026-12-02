from pathlib import Path
from tempfile import TemporaryDirectory
from shutil import copyfile
import runpy
import sys

art = Path(__file__).resolve().parent
with TemporaryDirectory() as folder:
    sys.argv = [sys.argv[0], "--", "--only", "meadow_grass", "--preview-dir", folder]
    runpy.run_path(str(art / "export_grasses.py"), run_name="__main__")
    destination = art.parents[1] / "out/screenshots/meadow-grass.png"
    destination.parent.mkdir(parents=True, exist_ok=True)
    copyfile(Path(folder) / "meadow_grass.png", destination)
