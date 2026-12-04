"""Run in Blender's Text Editor, or with blender -b template.blend -P this_file."""
from pathlib import Path
from tempfile import NamedTemporaryFile
import math
import sys
import bpy
from mathutils import Matrix


def export_poses(scope=None):
    controls = {}
    for obj in bpy.data.objects:
        role = obj.get("held_pose_control")
        if role:
            if role in controls:
                raise ValueError(f"Duplicate control: {role}")
            controls[role] = obj
    world_to_blender = Matrix.Rotation(math.pi / 2, 4, "X")

    def encode(role, label=None):
        obj = controls[role]
        # The collection instance has the authored model size; only its rigid
        # transform about the grip is editable. Parents are display references.
        loc, quat, scale = obj.matrix_basis.decompose()
        if any(abs(s - obj.get("display_scale", 1.0)) > 1e-5 for s in scale):
            raise ValueError(f"Restore the original scale of {obj.name}")
        local = Matrix.Translation(loc) @ quat.to_matrix().to_4x4()
        game = world_to_blender.inverted() @ local @ world_to_blender
        q = game.to_quaternion().normalized()
        vals = [*game.translation, q.x, q.y, q.z, q.w]
        if not all(math.isfinite(v) for v in vals):
            raise ValueError(f"Invalid transform on {obj.name}")
        return (label or role) + " " + " ".join(f"{v:.9g}" if abs(v)>1e-9 else "0" for v in vals) + "\n"

    config = controls["first"]
    root = Path(bpy.path.abspath(config["game_project"]))
    item_id = int(config["item_id"])
    if not (root / "assets/models/items").is_dir():
        raise ValueError(f"Game project not found: {root}")
    if not 1 <= item_id <= 65535:
        raise ValueError("ID vật phẩm phải nằm trong khoảng 1–65535.")
    files = {}
    if scope in (None, "ITEM"):
        files[f"{item_id}.pose"] = encode("first") + encode("third")
    if scope in (None, "WRIST"):
        files["wrist.pose"] = encode("wrist")
    if scope=="COMMON" or (scope is None and "common_first" in controls):
        files["default.pose"] = encode("common_first","first") + encode("common_third","third")
    targets = [root]
    for name in ("Release", "Standalone"):
        folder = root / config["build_folder"] / name
        if (folder / "AshenWilds.exe").is_file():
            targets.append(folder)
    for target in targets:
        directory = target / "assets/models/items/held_poses"
        directory.mkdir(parents=True, exist_ok=True)
        for name, content in files.items():
            path = directory / name
            if path.exists() and path.read_text(encoding="ascii")==content:
                continue
            with NamedTemporaryFile("w", encoding="ascii", newline="\n",
                                    dir=directory, delete=False) as out:
                out.write(content)
            temp = Path(out.name)
            try:
                temp.replace(path)
            finally:
                temp.unlink(missing_ok=True)
        print("HELD POSE:", directory)


if __name__ == "__main__":
    args=sys.argv[sys.argv.index("--")+1:] if "--" in sys.argv else []
    export_poses(args[0] if args and args[0] in {"ITEM","COMMON","WRIST"} else None)
