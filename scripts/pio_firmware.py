"""PlatformIO source selection for the shared example; never opens hardware."""

import sys
import json
from pathlib import Path

Import("env")

root = Path(env.subst("$PROJECT_DIR"))
platform = env.PioPlatform()
platform_manifest = json.loads((Path(platform.get_dir()) / "platform.json").read_text(encoding="utf-8"))
if platform_manifest["version"] != "55.03.311":
    raise RuntimeError("Firmware requires pioarduino 55.03.311")
for package, expected in (("framework-arduinoespressif32", "3.3.11"),
                          ("framework-arduinoespressif32-libs", "5.5.5+sha.b774170ff46")):
    directory = platform.get_package_dir(package)
    if not directory:
        raise RuntimeError("Missing pinned framework package: " + package)
    manifest = json.loads((Path(directory) / "package.json").read_text(encoding="utf-8"))
    if manifest["version"] != expected:
        raise RuntimeError("Unexpected resolved firmware package: " + package)

sys.path.insert(0, str(root / "scripts"))
from stage_firmware_packages import stage

published = Path(env.subst("$BUILD_DIR")) / "published"
stage(published)
env.Prepend(LIBSOURCE_DIRS=[str(published)])
# Shared sources are compiled with BuildSources, outside LDF's project scan.
# Declare their packed libraries after staging so PIO resolves both locally.
dependencies = env.GetProjectOption("lib_deps", [])
env.GetProjectConfig().set("env:" + env["PIOENV"], "lib_deps",
                           dependencies + ["MotorControl-CAN-Bus", "MotorControl-CAN"])
# BuildSources runs before LDF. Supply the same public paths as the two library
# manifests to the shared example sources compiled in that early pass.
bus = published / "MotorControlCANBus"
public_dirs = [published / "MotorControlCAN/include", bus / "canopennode",
               bus / "owner", bus / "twai", bus / "stack", root / "examples/common"]
env.AppendUnique(CPPPATH=[str(path) for path in public_dirs])
inventory = json.loads((root / "examples/common/firmware_sources.json").read_text(encoding="utf-8"))
# The shared sources are built here, before the library finder runs, so they get the pinned core's
# Preferences headers explicitly; platformio.ini's lib_deps compiles and links that library.
env.AppendUnique(CPPPATH=[str(Path(platform.get_package_dir("framework-arduinoespressif32")) /
                              "libraries/Preferences/src")])
env.Replace(COMPILATIONDB_PATH=str(Path(env.subst("$BUILD_DIR")) / "compile_commands.json"))
env.BuildSources("$BUILD_DIR/shared", str(root),
                 ["-<*>"] + ["+<" + path + ">" for path in inventory["sources"]
                              if path.startswith("examples/common/")])
