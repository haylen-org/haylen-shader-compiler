import re
import subprocess
import sys
import time
from pathlib import Path


class BytecodeCheck:
    """Compiles the shaders of 3D that an app with a list of features keeps, gives their packages the bytecode and tells the time and the sizes of each one."""

    @staticmethod
    def table(text: str, name: str) -> list[tuple[str, list[str]]]:
        body = text[text.index(f" {name}{{{{") :]
        body = body[: body.index("}};")]
        return [(row, re.findall(r'"(\w+)"', kept)) for row, kept in re.findall(r'\{"(\w+)", \{([^}]*)\}\}', body)]

    @staticmethod
    def run(command: list[object]) -> float:
        start = time.monotonic()
        subprocess.run([str(part) for part in command], check=True)
        return time.monotonic() - start

    @staticmethod
    def main() -> None:
        haylen, compiler, output = (Path(argument) for argument in sys.argv[1:4])
        app = set(sys.argv[4].split(","))
        shaders = haylen / "engine" / "shaders"
        text = (haylen / "engine/include/haylen/3d/graphics/Features3D.hpp").read_text(encoding="utf-8")
        without = [part for name, kept in BytecodeCheck.table(text, "kShaderFeatures") if not app.intersection(kept) for part in ("--without", name)]
        names = [name for name, needs in BytecodeCheck.table(text, "kPackages") if not needs or app.intersection(needs)]
        sources = [path for name in names for path in shaders.glob(f"3d/**/{name}.glsl")]
        print(f"{len(names)} packages, {len(sources)} sources, {len(without) // 2} features left out", flush=True)

        output.mkdir(parents=True, exist_ok=True)
        sources.sort(key=lambda path: (path.stem == "mesh3d", path.stem))
        total = [0.0, 0, 0]
        for source in sources:
            plain, full = output / f"{source.stem}.plain.shader", output / f"{source.stem}.shader"
            BytecodeCheck.run([compiler, source, "--output", plain, "--include", shaders / "include", "--target", "hlsl5", *without])
            command = [compiler, plain, "--output", full, "--hlsl-bytecode", "--cache", output / "cache"]
            made, again = BytecodeCheck.run(command), BytecodeCheck.run(command)
            sizes = plain.stat().st_size, full.stat().st_size
            total = [total[0] + made, total[1] + sizes[0], total[2] + sizes[1]]
            print(f"{source.stem}: bytecode {made:.1f} s, again {again:.2f} s, {sizes[0]} to {sizes[1]} bytes", flush=True)
        print(f"Total: {total[0]:.0f} s, {total[1]} to {total[2]} bytes", flush=True)


if __name__ == "__main__":
    BytecodeCheck.main()
