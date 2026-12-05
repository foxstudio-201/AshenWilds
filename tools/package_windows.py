import argparse
from pathlib import Path
from tempfile import NamedTemporaryFile
from zipfile import ZIP_DEFLATED, ZipFile


def package(staging: Path) -> Path:
    staging = staging.resolve()
    if not (staging / 'AshenWilds.exe').is_file():
        raise ValueError(f'Missing AshenWilds.exe in {staging}')
    shader_dir = staging / 'shaders'
    compiled = shader_dir / 'direct'
    sources = Path(__file__).resolve().parents[1] / 'shaders'
    required = {'default.vs.cso', 'default.ps.cso', 'blit.vs.cso', 'blit.ps.cso'}
    stages = {'.vs': 'vs', '.vert': 'vs', '.fs': 'ps', '.frag': 'ps'}
    required.update(f'{source.stem}.{stages[source.suffix]}.cso'
                    for source in sources.iterdir() if source.suffix in stages)
    for name in sorted(required):
        with (compiled / name).open('rb') as shader:
            if shader.read(4) != b'DXBC':
                raise ValueError(f'Invalid Direct3D shader: {name}')
    archive = staging.parent / (staging.name + '.zip')
    with NamedTemporaryFile(dir=archive.parent, suffix='.tmp', delete=False) as temporary:
        pending = Path(temporary.name)
    try:
        with ZipFile(pending, 'w', ZIP_DEFLATED, compresslevel=6) as output:
            for path in sorted(staging.rglob('*')):
                if not path.is_file() or path.name.casefold().startswith('readme'):
                    continue
                if path.parent == staging and path.suffix.lower() == '.exe' and path.name.lower() != 'ashenwilds.exe':
                    continue
                if path.parent == staging and path.suffix.lower() == '.md':
                    continue
                if path.parent == shader_dir and path.suffix.lower() in {*stages, '.glsl', '.hlsl'}:
                    continue
                if path == staging / 'art/world/meadow_grass.blend' and (staging / 'art/world/blend/grass/meadow_grass.blend').is_file():
                    continue
                output.write(path, path.relative_to(staging))
        with ZipFile(pending) as output:
            damaged = output.testzip()
            if damaged:
                raise ValueError(f'ZIP checksum failed for {damaged}')
        pending.replace(archive)
    finally:
        pending.unlink(missing_ok=True)
    return archive


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('staging', type=Path, help='Staged Windows distribution directory')
    print(package(parser.parse_args().staging))
