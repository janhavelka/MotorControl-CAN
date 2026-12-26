# CAN drive family selection, 2026-11-19

The owner asked (2026-11-19): "check other manufacturers - look at stepperonline too and for other lichuan drivers and
other respectible brands and pick the most common and best drivers out there - i want similar promptsets to
motorcontrol-rs for other manufacturers to expand this library". Inputs: the
[StepperOnline and Lichuan](2026-11-19_market_stepperonline_lichuan.md),
[Asian mass-market](2026-11-19_market_asia_mass_market.md) and
[Western industrial](2026-11-19_market_western_industrial.md) surveys, which extend the
[2026-10-23 survey](CANOPEN_DRIVE_SURVEY.md) and the [multi-drive decision](../multidrive_decision.md).

The November shortlist used documentation availability, application examples and
engineering contrasts. The surveys established no sales or installed-base ranking.
These families have [optional plans](../prompts/optional/README.md).
The [active driver packages](../prompts/driver/README.md) concern CL86-C.
Each additional family needs independent implementation and fixture evidence.

## Selected

| Family | Promptset | Reference pack | Protocol | Why |
| --- | --- | --- | --- | --- |
| Nanotec N5 (C5-E, CL4-E, PD4-C rows), FIR-v2213 | `docs/prompts/optional/nanotec_canopen/` | [nanotec_canopen](../reference/nanotec_canopen/README.md) | CANopen/CiA 402 | Mixed stepper and BLDC contrast with EDS for [specific models and firmware builds](../reference/nanotec_canopen/review.md) |
| maxon EPOS4 (Compact 50/5 CAN 541718 first; IDX later) | `docs/prompts/optional/maxon_epos4_canopen/` | [maxon_epos4_canopen](../reference/maxon_epos4_canopen/README.md) (originals local-only, see below) | CANopen/CiA 402 | Servo contrast with a documented ROS integration example |
| MKS SERVO42D/57D CAN | `docs/prompts/optional/mks_servo_can/` | [mks_servo_can](../reference/mks_servo_can/README.md) | Proprietary CAN | Low-cost closed-loop stepper candidate for testing motion without CANopen |
| Lichuan DS2-C (DS2, DS2-Mini, IBL-C, ISL-C) | `docs/prompts/optional/lichuan_ds2_canopen/` | [lichuan_ds2_canopen](../reference/lichuan_ds2_canopen/README.md) | CANopen/CiA 402 | Separate DS2, IBL and ISL EDS files with identity conflicts. No Mini EDS in the [review](../reference/lichuan_ds2_canopen/review.md). Profile torque is a documentary lead. |
| Lichuan C-family extensions (TL-C integrated, CL2) | `docs/prompts/optional/lichuan_c_extensions/` | [lichuan_c_extensions](../reference/lichuan_c_extensions/README.md) | CANopen/CiA 402 | Compare related Lichuan products and the D18 identity collision |
| MOONS' / Applied Motion STF-C, SSDC-C, TSM/TXM-C | `docs/prompts/optional/moons_canopen/` | [moons_canopen](../reference/moons_canopen/README.md) | CANopen/CiA 402 with vendor modes | Manuals and three EDS files cover two object layouts with model-specific limits |

## Not selected now

| Family | Reason | Next step |
| --- | --- | --- |
| StepperOnline DSY-C, IDS-C, BLD-515C | The attempted manual and EDS downloads failed during intake ([pack](../reference/stepperonline_dsy_canopen/README.md)); listings do not establish wire behavior | Review original manuals and EDS before planning a profile |
| Leadshine CAN variants (EM556-CAN, DMA882-CAN, ELD2-CAN, iSV2-CAN) | The separate CANopen technical manual and EDS were not found; the manual restricts disclosure | Obtain the CANopen manual and EDS with redistribution terms |
| Kinco FD1X4S-CA / iSMK, Delta ASDA-B3-M, Inovance SV660C, INVT SV-DA200 | Original CANopen manuals not obtained, or variant unclear | A source intake per family |
| Ingenia Everest/Capitan/Denali, Copley, Trinamic TMCM CANopen, FAULHABER MC V3 | Deferred pending a product choice and firmware evidence | A later round |
| ZLTECH ZLAC8015D, Damiao, CubeMars, ODrive, VESC, moteus | Two axes behind one node, or robot joint actuators with their own protocols | A separate survey; ODrive/VESC/moteus stay in [other CAN protocols](OTHER_CAN_PROTOCOLS.md) |

## Retrieval method note

The [maxon pack](../reference/maxon_epos4_canopen/README.md) retains the
manifest and review. Original documents and extracts are local-only by the
5 December decision. [Section 16](../reference/maxon_epos4_canopen/review.md)
records the subsequent audit corrections. The
[principles manifest](../reference/canopen_principles/SOURCES.json) records
the Kollmorgen AKD manual as remote-only.
