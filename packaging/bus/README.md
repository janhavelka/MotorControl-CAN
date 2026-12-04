# MotorControl-CAN-Bus

This optional source package adds bus ownership, the Lichuan axis binding and a
TWAI controller adapter to MotorControl-CAN. Install the core of the same
version. The portable core and native bus targets use C++11. The bundled
CANopenNode subset requires a C99 compiler and a little-endian target.

| CMake component | Public headers | Dependency and purpose |
| --- | --- | --- |
| Core (separate package) | `<MotorControlCAN/AxisSession.h>` and the other core headers | Exact requests, results and static profile dispatch |
| CanopenNode | `SdoClient.h`, `NetworkState.h`, `Nmt.h`, `PdoState.h`, `Capacity.h` | Core and pinned CANopenNode services with caller-owned storage |
| CanBusOwner | `CanBusOwner.h`, `CanBusTypes.h`, `IdentifierPlan.h`, `LichuanAxisProfile.h`, `LichuanAxisSession.h` | CanopenNode and one owner per interface. The application can configure a raw protocol domain or bind the common session to its concrete Lichuan context |
| Twai | `TwaiAdapter.h` | CanBusOwner and portable TWAI policy. Firmware builds also expose `IdfTwaiDriver.h` and compile the ESP-IDF driver |

Include the bus headers by basename, for example `#include <CanBusOwner.h>`.
The CMake targets have the prefix `MotorControlCAN::`. The CANopenNode
headers under `stack/301` and `CO_driver_target.h` support the layout of
the service contexts. Treat that layout and the private port configuration as
version-specific. Board pins, transceiver control policy, CLI and bench fixtures
belong to the application. Creating an owner or binding a session requests no
drive action.

## Native build

Extract the core and bus ZIPs into separate directories called `core` and
`bus`. Replace `/path/to/prefix` with one absolute installation directory.

```text
cmake -S core -B build/core -G Ninja -DCMAKE_INSTALL_PREFIX=/path/to/prefix
cmake --build build/core
cmake --install build/core
cmake -S bus -B build/bus -G Ninja -DCMAKE_PREFIX_PATH=/path/to/prefix -DCMAKE_INSTALL_PREFIX=/path/to/prefix -DMOTORCONTROLCAN_SDO_CHANNELS=3
cmake --build build/bus
cmake --install build/bus
```

An application configured with the same `CMAKE_PREFIX_PATH` can then use:

```cmake
find_package(MotorControlCANBus 0.1.0 EXACT CONFIG REQUIRED COMPONENTS CanBusOwner)
target_link_libraries(my_app PRIVATE MotorControlCAN::CanBusOwner)
```

To install individual components, use `cmake --install build/bus --component CanopenNode`
and repeat for each desired dependent component in table order. Requesting a
missing required component fails at consumer configuration.

## Firmware build

For ESP-IDF 5.5.5 extract the archives to `components/MotorControlCAN` and
`components/MotorControlCANBus`. Add `REQUIRES MotorControlCANBus` to the
consuming component. The package registers its native driver and its SDK
dependencies. Select capacities in menuconfig. For Arduino 3.3.11 with the
pioarduino 55.03.311 platform, extract the archives into separate library
directories under the project's `lib/`, each with its own root `library.json`. The bus manifest
selects the driver and the pinned CANopenNode sources. Define any explicit
capacity overrides in environment-wide `build_flags`. The PlatformIO build checks the
core version in the compiler's include path against the bus manifest version.

## Capacity, compatibility and redistribution

`Capacity.h` defines the axis channel count (`MOTORCONTROLCAN_SDO_CHANNELS`,
default 2), ordinary request slots (`MOTORCONTROLCAN_OWNER_REQUESTS`), producer
slots (`MOTORCONTROLCAN_OWNER_PRODUCERS`), PDO routes
(`MOTORCONTROLCAN_PDO_ROUTES`, default 8) and discovery targets
(`MOTORCONTROLCAN_DISCOVERY_TARGETS`). Omitted counts derive from channel
capacity. Set one layout for the whole program. Native applications inherit it
from their imported target, and IDF components inherit it through their
dependency. Rebuild the bus and all consumers together when changing capacity,
version, SDK or toolchain. The development API has no cross-version binary ABI
guarantee.

Channels and ordinary requests each need at least one slot and share a maximum of
255. ESP-IDF accepts either count up to 254 when the other is one and the remaining
capacities fit. The supported S2, S3 and Linux ELF linkers reject a mixed layout even
when removing unused sections.

The project license is in LICENSE. NOTICE identifies the selected CANopenNode
code and its Apache-2.0 license. UPSTREAM.json lists the original file hashes.
