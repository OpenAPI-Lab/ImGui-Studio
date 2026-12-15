"""Exercise the desktop ISEP adapters using the existing native toolchain."""
import pathlib
import shutil
import subprocess
import sys
import tempfile


def tool_path(executable, compiler):
    reported = subprocess.check_output(
        [compiler, "-print-prog-name=" + executable], text=True
    ).splitlines()[0]
    return shutil.which(reported) or reported


runner, fixture, compiler, system, *output = sys.argv[1:]
runner = str(pathlib.Path(runner).resolve(strict=True))
fixture = str(pathlib.Path(fixture).resolve(strict=True))
compiler = str(pathlib.Path(compiler).resolve(strict=True))
published = [str(pathlib.Path(output[0]).absolute())] if output else []

with tempfile.TemporaryDirectory(prefix="isep-desktop-", dir=pathlib.Path.cwd()) as name:
    staging = pathlib.Path(name)
    inputs = staging / "inputs"
    inputs.mkdir()
    upstream_license = pathlib.Path(fixture).parents[3] / "LICENSE"
    shutil.copyfile(upstream_license, inputs / "LICENSE.txt")
    (inputs / "imgui.h").write_text('#define IMGUI_VERSION "1.91.5"\n', encoding="utf8")
    (inputs / "backend.cpp").write_text(
        '#include "imgui_impl_opengl3.cpp"\nint isep_backend_marker() { return 91; }\n',
        encoding="utf8",
    )
    (inputs / "sdk.h").write_text('#pragma once\nint isep_answer();\n', encoding="utf8")
    (inputs / "sdk.cpp").write_text("int isep_answer() { return 73; }\n", encoding="utf8")
    (inputs / "probe.cpp").write_text(
        """
#include <chrono>
#include <cstdio>
#include <string_view>
#include <thread>

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  const std::string_view arg = argv[1];
  if (arg == "--version") {
    std::puts("ISEP probe 1");
    return 0;
  }
  std::printf("argument: %s\\n", argv[1]);
  if (arg == "error") return 7;
  if (arg == "wait") std::this_thread::sleep_for(std::chrono::seconds(15));
  return 0;
}
""",
        encoding="utf8",
    )

    compiler_version = subprocess.check_output(
        [compiler, "-dumpfullversion", "-dumpversion"], text=True
    ).splitlines()[0]
    linker_version = subprocess.check_output([tool_path("ld", compiler), "--version"], text=True).splitlines()[0]
    (inputs / "compiler-version.txt").write_text(compiler_version, encoding="utf8")
    (inputs / "linker-version.txt").write_text(linker_version, encoding="utf8")
    subprocess.run([compiler, "-c", "sdk.cpp", "-o", "sdk.o"], cwd=inputs, check=True, timeout=30)
    subprocess.run([tool_path("ar", compiler), "rcs", "sdk.a", "sdk.o"], cwd=inputs, check=True, timeout=30)
    program = "probe.exe" if system == "windows" else "probe"
    subprocess.run([compiler, "-std=c++20", "probe.cpp", "-o", program], cwd=inputs, check=True, timeout=30)
    subprocess.run(
        [runner, "--desktop", fixture, str(inputs), system, compiler, *published],
        cwd=staging,
        check=True,
        timeout=65,
    )
