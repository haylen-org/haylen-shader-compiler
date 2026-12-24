"""Times mesh3d as a Debug build of the engine tests on macOS compiles it, with the source maps on and off: from an empty cache, unchanged, and after one line of comment at the top of a library that every stage includes.

Usage: measure.py [--maps-off] [--fast-compression] <folder with engine/shaders> <haylen-shaderc> <new work folder> [<shader> [<library>]]

With `--maps-off` it runs the three cases without source maps alone, which needs 10 GiB free, and leaves out the three with them. With `--fast-compression` it passes that option, which only a compiler that has it takes.

It needs the machine for itself, so it stops at a load of 3 or more, below 20 GiB free, or 10 with `--maps-off`, and on a work folder that exists. It deletes nothing. The last lines are the table for KB-768.
"""
import hashlib, os, pathlib, shutil, subprocess, sys, time


class Measure:
    TARGETS = ('msl-macos', 'msl-ios', 'msl-ios-simulator', 'glsl300es')
    LIBRARY = 'msl-macos=macosx,air64-apple-macos14.0'
    LOAD, FREE = 3.0, 20

    def __init__(self, tree, compiler, work, shader='3d/mesh3d.glsl', library='haylen/3d/draw3d.glsl', maps=('off', 'on'), options=()):
        self.maps, self.options = maps, list(options)
        if maps == ('off',): self.FREE = 10
        self.compiler, self.work, self.shader, self.library = pathlib.Path(compiler).resolve(), pathlib.Path(work), shader, library
        if self.work.exists(): sys.exit(f'The folder {work} exists. Name a new one.')
        self.wait_for_quiet()
        shutil.copytree(pathlib.Path(tree) / 'engine/shaders', self.work / 'shaders')

    def wait_for_quiet(self):
        """The compiler loads the machine itself, so every case waits until the load of the case before it is gone, for ten minutes at most."""
        if shutil.disk_usage(self.work.absolute().parent).free >> 30 < self.FREE: sys.exit(f'Less than {self.FREE} GiB are free.')
        for _ in range(60):
            if os.getloadavg()[0] < self.LOAD: return
            time.sleep(10)
        sys.exit(f'Other work keeps the load at {os.getloadavg()[0]:.1f}. Nothing is measured on a busy machine.')

    def compile(self, maps):
        output = self.work / f'{maps}.shader'
        command = [str(self.compiler), str(self.work / 'shaders' / self.shader), '--include', str(self.work / 'shaders/include'), '--output', str(output), '--cache', str(self.work / f'cache-{maps}'), '--cache-size', '40', '--metal-library', self.LIBRARY]
        for target in self.TARGETS: command += ['--target', target]
        command += self.options + (['--source-map'] if maps == 'on' else [])
        self.wait_for_quiet(); load = os.getloadavg()[0]; start = time.monotonic()
        run = subprocess.run(command, capture_output=True, text=True); seconds = time.monotonic() - start
        if run.returncode: sys.exit(f'The compiler ended with {run.returncode}:\n{(run.stdout + run.stderr)[:2000]}')
        return seconds, load, output.stat().st_size, hashlib.sha256(output.read_bytes()).hexdigest()[:12]

    def tell(self, line):
        """Every number goes to the log and to the summary of the job as soon as it is there, so a job that runs out of time still told what it measured."""
        print(line, flush=True)
        if path := os.environ.get('GITHUB_STEP_SUMMARY'):
            with open(path, 'a') as summary: summary.write(line + '\n')

    def run(self):
        library = self.work / 'shaders/include' / self.library; text = library.read_text(); rows = []
        print('compiler', hashlib.sha256(self.compiler.read_bytes()).hexdigest()[:12], 'shader', self.shader, 'library', self.library, 'processors', os.cpu_count(), flush=True)
        self.tell(f'\n{self.shader}\n\n| Source maps | Case | Seconds | Share of the empty cache | Load before | Bytes | SHA-256 |\n| --- | --- | --- | --- | --- | --- | --- |')
        for maps in self.maps:
            for case in ('empty cache', 'unchanged', 'comment'):
                if case == 'comment': library.write_text('// A comment of the measure.\n' + text)
                rows.append((maps, case, *self.compile(maps)))
                empty = next(row[2] for row in rows if row[0] == maps)
                _, _, seconds, load, size, digest = rows[-1]
                self.tell(f'| {maps} | {case} | {seconds:.1f} | {100 * seconds / empty:.1f}% | {load:.1f} | {size} | {digest} |')
            library.write_text(text)
        # With the maps on, the comment has to move the lines of the package, or the shader never reads the library and its times say nothing.
        if 'on' in self.maps and rows[4][-1] == rows[5][-1]: sys.exit(f'The shader {self.shader} does not read the library {self.library}.')
        if 'on' not in self.maps: print('Missing: the three cases with source maps.')
        print('END', flush=True)


if __name__ == '__main__':
    words = [word for word in sys.argv[1:] if not word.startswith('--')]
    flags = [word for word in sys.argv[1:] if word.startswith('--')]
    if set(flags) - {'--maps-off', '--fast-compression'}: sys.exit('The options are "--maps-off" and "--fast-compression".')
    Measure(*words, maps=('off',) if '--maps-off' in flags else ('off', 'on'), options=[flag for flag in flags if flag == '--fast-compression']).run()
