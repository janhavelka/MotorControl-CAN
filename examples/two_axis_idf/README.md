# Two-axis ESP-IDF consumer

This ESP32-S3 example uses the core and bus exports, one TWAI controller,
one receive owner and two independent CL86-C bindings. The ESP-IDF entry
starts with CAN inactive. The console accepts an explicit
`start-exclusive TX RX BITRATE NODE1 NODE2` and `mode AXIS` (1 or 2).
Use unsigned decimal values separated by spaces or tabs. The parser
rejects missing separators, overflow and trailing arguments before
starting the controller or requesting a mode read.
The start command asserts exclusive use of both SDO servers and that old
local and remote work cannot be mistaken for current replies. Check the
actual board, transceiver, pins, bitrate and connection set before using
the console. The separate [minimal example](../minimal_idf/README.md)
retains its single-axis mode read.

For an isolated build, place the extracted core and bus packages under
`components/` in a copy of this example. The repository's compile-only
gate does this outside the checkout with reviewed ESP-IDF 5.5.5.

```sh
python scripts/check_bus_firmware.py --target idf --build-dir .build/firmware-bus-idf
```

The gate builds this passive two-axis image and two separate single-axis
minimal images, one passive and one with an opt-in mode read. The opt-in
node, pins and bitrate are compile-fixture inputs. Confirm the actual board
and wiring independently before using any of the examples on a controller.

The example owns its stationary storage and takes monotonic microseconds
from its caller. The board layer supplies an interlock and one-use
read reviews. The shipped entry has neither, so it admits no motion or
unknown-effect acquisition. Integrators call the same `Application` methods
that the host fake exercises.

- Service both axes each turn with one receiver. The owner dispatches
  heartbeat, PDO and EMCY during SDO work. A map and sample qualification
  need separate evidence. A boot or new map epoch leaves delayed same-ID
  samples unqualified until an independent retirement boundary is established.
- Confirm the physical binding independently, including between drives
  with equal CANopen identity tuples. Supply an expiring inspection and
  declared wiring. Select width overrides only for the two evidenced
  specimen signatures described in the read API. Refresh typed identity,
  assignments, soft limits, status, feedback and effective input levels.
  CONTROL is an additional explicitly reviewed read. Keep each upload
  review tied to the exact specimen, request, field, width and deadline.
- Supply current measured record scope and explicit coordinates. Enable
  and absolute position use the record checks. Finite velocity requires
  the precise P2 forward-trial scope, including a current reservation's
  subdivision and current CONTROL. Its exact +30 motor rpm command,
  200 ms ramps and 12 s duration belong to the separately admitted
  mode 3 case. No mode selection is part of these operations. The
  example's ordinary release is limited to mode 1.
- Before a download, the callback matches the binding, sequence and exact
  transfer. Every ordinary SDK submission attempt repeats session preflight
  and checks the board interlock, route and accumulated EMCY evidence.
  A deferred position download can lose its reference before submission.
  The first enable or release word needs a refresh no older than one second.
  Each later enable word uses the preceding word's accepted observation
  with the same age limit. This time limit is an example policy.
  An explicit quick stop has its own request and
  result. An unconfirmed quick stop is a best-effort command.
- Use increasing request IDs. Consume the ordinary or stop result before
  reusing its slot. Each result owns its operation values and needed
  error and uncertainty, with the original route generations. A refresh
  transaction has its own retained result and owns the read lane until
  it settles. A local timeout or cancellation is never a motor stop.
- After loss, explicitly resolve the route and reopen it. The example uses
  a distinct-object drain marker under the stated ordered, exclusive
  server premises. Identical late replies remain ambiguous on the wire.
  Inspect the specimen again and reacquire fresh approval and typed reads.
  Standstill acknowledgement is explicit. Submit a new request only with
  the new prerequisites. Keep earlier uncertain results as history.

The [P8 host exit](../../docs/reports/P8.md#12) and the
[integrated host audit](../../docs/reports/residual_software_audit.md#28)
record the fake coverage, compiled images and remaining physical tests. The example uses a
16 KiB main task stack. The static check covers known compiled edges and
reports the remaining SDK and indirect-call gaps. Measure heap, stack and
service gaps under load on the actual board. The console uses nonblocking
input and its display is for the default read-only image. A motion
integration needs bounded output handling and a measured receive budget.
