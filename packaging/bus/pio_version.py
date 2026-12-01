"""Pass this bus package's version to its comparison with the included core header."""

Import("env", "pio_lib_builder")

major, minor, patch = map(int, pio_lib_builder.version.split("."))
env.Append(CPPDEFINES=[("MOTORCONTROLCAN_BUS_VERSION_CODE", major * 10000 + minor * 100 + patch)])
