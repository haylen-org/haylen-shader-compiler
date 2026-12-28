import ctypes
import os
import struct
import sys
import time
from compression import zstd
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path


class SlowestStages:
    """Times every HLSL stage of the packages of a folder on its own through "d3dcompiler_47.dll", with the options of the devices, and lists the slowest ones."""

    TARGET = 3
    OPTIMIZATION = 1 << 15

    def __init__(self, package: Path) -> None:
        self.data = package.read_bytes()
        self.name = package.name.removesuffix(".plain.shader")
        _, _, packed, _ = struct.unpack_from("<8s3I", self.data)
        self.index = zstd.decompress(self.data[20 : 20 + packed])
        self.area = 20 + packed
        self.position = 0

    def take(self, form: str) -> int:
        value = struct.unpack_from(f"<{form}", self.index, self.position)[0]
        self.position += struct.calcsize(f"<{form}")
        return value

    def text(self) -> None:
        size = self.take("H")
        self.position += size

    def texts(self, count: int) -> None:
        for _ in range(count):
            self.text()

    def part(self) -> bytes:
        offset, size, _ = (self.take("I") for _ in range(3))
        return self.data[self.area + offset : self.area + offset + size]

    def sources(self) -> list[bytes]:
        self.text()
        for _ in range(self.take("B")):
            self.text()
            self.texts(self.take("B"))
            self.text()
        for _ in range(self.take("H")):
            self.text()
            if self.take("B") & 2:
                self.position += 8
            self.texts(self.take("B"))
            self.texts(2)
        self.take("Q")
        if self.take("B") == 1:
            self.texts(self.take("B"))
        targets = self.take("B")
        self.position += targets
        dictionaries = [zstd.decompress(self.part()) for _ in range(self.take("B"))]
        chunks = []
        for _ in range(self.take("I")):
            packed, dictionary = self.part(), self.take("B")
            chunks.append(zstd.decompress(packed, zstd_dict=zstd.ZstdDict(dictionaries[dictionary - 1]) if dictionary else None))
        found = []
        for _ in range(self.take("I")):
            target, chunk, offset, size, _ = self.take("B"), self.take("I"), self.take("I"), self.take("I"), self.take("I")
            if target == SlowestStages.TARGET:
                found.append(chunks[chunk][offset : offset + size])
        return found

    @staticmethod
    def measure(job: tuple[str, int, bytes]) -> tuple[float, int, str, int, str]:
        name, number, code = job
        profile = "cs_5_0" if b"[numthreads" in code else "vs_5_0" if b"gl_Position" in code else "ps_5_0"
        library = ctypes.WinDLL("d3dcompiler_47")
        blob, messages = ctypes.c_void_p(), ctypes.c_void_p()
        start = time.perf_counter()
        status = library.D3DCompile(code, ctypes.c_size_t(len(code)), None, None, None, b"main", profile.encode(), SlowestStages.OPTIMIZATION, 0, ctypes.byref(blob), ctypes.byref(messages))
        seconds = time.perf_counter() - start
        if status != 0:
            raise SystemExit(f"{name} stage {number} fails with {status & 0xFFFFFFFF:08X} as {profile}.")
        table = ctypes.cast(ctypes.cast(blob, ctypes.POINTER(ctypes.c_void_p))[0], ctypes.POINTER(ctypes.c_void_p))
        size = ctypes.WINFUNCTYPE(ctypes.c_size_t, ctypes.c_void_p)(table[4])(blob)
        return seconds, size, name, number, profile

    @staticmethod
    def main() -> None:
        jobs = [(package.name, number, code) for package in map(SlowestStages, sorted(Path(sys.argv[1]).glob("*.plain.shader"))) for number, code in enumerate(package.sources())]
        print(f"{len(jobs)} stages on {os.cpu_count()} processors, one stage for each two of them", flush=True)
        with ThreadPoolExecutor(max(1, (os.cpu_count() or 2) // 2)) as pool:
            timed = sorted(pool.map(SlowestStages.measure, jobs), reverse=True)
        for seconds, size, name, number, profile in timed[:40]:
            print(f"{seconds:8.2f} s {size:8d} bytes {name} stage {number} {profile}")
        for limit in (60, 10, 1, 0.1):
            print(f"{sum(one[0] >= limit for one in timed)} stages take {limit} s or more")
        print(f"Together {sum(one[0] for one in timed):.0f} s and {sum(one[1] for one in timed)} bytes of bytecode")


if __name__ == "__main__":
    SlowestStages.main()
