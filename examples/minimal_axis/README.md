# One axis on a supplied CAN owner

The [program](main.cpp) binds a common axis, reads its mode, enables, moves to a target,
requests HALT and releases. Every preparation and terminal is checked. An unconfirmed
result ends the sequence and reports its native execution and completion codes.

```sh
cmake -S . -B build -DMOTORCONTROLCAN_BUILD_CANOPENNODE=ON -DMOTORCONTROLCAN_BUILD_EXAMPLES=ON -DBUILD_TESTING=ON
cmake --build build --target minimal_axis
ctest --test-dir build -R "^minimal_axis$" --output-on-failure
```

The [desktop port](../../test/support/MinimalAxisBoard.cpp) supplies the sole owner, clock,
qualified synthetic evidence and fake CAN server. On a controller, implement the calls in
[Board.h](Board.h) on the existing CAN worker and supply that machine's own observations
before each operation. The application owns the response to an uncertain or refused command.
