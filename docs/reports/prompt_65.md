# Prompt 65 ? Installable bus and axis integration

The optional `MotorControl-CAN-Bus` 0.1.0 archive contains the CANopenNode
services, bus owner, concrete Lichuan axis session and TWAI adapters. A firmware
application can install the two matching archives and supply its own board
configuration, scheduling and axis evidence. The portable core keeps its
existing file allowlist and dependencies. Work started on synchronized
`main` at `6f7f23c` after prompt 64. The local VS Code settings belong to
other work.

## Component decision

The [package guide](../../packaging/bus/README.md) gives the full header,
target, dependency, installation and capacity contract. Native CMake exports
three components so an application that needs only SDO services can select
just those archives. ESP-IDF and PlatformIO compile the TWAI SDK driver from
the same versioned source package. The portable TWAI policy has its own native
target. The common axis operations are in the core. The Lichuan table and
its native session depend on the owner and ship with it. Examples retain CLI
grammar, board setup, fixture wiring and application storage.

The source exporter checks the upstream files against the retained CANopenNode
hash manifest. The port and 301 headers are dependencies of concrete service
storage. The private owner counter header accompanies source builds only. The
binary components install both licence texts, provenance and the package notice.
Development builds require matching versions and one capacity set. Rebuild
consumers with the library after changing a capacity or toolchain.

## Sibling audit

| Checkout and state | Behavior adopted |
| --- | --- |
| MotorControl-RS `3dfa4c6f6230e77f64b8bdfc9f6bce79b4918fca`, clean `main` | Adopt the explicit `library.json` export allowlist, the `CMakeLists.txt` ESP-IDF registration and installed CMake export, and `test/installed_consumer/CMakeLists.txt`'s `strict_consumer` exact-version lookup in isolation. |
| FieldCore-node `4e24a8559334b498483cb56fe6717cb9c010e90b`, clean `develop` | `platformio.profiles.generated.ini` pins libraries in `lib_deps`. `src/devices/i2c/Ads1115Module.h` includes the published library header and binds its application transport in `Ads1115Module::bind`. Retain that split for motor firmware. |

## Verification and review

The native package contract checks both source archives, hashes and binary
inventories, installed licences, exact dependency versions, relocation, partial
installs, custom capacities and a consumer with a mismatched layout. The native
probe links the installed owner. `scripts/check_bus_firmware.py` builds a separate
application outside the checkout with the two archives and checks the actual
compiler inputs. The ordinary firmware and stack gates also use the published
implementation. Strict Doxygen checks the core and optional public headers.

The independent surface and licence review identified the CANopenNode
transitive headers, the native versus SDK TWAI split, and the two distribution
licences. The stronger reviewer examined public headers and licensing. Host and firmware consumers were implemented independently and
integrated on the same branch. Packaging changes add no vendor objects,
transactions or hardware qualification. No bench run was required.

Local GNU 15.2 executed all three installed native consumers, partial-install and
capacity rejection tests, and the native probe (56 package commands). Pinned
PlatformIO built and linked the isolated S3 consumer with all five capacities
overridden and 105 compiler entries. The ordinary S3 Arduino build used both
archives with 128 compiler entries. A separate ESP-IDF 5.5.5 project built the
S3 firmware from the two packages with 526 compiler entries. Its CMake project
selects only `main` and its declared dependencies. An installed core labelled
0.0.9 was rejected during configuration with the required and actual versions.
The S2/S3 compiler stack gate passed at
`-Os` and `-Og`. Doxygen 1.13.2 extracted all 53 project headers, including the port and source-only helper.
The local Windows verifier reached its 600-second build limit. The same Ninja tree
was continued with additional compiler jobs. The exact-commit workflow runs
the independent Windows and sanitized Linux native suites.

Run-specific evidence is retained by the [verification workflow](https://github.com/janhavelka/MotorControl-CAN/actions/workflows/verify.yml)
for the actual commit.

## Independent package audit

The reviewers compared native and firmware package entry points with the full
prompt and archive inventories. Sibling packaging seams are **unchanged since
prompt 65** at the revisions recorded above. The stronger package reviewer
checked dependency resolution, both licensing paths and the actual installed
examples. The lead reviewed the package changes alongside the revised axis API.

PlatformIO accepted adjacent local libraries even when the core version differed
from the bus declaration. The bus build now checks the version of the core
header it compiles against. Both firmware package gates exercise a mismatched
installed core. The native consumer also checks the examples' own CMake target
declarations. Package discovery preserves application variables and rejects a
partial installation with no usable component.
The same pinned CANopenNode files, Apache-2.0 text, project licence and notice
remain in the bus distribution. The core retains its original export allowlist.

The audit ran 57 isolated native package commands, including 14 installed-example
checks. The packed S3 builds checked 105 Arduino and 526 ESP-IDF compiler
entries. Both firmware gates rejected the intentionally mismatched core. The
strict Doxygen gate extracted all 53 project headers. Compiler stack checks
covered S2 and S3 at both optimization settings.

## December 2 package audit

The ESP-IDF 5.5.5 configuration parser replaced a request for 126 channels
and one ordinary request slot with two channels. For one channel and 254
ordinary slots it restored the derived slot count. Both layouts compile
against the public header. The packaged menu now permits either dimension
up to 254. The public header checks their combined limit of 255. The isolated
IDF gate resolves both extreme configurations with the real configuration
generator. The TWAI adapter shares four slots at the default capacity across
SDO, NMT, SYNC and RPDO. The owner tracks one external handoff per SDO
channel and one per other service. A full adapter can refuse a handoff.

Section garbage collection previously allowed a translation unit with nine
ordinary slots to link against an adapter built with six. The supported Linux
and Xtensa ELF builds now retain the reference to the configured capacity tag.
Xtensa retains one four-byte read-only pointer for a matching program. The
S2 and S3 compilers each linked matching application and adapter objects and
rejected the same build with one mismatching application object. The isolated
firmware gate changes the capacity of one package source and checks the exact
missing tag at link time.

The local packed S3 consumers passed with 108 Arduino compiler entries and
529 ESP-IDF entries. Both linked the matching application and rejected the
incompatible layout and core version. Each linked map contains one four-byte
capacity reference. Neither ELF retains the assembly emitter. PlatformIO's
packed bus tarball and the source ZIP contained the same 54 files.

The Linux-hosted firmware checks on `1570bbee` both linked the normal
application and correctly refused the incompatible layout. The verifier
expected the demangled diagnostic emitted on Windows. It now checks the
exact missing specialization in either linker spelling. Replaying all four
captured diagnostics passed, and changing the slot count, PDO route count
or undefined-reference diagnostic made each capture fail verification.

| Checkout and state | Packaging seam inspected |
| --- | --- |
| MotorControl-RS `97d61147d25eca77f46147b88e605539ceb59b5a`, clean `main` | `library.json` excludes repository-only material through its export allowlist. `CMakeLists.txt` registers the ESP-IDF component and installs its native CMake targets. Both conventions still apply. |
| FieldCore-node `b5ab02a9a0246bd258a9c61031bf96f216e3163e`, clean `rodtester` | `platformio.profiles.generated.ini` pins ADS1115 in `lib_deps`. `Ads1115Module::bind` in `src/devices/i2c/Ads1115Module.cpp` supplies the application transport. The CAN package retains this consumer boundary. |
