"""Packed bus sources and relocated native consumer checks for package_test.py."""

import hashlib
import json
import os
from pathlib import Path
import shutil
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
COMPONENTS = ("CanopenNode", "CanBusOwner", "Twai")
ADAPTER_FILES = {
    "canopennode": """CMakeLists.txt Capacity.h CO_driver_target.h Driver.cpp Kconfig.capacity
        Network.cpp NetworkState.h Nmt.cpp Nmt.h Pdo.cpp PdoState.h SdoClient.cpp SdoClient.h
        capacity.cmake""".split(),
    "owner": """CMakeLists.txt CanBusDiagnostics.cpp CanBusOwner.cpp CanBusOwner.h CanBusTypes.h IdentifierPlan.h
        LichuanAxisProfile.cpp LichuanAxisProfile.h LichuanAxisSession.cpp LichuanAxisSession.h
        OwnerCounters.h""".split(),
    "twai": "CMakeLists.txt IdfTwaiDriver.cpp IdfTwaiDriver.h TwaiAdapter.cpp TwaiAdapter.h".split(),
}


def require(condition, evidence):
    if not condition:
        raise AssertionError(evidence)


def unpack_bus(run, work, version, check_links):
    archive = work / "MotorControlCANBus.zip"
    run(sys.executable, str(ROOT / "scripts/export_package.py"), "--component", "bus", str(archive))
    source = work / "bus source"
    manifest = ROOT / "experiments/canopen_service_fit/UPSTREAM.json"
    pin = json.loads(manifest.read_bytes())
    expected = set("""CMakeLists.txt MotorControlCANBusConfig.cmake.in install.cmake library.json
        LICENSE README.md NOTICE UPSTREAM.json idf.cmake pio_version.py Kconfig""".split())
    for directory, files in ADAPTER_FILES.items():
        expected.update(f"{directory}/{name}" for name in files)
    expected.update("stack/" + entry["upstream_path"] for entry in pin["files"])
    with zipfile.ZipFile(archive) as package:
        names = package.namelist()
        require(len(names) == len(expected) and set(names) == expected,
                f"bus source archive inventory: extra {set(names) - expected}, missing {expected - set(names)}")
        for directory, files in ADAPTER_FILES.items():
            for name in files:
                member = f"{directory}/{name}"
                require(package.read(member) == (ROOT / "adapters" / member).read_bytes(), member)
        for entry in pin["files"]:
            member = "stack/" + entry["upstream_path"]
            require(hashlib.sha256(package.read(member)).hexdigest() == entry["sha256"], member)
        require(package.read("UPSTREAM.json") == manifest.read_bytes(), "stack provenance mismatch")
        require(package.read("LICENSE") == (ROOT / "LICENSE").read_bytes(), "missing library licence")
        notice = package.read("NOTICE").decode()
        require("CANopenNode" in notice and "Apache" in notice, "missing CANopenNode attribution")
        require(json.loads(package.read("library.json"))["version"] == version, "bus/core version mismatch")
        check_links(package)
        package.extractall(source)
    return source


def installed_files(prefix):
    return {path.relative_to(prefix).as_posix() for path in prefix.rglob("*") if path.is_file()}


def check_install(prefix, source, component, msvc):
    components = COMPONENTS[:COMPONENTS.index(component) + 1]
    config = "lib/cmake/MotorControlCANBus/MotorControlCANBus"
    licenses = "share/licenses/MotorControlCANBus/"
    headers = "sdk/include/MotorControlCANBus/"
    expected = {config + "Config.cmake", config + "ConfigVersion.cmake"}
    archived = ["canopennode_sdo", "MotorControlCANCanopenNode"]
    for name in components:
        expected.update(config + name + suffix for suffix in ("Targets.cmake", "Targets-release.cmake"))
    for name, original in (("LICENSE", "LICENSE"), ("NOTICE", "NOTICE"),
                           ("UPSTREAM.json", "UPSTREAM.json"), ("LICENSE-CANopenNode", "stack/LICENSE")):
        path = licenses + name
        expected.add(path)
        require((prefix / path).read_bytes() == (source / original).read_bytes(), path)
    public = {"canopennode/" + name for name in ADAPTER_FILES["canopennode"] if name.endswith(".h")}
    public.update("stack/" + entry["upstream_path"] for entry in
                  json.loads((source / "UPSTREAM.json").read_bytes())["files"]
                  if entry["upstream_path"].endswith(".h"))
    if "CanBusOwner" in components:
        public.update("owner/" + name for name in ("LichuanAxisSession.h", "LichuanAxisProfile.h",
                                                   "CanBusOwner.h", "CanBusTypes.h", "IdentifierPlan.h"))
        archived.append("MotorControlCANOwner")
    if "Twai" in components:
        public.add("twai/TwaiAdapter.h")
        archived.append("MotorControlCANTwai")
    expected.update("lib/" + (name + ".lib" if msvc else "lib" + name + ".a") for name in archived)
    expected.update(headers + path for path in public)
    observed = installed_files(prefix)
    require(expected == observed,
            f"{component} installation: extra {observed - expected}, missing {expected - observed}")
    for path in public:
        require((prefix / headers / path).read_bytes() == (source / path).read_bytes(), path)
    for path in prefix.rglob("*.cmake"):
        content = path.read_text(encoding="utf-8").replace("\\", "/")
        for forbidden in (ROOT, prefix.parent):
            require(forbidden.as_posix() not in content, f"unrelocatable reference to {forbidden} in {path}")


def check_bus(run, base, work, core, version, strict, check_links):
    """Build from the ZIP. Return the relocated prefix for the existing probe consumer."""
    cmake = base[0]
    prefix = work / "bus prefix"
    source = unpack_bus(run, work, version, check_links)
    fixture = work / "bus consumer"
    shutil.copytree(ROOT / "test/bus_consumer", fixture)
    example = ROOT / "examples/two_axis_idf/main"
    for filename in ("Application.h", "Application.cpp", "Refresh.cpp", "EmergencyGuard.h", "Console.h"):
        shutil.copyfile(example / filename, fixture / filename)
    build = work / "bus build"
    run(*base, "-S", str(source), "-B", str(build), "-DCMAKE_PREFIX_PATH=" + str(core),
        "-DCMAKE_INSTALL_PREFIX=" + str(prefix), "-DCMAKE_INSTALL_INCLUDEDIR=sdk/include",
        "-DCMAKE_INSTALL_LIBDIR=lib", "-DCMAKE_INSTALL_DATADIR=share", "-DCMAKE_CXX_FLAGS=" + strict,
        "-DMOTORCONTROLCAN_SDO_CHANNELS=3", "-DMOTORCONTROLCAN_OWNER_REQUESTS=9",
        "-DMOTORCONTROLCAN_OWNER_PRODUCERS=8", "-DMOTORCONTROLCAN_PDO_ROUTES=5",
        "-DMOTORCONTROLCAN_DISCOVERY_TARGETS=1")
    run(cmake, "--build", str(build))

    def configure(label, component, *extra, success=True):
        directory = work / label
        output = run(*base, "-S", str(fixture), "-B", str(directory), "-DCMAKE_PREFIX_PATH=" + str(core),
                     "-DBUS_PREFIX=" + str(prefix), "-DEXPECTED_VERSION=" + version,
                     "-DCOMPONENT=" + component, "-DCMAKE_CXX_FLAGS=" + strict, *extra, success=success)
        if not success:
            require("MotorControlCANBus" in output, output)
        return directory

    # A core install alone cannot satisfy a request for a bus component.
    configure("core alone", "CanopenNode", "-DBUS_PREFIX=" + str(core), success=False)
    incomplete = work / "twai alone"
    run(cmake, "--install", str(build), "--component", "Twai", "--prefix", str(incomplete))
    configure("missing twai dependencies", "Twai", "-DBUS_PREFIX=" + str(incomplete), success=False)
    configure("empty bus package", "", "-DBUS_PREFIX=" + str(incomplete), success=False)
    for index, component in enumerate(COMPONENTS):
        run(cmake, "--install", str(build), "--component", component)
        check_install(prefix, source, component, strict == "/WX")
        extra = []
        if index + 1 < len(COMPONENTS):
            absent = COMPONENTS[index + 1]
            configure("absent " + absent, absent, success=False)
            extra = ["-DFORBIDDEN_COMPONENT=" + absent]
        else:
            destination = work / "relocated bus"
            prefix.rename(destination)
            prefix = destination
            # Consumers must still compile and link when extracted sources and the
            # original archive build directories can no longer be reached.
            source.rename(work / "used bus source")
            build.rename(work / "used bus build")
        directory = configure("consume " + component, component, *extra)
        run(cmake, "--build", str(directory))
        run(str(directory / ("bus_consumer.exe" if os.name == "nt" else "bus_consumer")))

    gc_flags = (["-DCMAKE_CXX_FLAGS=" + strict + " -ffunction-sections -fdata-sections",
                 "-DCMAKE_EXE_LINKER_FLAGS=-Wl,--gc-sections"] if sys.platform.startswith("linux") else [])
    bad = configure("inconsistent capacity", "Twai", "-DMISMATCH=ON", *gc_flags)
    failure = run(cmake, "--build", str(bad), success=False)
    require("CapacityLinkTag" in failure and any(reason in failure.lower() for reason in
            ("undefined reference", "undefined symbol", "unresolved external")), failure)
    configure("unknown bus component", "UnknownComponent", success=False)
    configure("wrong bus version", "CanopenNode", "-DEXPECTED_VERSION=99.99.99", success=False)
    return prefix
