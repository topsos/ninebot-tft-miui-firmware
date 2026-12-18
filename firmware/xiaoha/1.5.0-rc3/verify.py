"""离线校验固定的 RC3 文件。可选用 NDK 复编并比对代码段，不输出固件。"""
import argparse
import hashlib
import io
import json
import re
import subprocess
import tempfile
import zipfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
SRC = HERE / "src"
PIN = "3c7603bd24a8188448509a9fc06c4b910ef9a878cb13d0f560646b5952f90780"


def check(ok, detail):
    if not ok:
        raise ValueError(detail)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def package():
    results = json.loads((HERE / "audit.json").read_text(encoding="utf8"))
    data = (HERE / results["file"]).read_bytes()
    check(sha(data) == PIN == results["sha256"] == results["ota"]["package"], "候选摘要不符")
    check(data[:4] == b"D2X5" and data[128:132] == b"PK\x03\x04", "包头不符")
    parts = {}
    with zipfile.ZipFile(io.BytesIO(data[128:])) as z:
        check(len(z.infolist()) == 8 and z.testzip() is None, "压缩包损坏")
        for key, expected in results["ota"]["parts"].items():
            blob = z.read(key)
            check(sha(blob) == expected["package"] and len(blob) == expected["bytes"], key)
            check(z.read(key + ".md5") == hashlib.md5(blob).digest(), key + " 校验失败")
            parts[key] = blob
    check(len(parts) == 4, "分区数不符")
    print("候选及四分区校验通过", PIN)
    return parts


def compile_check(llvm, parts, tmp):
    def run(name, *args):
        return subprocess.check_output([llvm / (name + ".exe"), *args], cwd=tmp)

    a7, m33 = SRC / "a7", SRC / "m33"
    common = ["-mthumb", "-Oz", "-ffreestanding", "-ffunction-sections", "-fdata-sections",
              "-Wall", "-Wextra", "-Werror"]
    run("clang", "--target=arm-none-eabi", "-mcpu=cortex-m33", "-mfloat-abi=soft", *common,
        "-DXH_M33", "-DXH_QEMU_NATIVE", "-DXH_CANDIDATE", "-DXH_SCAN_DIAG", "-nostdlib",
        "-Wl,--gc-sections,--entry=attach", "-T", m33 / "guest.ld", "-I", m33,
        m33 / "candidate/scan.S", m33 / "rpmsg/sender.c", m33 / "xiaoha.c", "-o", "m33.elf")
    run("llvm-objcopy", "-O", "binary", "--only-section=.text", "m33.elf", "m33.bin")
    code = (tmp / "m33.bin").read_bytes()
    ap = parts["nuttx_ap.bin"]
    offset = 0x310000 - 0x0C0000
    check(len(code) == 2155 and code == ap[offset:offset+len(code)], "M33 代码段有差异")

    run("clang", "--target=armv7a-none-eabihf", "-mcpu=cortex-a7", "-mfpu=neon-vfpv4",
        "-mfloat-abi=hard", *common, "-fno-builtin", "-fno-math-errno", "-fno-stack-protector",
        "-fno-unwind-tables", "-fno-asynchronous-unwind-tables", "-fno-strict-aliasing",
        "-fstack-usage", "-DXIAOHA_QEMU", "-DXH_LINK_RETRY", "-mllvm", "-inline-threshold=0",
        "-mllvm", "-enable-machine-outliner=always", "-mllvm", "-arm-promote-constant=true", "-DDISC_STYLE=4", "-c", a7 / "mios/panel.c",
        "-o", "panel.o")
    layout = a7 / "panel.ld"
    run("ld.lld", "-T", layout, "--entry=cockpit", "panel.o", "-o", "panel.elf")
    sections = re.findall(r"^(\.ui\d+) (0x\w+) :", layout.read_text("utf8"), re.M)
    check(len(sections) == 10, "绘图段数量不符")
    xip = parts["nuttx_a7_psram_xip.bin"]
    for section, addr in sections:
        out = section + ".bin"
        run("llvm-objcopy", "-O", "binary", "--only-section=" + section, "panel.elf", out)
        block = (tmp / out).read_bytes()
        start = int(addr, 16) - 0x340FFFFC
        check(block and block == xip[start:start+len(block)], section + " 绘图段有差异")
    print("M33 代码段及 A7 的 10 个绘图段与候选一致")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--llvm", type=Path, help="Windows NDK 的 LLVM bin 目录")
    opt = parser.parse_args()
    blobs = package()
    if opt.llvm:
        with tempfile.TemporaryDirectory() as work:
            compile_check(opt.llvm.resolve(), blobs, Path(work))
