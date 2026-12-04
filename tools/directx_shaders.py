import argparse
import concurrent.futures
from pathlib import Path
import re
import subprocess
import tempfile


ATTRIBUTES = {
    "vertexPosition": 0, "vertexTexCoord": 1, "vertexNormal": 2, "vertexColor": 3,
    "vertexTangent": 4, "vertexTexCoord2": 5, "plantTransform": 8, "oldPosition": 8,
    "headWeight": 12,
}
INTERFACE = re.compile(
    r"^(?:layout\s*\(\s*location\s*=\s*(\d+)\s*\)\s*)?"
    r"(flat\s+)?(in|out)\s+(\w+)\s+([\w, ]+);", re.M
)
INCLUDE = re.compile(r'^\s*#include\s+"([^"]+)"\s*$', re.M)
DEFAULT_VERTEX = """#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec4 vertexColor;
uniform mat4 mvp;
out vec2 fragTexCoord;
out vec4 fragColor;
void main(){
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = mvp * vec4(vertexPosition, 1.0);
}
"""
DEFAULT_PIXEL = """#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
out vec4 finalColor;
void main(){ finalColor = texture(texture0, fragTexCoord) * colDiffuse * fragColor; }
"""


def expand(path):
    return INCLUDE.sub(lambda match: expand(path.parent / match[1]), path.read_text(encoding="utf-8"))


def located(source, vertex, varyings):
    def declaration(match):
        explicit, qualifier, direction, kind, names = match.groups()
        result = []
        for name in map(str.strip, names.split(",")):
            if vertex and direction == "in":
                location = ATTRIBUTES[name]
            elif vertex or direction == "in":
                location = varyings[name]
            else:
                location = int(explicit or 0)
            if vertex and direction == "in" and kind == "mat4":
                columns = [f"{name}_col{i}" for i in range(4)]
                result.extend(f"layout(location={location + i}) in vec4 {column};" for i, column in enumerate(columns))
                result.append(f"#define {name} mat4({', '.join(columns)})")
                continue
            result.append(f"layout(location={location}) {qualifier or ''}{direction} {kind} {name};")
        return "\n".join(result)
    result = INTERFACE.sub(declaration, source).replace("#version 330", "#version 450", 1)
    if vertex:
        result = re.sub(r"void\s+main\s*\(\s*(?:void)?\s*\)", "void ashenVertex()", result, count=1)
        result += "\nuniform int ashenOffscreen;\nvoid main(){ashenVertex(); if(ashenOffscreen!=0) gl_Position.y=-gl_Position.y;}\n"
    elif "gl_FragCoord" in result:
        result = result.replace("gl_FragCoord", "ashenPixel()")
        result = result.replace("#version 450", """#version 450
uniform float ashenWindowHeight;
vec4 ashenPixel(){ vec4 p=gl_FragCoord; if(ashenWindowHeight>0.) p.y=ashenWindowHeight-p.y; return p; }
""", 1)
    return result


def run(command):
    result = subprocess.run(command, capture_output=True, text=True, errors="replace")
    if result.returncode:
        raise RuntimeError(f"{Path(command[0]).name}: {result.stdout}{result.stderr}")


def compile_stage(job, options):
    name, vertex, source, varyings = job
    stage = "vert" if vertex else "frag"
    profile = "vs_5_0" if vertex else "ps_5_0"
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        shader = work / f"{name}.{stage}"
        shader.write_text(located(source, vertex, varyings), encoding="utf-8")
        spirv = work / "shader.spv"
        hlsl = work / "shader.hlsl"
        output = work / "shader.cso"
        run([options.glslang, "-G", "--auto-map-bindings", "--auto-map-locations",
             "-S", stage, "-o", spirv, shader])
        command = [options.cross, spirv, "--hlsl", "--shader-model", "50", "--output", hlsl]
        if vertex:
            command.append("--fixup-clipspace")
        run(command)
        run([options.fxc, "/nologo", "/T", profile, "/E", "main", "/O3", "/Zpr", "/Fo", output, hlsl])
        target = options.output / (name + (".vs.cso" if vertex else ".ps.cso"))
        payload = output.read_bytes()
        if not target.exists() or target.read_bytes() != payload:
            target.write_bytes(payload)


def main():
    parser = argparse.ArgumentParser()
    for name in ("source", "output", "glslang", "cross", "fxc"):
        parser.add_argument("--" + name, type=Path, required=True)
    options = parser.parse_args()
    options.output.mkdir(parents=True, exist_ok=True)
    files = sorted(path for path in options.source.iterdir() if path.suffix in {".vs", ".vert", ".fs", ".frag"})
    sources = [(path.stem, path.suffix in {".vs", ".vert"}, expand(path)) for path in files]
    sources.extend([("default", True, DEFAULT_VERTEX), ("default", False, DEFAULT_PIXEL)])
    varying_sets = {}
    for name, vertex, source in sources:
        if vertex:
            names = [n.strip() for m in INTERFACE.finditer(source) if m[3] == "out" for n in m[5].split(",")]
            varying_sets[name] = {n: i for i, n in enumerate(names)}
    jobs = [(name, vertex, source, varying_sets.get(name, varying_sets["default"])) for name, vertex, source in sources]
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        futures = [(job[0], pool.submit(compile_stage, job, options)) for job in jobs]
        errors = [f"{name}: {future.exception()}" for name, future in futures if future.exception()]
    if errors:
        raise SystemExit("\n".join(errors))
    print(f"Compiled {len(jobs)} Direct3D shader stages")


if __name__ == "__main__":
    main()
