# 10 Build isolated native and ESP-IDF consumers

Follow the [queue](README.md) for this stage only. Read the
[parent](26_handoff.md) and [progress](PROGRESS.md).
Use host tests, retained evidence and compile-only builds. Leave ports,
flashing, live CAN and the two-axis motion path for their own assignments.

## Evidence

Check the [findings](../../reports/residual_software_audit.md#01) from [stage 01](01_claims.md) and these differences
in the current tree before adding code.

- [owner_preview](../../../examples/owner_preview/CMakeLists.txt) can
  discover the owner package and already runs inside the
  [installed examples](../../../test/installed_examples/CMakeLists.txt)
  build. [minimal_axis](../../../examples/minimal_axis/CMakeLists.txt)
  links the probe and a test board. The
  [I02 test](../../reports/residual_software_audit.md#installed-consumer--i02)
  exercises a relocated test consumer.
- [minimal_idf](../../../examples/minimal_idf/README.md) defaults to
  inactive. [check_minimal_idf](../../../scripts/check_bus_firmware.py)
  currently injects an opt-in read, test GPIOs and nondefault capacity
  settings. Its compiler check assumes ESP32-S3. Those settings are
  compile fixtures and confer no permission to operate a board.

## Work

1. Demonstrate a minimal native C++11 application using only the two
   installed exports. Prefer reusing an existing public example. Copy
   just its application files outside the checkout, configure against
   relocated prefixes and run it without test support, probe sources or
   sibling headers. Verify its calls, link inputs and package discovery.
   Keep the existing umbrella and negative package tests.
2. Extend the IDF gate to build and link the unmodified passive example
   from the same package ZIPs as the opt-in read, in separate fresh build
   trees. Check the actual resolved option, default capacities, target,
   compiled inputs and package versions. Preserve the existing enabled
   build with its capacity overrides and wrong-layout and wrong-core
   checks. Detect leaked configuration or checkout paths in either build.
3. Exercise the actual startup decision with host fakes. Check that the
   passive path and invalid board configuration leave TWAI unopened and
   send zero frames. Verify the enabled mode read on synthetic input,
   including a failed read and controller retirement. Keep the explicit
   read option separate from any command to write. A linked ELF alone
   gives no runtime evidence.

## Exit

Run `owner_preview`, `minimal_axis`, `fieldcore_consumer`, `twai_driver`
and `firmware_build_contract` in a configured CTest build, plus new
regressions. Run these gates with the pinned SDK active for the last one.

```sh
python test/package_test.py --compiler g++
python scripts/check_bus_firmware.py --target idf --build-dir .build/p8a-bus-idf
```

Record the isolated native run, both IDF configurations, startup assertions
and any missing toolchain in `docs/reports/P8.md` under `## 10`. Create
the report if absent. Link the section from [progress](PROGRESS.md) and
update the P8 row. Keep P8 open for the guarded consumer, attended
evidence and candidate checks.
