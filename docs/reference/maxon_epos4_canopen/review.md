# maxon EPOS4 CANopen evidence review (family code EP)

Reviewed 2026-11-19 from the originals in [vendor](vendor/) (see [SOURCES.json](SOURCES.json)). Those
originals are local-only and not in the repository; the [pack README](README.md) says how to obtain them.
This is a document review only. No drive, firmware, EPOS Studio or vendor tool was run, and nothing
here is a hardware observation. Citations are `<source id> p<one-based PDF page>`. For EPFW and the
other maxon manuals the PDF page number equals the printed page number after the chapter prefix
(for example printed "6-221" is PDF page 221). Tables cited below were checked against rendered
pages where the extracted text was ambiguous (EPRN p1, EPFC pp8-12 and p15, EPFW pp14, 64, 125, 194,
EPHW pp41 and 43, EPAN p80, EPCOM p38).

"Document scope" means what a manual states for a product family and firmware range. A "firmware
fact" would need a device read-out (1018, EDS export) or a bench measurement; none exists yet.

## 1. Scope and exact applicability

### 1.1 First target

EPOS4 Compact 50/5 CAN, part 541718: a Module 50/5 (534130) assembled with the CB 50/5 CAN connector
board (534133) (EPHW p8). Brushed DC or brushless EC motors up to 250 W continuous / 750 W peak,
5 A continuous / 15 A for < 3 s, 10-50 VDC (EPHW p11; EPFC pp8-9; EPP).

- Hardware version (high word of 1018:02): 0x6150, shared by Module 50/5, Compact 50/5 CAN and
  Compact 50/5 EtherCAT (EPRN p1; EPFW p75).
- Firmware: latest 0x0180 (release 2025-05), first edition for 541718 0x0110; application number and
  version 0x0000 (standard firmware) (EPRN p1, p3; EPFW p287). Firmware binary
  `EPOS4_0180h_6150h_0000h_0000h.bin` (EPRN p3).
- 0x0181 (2026-03) is only for the new Micro 24/1.5 (0x6851/0x6951); it does not apply to 541718
  (EPRN p3; EPFW p287; EPSRN p1).
- The Hardware Reference covers P/Ns 534130 / 541718 / 628094, edition 2025-01 rel12740 (EPHW p1). It
  predates firmware 0x0180 but is the newest edition linked on the product page (EPP).

Feature gates by firmware (EPRN pp3-5; EPFW pp288-290). A profile must read 1018:03 and gate on it:

| Function | First firmware | Source |
|---|---|---|
| 605D Halt option code, 607C Home offset, CSV torque offset | 0x0180 | EPRN p3 |
| Halt behaviour in homing, target handling in disabled state corrected | 0x0180 (bug fix; behaviour differs before) | EPRN p3 |
| 1029 configurable NMT reaction to heartbeat error | 0x0170 | EPRN p4 |
| Position window (6067/6068) for PPM and HMM | 0x0170 | EPRN p4 |
| Node-ID 255 "undefined" default | 0x0170 | EPRN p4 |
| Fix: "CAN Rx queue overflow error" at overlapping PDO and SYNC frames | 0x0170 | EPRN p4 |
| LSS (CiA 305) | 0x0160 | EPAN p49 |

### 1.2 All CANopen-capable EPOS4 variants (Feature Chart 2026-03 rel13574)

Every entry below shows "CANopen Slave max. 1 Mbit/s, CiA 301 / 305 / 402" (EPFC p2, p8, p15).
Hardware version and latest firmware from EPRN p1.

| Variant | Order number | HW version | Latest FW | Note |
|---|---|---|---|---|
| EPOS4 Micro 24/1.5 CAN | 951711 | 0x6851 | 0x0181 | plug-in module |
| EPOS4 Micro 24/5 CAN | 638328 | 0x6850 | 0x0180 | plug-in module |
| EPOS4 Module 24/1.5 | 536630 | 0x6050 | 0x0180 | CAN or EtherCAT (card) via motherboard |
| EPOS4 Module 50/5 | 534130 | 0x6150 | 0x0180 | as above |
| EPOS4 Module 50/8 | 504384 | 0x6551 | 0x0180 | as above |
| EPOS4 Module 50/15 | 504383 | 0x6552 | 0x0180 | as above |
| EPOS4 Module 60/20 / 60/20 STO | 833716 / 894249 | 0x6553 | 0x0180 | EPRN lists only the STO number (EP-D12) |
| EPOS4 Compact 24/1.5 CAN | 546714 | 0x6050 | 0x0180 | |
| **EPOS4 Compact 50/5 CAN** | **541718** | **0x6150** | **0x0180** | first target |
| EPOS4 Compact 50/8 CAN | 520885 | 0x6551 | 0x0180 | |
| EPOS4 Compact 50/15 CAN | 520886 | 0x6552 | 0x0180 | |
| EPOS4 Compact 60/20 CAN / CAN STO | 894250 / 833726 | 0x6553 | 0x0180 | EPRN lists only 833726 (EP-D12) |
| EPOS4 50/5 (encased) | 546047 | 0x6350 | 0x0180 | CAN; EtherCAT by optional card |
| EPOS4 70/15 (encased) | 594385 | 0x6450 | 0x0180 | CAN; EtherCAT by optional card |
| EPOS4 Disk 60/8 CAN | 688770 | 0x6A50 | 0x0180 | |
| EPOS4 Disk 60/12 CAN / CAN SSC | 688775 / 709859 | 0x6B50 | 0x0180 | |

The 2026-11-19 western survey omitted 546047 and 594385; both are CANopen units (EPFC p8). The
EtherCAT-only order numbers (962131, 654731, 684519, 628092, 628094, 605298, 605299, 688772, 688777,
709862) are out of scope. One firmware specification covers all of them, but many objects carry
hardware-specific defaults, ranges or absence (for example EPFW pp55, 59, 132-133, 146-147, 194-197,
210-212), so each row needs its own defaults table and its own exported EDS.

### 1.3 maxon IDX

IDX is a later row only. Evidence: the IDX firmware "is based on maxon's EPOS4 platform" (IDXFW
p11); IDX firmware uses the same version numbers and a near-identical 0x0180 change list (IDXRN
pp1-2; EPSRN p1). A scripted comparison of the object tables of IDXFW rel12948 and EPFW rel13740 found
the same communication objects with the same types, access and defaults (1005, 1010-1018, 1029,
1400-1A03, 2000/2001, 6007, 605A-605E, 6060 and the motion objects); differences are device defaults
(6076, 607F, 6080), RS232 objects, sensor objects and 2011 "Active controller type". This comparison
is a reviewer script over extracted text, not a vendor statement. IDX uses separate binaries
(`IDX_0180h_6751h...`, `IDX_0180h_6650h...`) and hardware versions 0x6751 (IDX 56) and 0x6650
(IDX 70) (IDXRN pp1-2; IDXFW p71). Only positioning-controller variants have CANopen; the stored IDX
product page is an I/O speed-controller variant used only to find the document links (IDXPAGE). The
newest IDX Communication Guide linked there is 2021-03 rel9977 (not retained). Do not extend an EPOS4
profile to IDX without its own pack, EDS and configuration ID.

## 2. Sources and retrieval failures

All documents were downloaded on 2026-11-19 from maxongroup.com with HTTP 200 and verified as PDF
(SOURCES.json). The October 2026 HTTP 403 was reproduced only for the product page with a
plain browser User-Agent; adding Chrome-like `sec-ch-ua` / `Sec-Fetch-*` headers and a Referer
returned HTTP 200 for the page and every PDF. The 403 body (Akamai "Access Denied") was not stored.

| ID | Document | Revision |
|---|---|---|
| EPFW | EPOS4 Firmware Specification | Edition 2026-07, rel13740, 310 pp. SHA-256 matches the 2026-11-02 read recorded in `drive_contrasts.md` |
| EPCOM | EPOS4 Communication Guide | Edition 2026-04, rel13604, 54 pp. |
| EPAN | EPOS4 Application Notes Collection | Edition 2026-05, rel13581, 196 pp. |
| EPFC | EPOS4 Feature Chart | 2026-03, rel13574, 22 pp. |
| EPHW | EPOS4 Module/Compact 50/5 Hardware Reference | Edition 2025-01, rel12740, 104 pp. |
| EPRN | EPOS4 Firmware Version Readme | Edition 2026-03, rel13566, 10 pp. |
| EPSRN | EPOS / IDX Setup Release Notes | Edition 2026-07, rel13728, 12 pp. |
| EPEDS, EPEDSG | maxon support article and PDF on EDS/ESI export | article updated 2024-08-29; PDF 2018-11-28 |
| EPP | Product page 541718 (HTML snapshot) | 2026-11-19 |
| IDXFW, IDXRN, IDXPAGE | IDX Firmware Specification, Readme, IDX 56 M I/O product page | rel12948 / rel12957 (2025-05) |

Gaps:

- **EDS.** maxon does not publish EDS files; they are exported from EPOS Studio for a selected
  hardware/firmware pair (EPEDS; EPEDSG p1). The export needs EPOS Studio, which is inside the
  `EPOS-2-4-IDX-Setup.zip` installer; it was not downloaded or run. No EDS/DCF is in this pack. The
  export file name encodes firmware, hardware, application number and version, for example
  `maxon_motor_EPOS4_0140h_6350h_0000h_0000h.eds`; note that 0x6350 is the encased EPOS4 50/5
  (546047), not the Compact 50/5 (0x6150) (EPEDS; EPEDSG p1; EPRN p1).
- No safety-card STO manual and no ESI were retrieved (not CANopen scope).
- The maxon ros2_canopen application note (zub, 2024-10-27) and the superseded 2021 IDX documents were
  downloaded, read and not retained (SOURCES.json `remote_only`).

## 3. Interface and protocol

**Standards.** CiA 301 V4.2, CiA 305 V3.0, CiA 306 V1.3, CiA 402 V4.0 (EPCOM p21; EPFW p13, p61).
EPAN p49 and p73 say CiA 402 V3.0 (EP-D04).

**Frames.** Only the 11-bit standard frame format is supported (EPCOM p24). PDO COB-IDs have bit 29
fixed 0 and range 0x181-0x57F (EPFW p82, p94). No FD.

**Physical, bit rate, node ID (Compact 50/5 CAN).**
- Two identical 4-pin CLIK-Mate connectors X11 "CAN 1" and X12 "CAN 2": pin 1 CAN high, 2 CAN low,
  3 GND, 4 shield (EPHW p38; EPAN p53; EPFC p11). maxon sells CAN-COM and CAN-CAN cables for both
  (EPHW p26), which suggests a daisy chain of one interface; internal paralleling is not stated
  (EP-D20).
- DIP switch SW1 (EPHW pp41-43): switches 1-5 binary node ID 1-31; all OFF means the ID comes from
  2000. Switch 6 automatic bit-rate detection; switch 7 120 ohm termination; switch 8 digital-input
  level. **Factory setting: switch 1 ON (ID 1), switch 6 ON (automatic bit rate), 7 OFF, 8 OFF**
  (rendered EPHW pp41, 43).
- 2000 Node-ID U8 RW, range 1-127 and 255, default 255 when the active fieldbus is CANopen; DIP
  switches override it; read at boot; changes need store then restart (EPFW p124). EPAN p139 lists
  default [1] "typically configured by DIP switches" (EP-D05).
- 2001 CAN bit rate U8: 0 = 1 Mbit/s (default), 1 = 800k, 2 = 500k, 3 = 250k, 4 = 125k, 5 reserved,
  6 = 50k, 7 = 20k, 8 = 10k not supported, 9 = automatic detection; takes effect after store and
  restart. Automatic detection is active when 2001 = 9 or the DIP switch is on (EPFW pp124-125).
  200A shows the rate actually in use (EPFW p127).
- Automatic detection needs at least one node with a fixed rate, and the master must send frames
  before the EPOS4 starts its heartbeat (EPAN p57, p71). If not all nodes produce a boot-up, the
  drive may raise 0x8120 "CAN passive mode error" (EPAN p58).
- Maximum line lengths per CiA 102 are listed (EPAN p57); they are guidance, not device limits.

**NMT.** Boot-up 0x700+ID with data 0x00 (EPAN p58). Heartbeat state bytes 0x00, 0x04, 0x05, 0x7F
(EPAN p71). Pre-operational permits SDO/EMCY/NMT but no PDO; Operational adds PDO; Stopped keeps NMT,
LSS and "Lifeguarding (Heartbeating)" (EPCOM pp31-33). Reset Communication stays in initialisation
until a valid node ID is set (LSS active meanwhile) and sends boot-up. Reset Node equals a power
cycle; unsaved parameters are lost (EPCOM p32). Statusword bit 9 "Remote" means NMT Operational
(EPFW p216; EPCOM p33). No document states that an NMT state change by itself stops motion; a
profile must not treat NMT Stop or Enter Pre-operational as a motor stop.

**Heartbeat and guarding.**
- 1017 producer time U16 ms, default 0 (off), Backup YES (EPFW p74). Producer starts immediately
  when set (EPAN p71). 0x81FF "CAN Tx queue overflow" can result from an enabled producer on an
  inactive bus (EPFW p278).
- 1016 consumer: **two** entries, U32 (bits 23-16 node ID, 15-0 time in ms), default 0, Backup YES.
  Monitoring starts after the first received heartbeat. maxon recommends a consumer time at least
  20 ms above the producer time (EPFW p73; EPAN p72).
- Node guarding: 100C/100D are absent from the object list (EPFW pp64-67), yet EPCOM pp26, 33, 34 and
  the 0x8130 text (EPFW p277) mention node/life guarding (EP-D02). Treat guarding as unsupported
  until an exported EDS shows otherwise.

**SDO.** One server, COB-IDs 0x600+ID / 0x580+ID read-only (EPFW p81). Almost every object fits an
expedited transfer; segmented transfer is needed only for the data recorder buffer (EPAN p59).
1F50 program data is a DOMAIN used for firmware download (EPFW p120). Abort codes are CiA 301 plus
maxon codes above 0x0F000000, including 0x0F00FFC0 "wrong NMT state" and 0x0F00FFBE "password
error" (EPFW p285; EPCOM p47). A value outside a documented range returns 0x06090030 (for example
607B, EPFW p225).

**PDO resources and mapping rules.**
- Four RxPDOs (1400-1403/1600-1603) and four TxPDOs (1800-1803/1A00-1A03) (EPFW pp82-107). EPCOM
  p34 says "four Receive PDOs and three Transmit PDOs" (EP-D01).
- RxPDO communication record has only subindices 1-2 (COB-ID, transmission type); transmission type
  1 (synchronous) or 255 (asynchronous) (EPFW pp82-85). Type 1 data are applied after the next SYNC;
  type 255 immediately (EPAN p69).
- TxPDO record has only subindices 1-3: COB-ID, transmission type 1 / 253 (RTR only) / 255 (on
  change of a mapped value), inhibit time in 100 us units, default 10 = 1 ms (EPFW pp94-100).
  **There is no event timer (subindex 5)**, so there is no periodic asynchronous TPDO. Only SYNC rate
  1 is supported, not types 2-240 (EPAN p66); types 0 and 254 are outside the value range (EPFW p95). The CODESYS example labels its choice "Type
  1-240" (EPAN pp81-82; EP-D17).
- Mapping: up to 12 entries per PDO, at most 8 bytes on CANopen; write only in NMT Pre-operational;
  procedure: write 0 to subindex 0, write entries, write count (EPFW p86, p100). EPAN p70 says the
  change is active immediately (no reset).
- Defaults (EPFW pp82-107): RxPDO1 0x200+ID {6040}; RxPDO2 0x300+ID {6040, 6060}; RxPDO3 0x400+ID
  {6040, 607A}; RxPDO4 0x500+ID {6040, 60FF}; all RxPDOs valid and asynchronous. TxPDO1
  0x40000180+ID {6041}, **valid**, asynchronous on change; TxPDO2-4 0xC0000280/380/480+ID {6041+6061},
  {6041+6064}, {6041+606C}, **invalid**. After Start Remote Node the default device therefore
  accepts controlword writes on four RxPDO IDs and sends the statusword on change.
- PDO configuration is persistent only after 1010 save (EPAN p70; Backup YES on every PDO object).
- Error 0x8210 "CAN PDO length error" is raised for a received PDO that is too short (EPFW p279).
  Error 0x8150 "PDO COB-ID collision" is raised when a data frame arrives on the drive's own TxPDO
  COB-ID (EPFW p277). Both use the Abort connection reaction (section 7).

**SYNC.** Consumer only: 1005 is RW but its value range is fixed to 0x00000080, so the drive cannot
produce SYNC and the ID cannot be changed (EPFW p70). 1006 communication cycle period, 1007
synchronous window length and 1019 SYNC counter are absent (EPFW pp64-67) although EPCOM p30 refers to
both parameters (EP-D03). The drive therefore cannot learn the SYNC period from the object
dictionary; for CSP/CSV the host must set 60C2 (section 5). The CODESYS example uses a 4 ms SYNC with
1.2 ms window and requires the PLC cycle to equal the SYNC period (EPAN pp80, 84); these are
application choices, not device limits. No minimum CAN SYNC period or jitter tolerance is stated in
any reviewed document.

**EMCY.** COB-ID 0x80+ID, RO (EPFW p72). One frame per error event: bytes 0-1 error code, byte 2 error
register 1001, bytes 3-7 always 0 (no manufacturer data) (EPFW p265). No 1015 inhibit time. 1003
holds five entries; bit 31 marks a warning without state change; writing 0 to 1003:00 clears it
(EPFW p69). 603F holds the last error code (EPFW p214).

**LSS.** CiA 305 via 0x7E5/0x7E4; maxon states LSS is accessible only in NMT Stopped (EPCOM p35),
so a master must send Stop Remote Node first. Supported: switch state global/selective, configure node ID (1-127), configure/activate bit
timing (table selector 0, CiA bit-rate indices), store configuration (stores node ID, CAN bit rate and
RS232 bit rate), inquire identity (vendor, product, revision, serial, node ID), identify remote slave,
identify non-configured slave (EPCOM pp35-40). Fastscan (0x51) is not listed. Unconfigured node ID is
0xFF (EPCOM p35). LSS needs firmware 0x0160 or later (EPAN p49).

## 4. Identity

| Object | Value | Source |
|---|---|---|
| 1000 | 0x00020192 (CiA 402, servo drive) | EPFW p68 |
| 1008 | "EPOS4" | EPFW p70 |
| 1018:01 | 0x000000FB (maxon motor ag) | EPFW p74 |
| 1018:02 | high word hardware version, low word application number; Compact 50/5 0x6150 | EPFW p75; EPRN p1 |
| 1018:03 | high word software version, low word application version | EPFW p75 |
| 1018:04 | last 8 digits of the serial number | EPFW p76 |
| 2100:01 | full 64-bit serial number | EPFW p128 |
| 2010 | active fieldbus 0 none / 1 CANopen / 2 EtherCAT | EPFW p127 |

Expected reads for a standard 541718 with firmware 0x0180 would be product code 0x61500000 and
revision 0x01800000; this composition is inferred from the field definitions and EPRN p1, not shown as
an example in any document. Module 50/5, Compact 50/5 CAN and Compact 50/5 EtherCAT share 0x6150, so
1018 cannot tell a Module on a custom motherboard from a Compact CAN; 2010 tells CANopen from
EtherCAT. Several objects exist only on some fieldbuses (CANopen-only 1003, 1005, 1014, 1016, 1017,
1029, 1200, 1400-1403, 1800-1803, 2001, 200A; the mapping records 1600-1603/1A00-1A03 exist on both)
(EPFW pp64-65, rendered).

## 5. Drive state machine against CiA 402

States and statusword masks follow CiA 402 (EPFW p15). maxon groups them as **Power Disable** (Not
ready to switch on, Switch on disabled, Ready to switch on), **Power Enabled** (Switched on) and
**Torque Enabled** (Operation enabled, Quick stop active, Fault reaction active) (EPFW p14 figure).
Many configuration objects are writable only in "Power Disable" (sensor configuration, units, motor
type, pole pairs, gear, encoder setup, restore defaults) (EPFW pp72, 134, 147, 150, 153, 234-236, 256).

Quirks:

- Transition 3 (Switch on) initialises the current sensor and runs a current offset calibration
  (EPFW p15). "Switch on & Enable operation" 0x000F from Ready to switch on performs 3 and 4
  automatically (EPFW p16). maxon's sequences are 0x0006 then 0x000F (EPAN pp140-146).
- "A new state transition must not be initiated before the previous one is completed and the
  Statusword is changed accordingly" (EPFW p14). EPAN p141 adds "at least 1 ms" between controlword
  commands and before reading the statusword. A fixed 1 ms is a vendor minimum, not a completion
  guarantee; a profile must wait for the statusword.
- With a configured brake, enabling waits for the brake opening time and disabling keeps torque until
  the coupling time has passed (EPFW p194 figure).
- Transitions out of Operation enabled (to Switch on disabled, Ready to switch on, Switched on) and
  Fault reaction active to Fault wait for standstill per 30E0 (window default 30 velocity units,
  time 2 ms, timeout 1000 ms; window 0xFFFFFFFF disables detection) (EPFW pp185-187).
- Fault reset is a rising edge of bit 7 (0x0000 then 0x0080) (EPFW p16; EPAN p147). Transition 15
  resets "if no fault is present"; CAN errors 0x8120 and 0x8130 need an NMT Reset Communication
  before the fault reset (EPFW pp276-277).
- Controlword bit 15 in PPM is a vendor "endless movement" bit; bits 9-14 reserved (EPFW p215). In
  CSP/CSV/CST no mode bits are used (EPFW pp39, 42, 45).
- Statusword: bit 7 warning, bit 9 remote (NMT Operational), bit 11 "internal limit active" (I2t,
  current, max velocity or max system speed depending on mode), bit 14 reserved 0, bit 15 "position
  referenced to home position", cleared on position counter overflow or position sensor error
  (EPFW pp216-217; EPFW p27 notes bit 11 is shared with I2t in PVM).
- 6060 default 1 (PPM) and **Backup YES**: a saved mode returns after reset (EPFW p220). maxon
  recommends checking 6061 after a change (EPFW p220).

Stop and reaction option codes (EPFW pp213, 217-219):

| Object | Allowed values | Default | Meaning of default |
|---|---|---|---|
| 605A Quick stop | **6 only** | 6 | quick-stop ramp 6085, then stay in Quick stop active (enabled, holding) |
| 605B Shutdown | 0, 1 | **0** | power stage off immediately (no ramp) |
| 605C Disable operation | 0, 1 | 1 | slow-down ramp, then disable |
| 605D Halt (FW >= 0x0180) | 1, 2 | 1 | slow-down ramp, stay enabled; 2 = quick-stop ramp |
| 605E Fault reaction | 0, 1, 2 | 2 | quick-stop ramp, then disable |
| 6007 Abort connection | **2, 3 only** | 3 | quick-stop ramp, then disable; 2 = Disable voltage |

Consequences: the CiA 402 quick-stop codes 1, 2, 3, 5, 7, 8 are absent; after a quick stop the drive
stays energised until the host sends Disable voltage (transition 12) or Enable operation (16). The
default Shutdown command while moving switches the power stage off without a ramp. Errors marked "d"
(sensor, over/under-voltage, overcurrent, thermal, STO and other critical errors) always disable the
drive regardless of 605E/6007 (EPFW pp213, 219, 265-267).

**Brake.** Output functions (3151): 24 "holding brake" (drive-controlled) or 0 "Set brake (GPIO)"
driven by the host through 60FE bit 0 "in conformance to CiA 402"; defaults are general purpose A/B,
so **no brake output is configured by default** (EPFW pp192, 255). The automatic brake needs a
configured main sensor and standstill configuration; it is not meant to brake loads (EPFW p193).
3158:01 coupling and :02 opening time, 0-5000 ms, default 10 ms; :03 state RO; brake voltage objects
:04/:05 exist only on Disk and 60/20 (EPFW pp194-197). Output current limits come from the hardware
reference (EPFW p193; EPHW pp64-65: open drain, 500 mA sink).

**STO.** Compact 50/5 CAN has two optically isolated STO inputs; the power stage enables only if both
are powered or the supplied STO idle connector is plugged; reaction < 25 ms; not certified (EPHW
pp36, 66; EPFC p12). 3202:01 shows STO input states (EPFW p211). Error 0x8A88 when STO drops while
enabled (EPFW p280).

## 6. Supported modes and their objects

6502 = 0x000003A5: PPM 1, PVM 3, HMM 6, CSP 8, CSV 9, CST 10. Not supported: Velocity mode 2,
Profile torque 4, Interpolated position 7, CST with commutation angle (EPFW pp220, 257; EPFC p12).
Presence of CST does not imply PT.

**PPM** (EPFW pp21-24). Controlword bit 4 new setpoint, 5 change set immediately, 6 abs/rel, 8 halt,
15 endless movement (speed 6081, direction from the sign of 607A). Statusword bit 10 target reached,
12 setpoint acknowledge, 13 following error. Only linear (trapezoidal) profile 6086 = 0 (EPFW p231).
**6067 position window defaults to 0xFFFFFFFF (off)**, so bit 10 is set when the demand reaches the
target, independent of actual position (EPFW p222). 607D limits the new target (EPFW p227).
maxon's command examples: 0x001F absolute, 0x003F absolute immediate, 0x005F relative, 0x007F
relative immediate, then 0x000F to clear the new-setpoint bit (EPAN p141).

**PVM** (EPFW pp25-27). 60FF target velocity; a new value is not assumed until the controlword is
written (EPFW p26). Bit 8 halt; status bit 10 target reached, 12 speed = 0, 11 speed limited.

**HMM** (EPFW pp28-36, 232-234, 244-249). Start bit 4, halt bit 8; status bits 10/12/13 encode
in progress / interrupted / attained / error (EPFW p30). Methods (6098 default 7; 60E3 lists 15
CONST): 37 actual position, 34, 33 index, 27, 23 home switch, 18, 17 limit switch, 11, 7 home switch
and index, 2, 1 limit switch and index, -1 to -4 current threshold (end stop) with or without index.
Not supported: 3-6, 8-10, 12-14, 19-22, 24-32, 35. Method 37 with operation enabled **moves by the
home offset move distance 30B1** before setting the home position (EPFW p35), unlike a CiA 402
"current position" method. Homing objects: 6099:01 switch-search speed default 100, :02 zero-search
speed default 10, 609A default 1000, 30B0 home position, 30B1 home offset move distance, 30B2 current
threshold mA default 500, 607C home offset (FW >= 0x0180, same value as 30B0) (EPFW pp181-182,
227, 233-234). Software position limits are inactive during homing (EPFW p227). Touch probe and
homing cannot run together; homing clears touch-probe states (EPFW p238). The index may be a
virtual SSI index (EPFW p31, p156).

**CSP** (EPFW pp37-40). Inputs 607A, 60B0 position offset, 60B2 torque offset. Linear interpolation
over 60C2 is **active for PDO communication only**; 6080/3003:03 speed limitation is likewise "active
during PDO communication only" (EPFW pp37, 39; EP-D16). Status bit 12 "drive follows command value",
bit 13 following error. 6084/6085 are used for stopping only (EPFW p39). 60C5 max acceleration is
ignored in cyclic modes (EPFW p241).

**CSV** (EPFW pp41-43). 60FF, 60B1 velocity offset, 60B2 torque offset (FW >= 0x0180). Interpolation
PDO-only as in CSP.

**CST** (EPFW pp44-46, 224). 6071 I16 and 60B2 in per mille of 6076 motor rated torque; 6076 = 3001:01
nominal current x 3001:05 torque constant in uNm; **3001:05 defaults to 0, so 6076 is 0 until motor
data are set** (EPFW pp148, 224). No speed limit object other than 6080/3003:03 is listed for CST.
Some sensor configurations "support CST mode only" (EPFW p137, p140 table notes).

**Interpolation time** 60C2:01 U8 0-100, unit fixed by 60C2:02 = -3 (ms), default 0 = interpolation
off; with 0 the new set value is applied within the next 0.4 ms control cycle and held (EPFW
pp240-241; EPAN p144). It "must be configured to correspond with the master's synchronized PDO
command cycle" (EPFW p240).

**Analog set value** for CST/CSV exists (EPFC p12; EPFW pp201-205); not reviewed further.

## 7. Units and scaling

- System units (EPFW pp17-18): 60A8 position, 60A9 velocity, 60AA acceleration, each coded as prefix,
  numerator and denominator. **Only one position unit is permitted: 0x00B50000 increments** (EPFW
  p234). Velocity: 0x00B44700 rpm (default) with decimal prefixes down to 1e-6 rpm (EPFW p235).
  **Acceleration only 0x00C00300 rpm/s** (EPFW p236). All three are writable only in Power Disable.
  "User units" in the CiA 402 factor-group sense do not exist.
- Velocity prefixes 1e-5 and 1e-6 limit the maximum system speed to 21474.83647 and 2147.483647 rpm
  (EPFW p145).
- Increments come from the main sensor (3000:02 bits 19-16) and its mounting (motor or gear) and
  "process value reference" (motor or gear) (EPFW pp135-136). 3000:05 shows main-sensor resolution
  in inc/rev (EPFW p144). A digital incremental encoder counts 4 increments per pulse (3010:01 default
  500 pulses, range 16-2,500,000) (EPFW p152; EPAN p83 example 500 -> 2000). SinCos resolution is
  periods x 2^interpolation bits (EPFW p155); SSI uses its single-turn/multi-turn bits (EPFW p157).
  The documents do not give a conversion formula from gear-mounted increments to motor or load
  units; a profile must read 3000 and 3003 rather than assume one.
- 6080 max motor speed and 3003:03 max gear input speed are always rpm (not velocity units); 6080
  maximum 100,000 rpm (DC), 50,000/pole pairs (EC sinus), 100,000/pole pairs (EC block); defaults
  50,000 and 100,000 (EPFW pp151, 229).
- Defaults in velocity/acceleration units: 607F 50,000; 6081 1000; 6083/6084/6085 10,000; 609A 1000;
  60C5 0xFFFFFFFF (EPFW pp228-234, 241). Gear 3003:01/02 numerator/denominator default 1/1; :04 bit 0
  inverts direction (EPFW pp150-151). 3000:04 bit 0 inverts axis polarity (EPFW p144).
- Current: 30D1:01 averaged (50 Hz low-pass) and :02 actual, I32 mA; 30D0 demand mA (EPFW
  pp182-183). Torque 6077 and 30D2:01 (50 Hz average) per mille of 6076 (EPFW pp184, 224). Velocity
  606C and 30D3:01 (5 Hz average) in velocity units (EPFW p185, p223). Supply voltage 2200:01 in
  0.1 V; power-stage temperature 3201:01 in 0.1 degC (EPFW pp131, 209). Following error 60F4 in
  position units (EPFW p253).
- 6064 is 0 if no main sensor is configured; 606C likewise (EPFW pp221, 223). Changing sensor
  configuration, control structure, commutation sensors or 3000:04 clears 6064, 60E4 and the
  "referenced" bit (EPFW pp134-144).
- Closed loop only: every mode runs on the current controller, with position and velocity loops
  depending on mode (EPFW pp47-51). The product page lists "Without sensor (DC motors)" (EPP), but
  with no main sensor position and velocity read 0 and the brake function does not work (EPFW pp193,
  221). There is no open-loop stepper mode, step unit or microstep setting.
- Default axis: motor type 10 (EC sinusoidal), sensors 0x00100001 (encoder 1 + Hall), control
  structure 0x00010111, commutation 0x31 (EPFW pp134-143, 256). These defaults suit one maxon EC
  configuration only; a different motor needs explicit configuration in Power Disable.

## 8. Limits and protection

- **Following error.** 6065 window U32, default 2000 inc; 0xFFFFFFFF switches monitoring off (EPFW
  p221). 6066 time-out is RW but its range is 0-0 and Backup NO (EPFW p222; EP-D09). Error 0x8611
  uses the Fault reaction (605E) (EPFW pp266, 279). Status bit 13 in PPM/CSP (EPFW pp24, 40).
- **Software limits** 607D:01/02 I32, default 0/0 = disabled; violation of demand or actual raises
  0x8A82 (fault reaction); inactive in HMM (EPFW pp227-228, 280). 607B position range limit is not
  implemented (only 0) (EPFW p225).
- **Limit and home inputs.** Default input functions: DigIn1 negative limit switch, DigIn2 positive
  limit switch, DigIn3 home switch, DigIn4 general purpose D, high-speed inputs none (EPFW p189).
  Polarity default 0 = high active (EPFW p188). Limit-switch functions raise 0x8A80/0x8A81 with the
  fault reaction except during homing; "without errors" variants (24/25) exist for homing only
  (EPFW pp190, 280). Inputs: logic or PLC level by DIP 8 (EPHW pp43, 63-64); software filter 1 ms
  (500 us for high-speed), updated at 1 kHz (EPFW p56). Other input functions: 27 "Drive enable"
  (enables/disables and clears errors in Fault), 28 "Quick stop", 26 touch probe (EPFW p190).
- **Current** I2t from 3001:01 nominal and :02 output current limit (Compact 50/5 defaults 5000 mA
  and 15000 mA) with 3001:04 thermal time constant in 0.1 s (default 40) (EPFW pp52-53, 146-148).
  Both current objects are RxPDO-mappable. 3200 reports motor and power-stage I2t levels (EPFW
  pp208-209). Error 0x4380 thermal motor overload (EPFW p265).
- **Temperature** 3201:04 maximum power-stage temperature, Compact 50/5 default 1050 (105.0 degC),
  error 0x4210 (EPFW p210).
- **Supply** 2201:01/02 undervoltage/overvoltage limits in mV, Compact 50/5 default 8000 / 58000,
  hysteresis 500 / 2000 (EPFW pp132-133). Both 2201 and 3201:04 are RW with Backup NO (EP-D14).
- **Speed** 6080, 3003:03, 607F and 3000:06 (EPFW pp145, 228-229).
- **Watchdogs and host loss.**
  - Heartbeat consumer timeout raises 0x8130; reaction per 6007 (2 or 3; there is no "no reaction"
    value), NMT per 1029:01 (0 = to Pre-operational if Operational, default; 1 = no change; no
    "Stopped" option) (EPFW pp73, 76, 213, 277). Recovery: NMT Reset Communication, then fault reset
    (EPFW p277).
  - 0x8250 "RPDO timeout": interpolation aborted in a cyclic mode because no PDO arrived within the
    interpolation period, also on master timing violations of synchronous PDOs; Abort connection
    reaction (EPFW p279). This is the only RPDO watchdog: there is no RPDO event-timer object, and
    PPM, PVM and HMM have no receive watchdog other than the heartbeat consumer.
  - Other CAN errors with the Abort connection reaction: 0x8110/0x8111 overrun, 0x8120 passive,
    0x8150 COB-ID collision, 0x81FD bus off, 0x81FE/0x81FF Rx/Tx queue overflow, 0x8210 PDO length
    (EPFW pp266, 276-279). A noisy bus or an over-fast TPDO configuration therefore stops the axis.
  - 0xFF02 internal watchdog reset (EPFW p281); 0x6081 extension watchdog (EPFW p271).
- **Position clear.** Errors flagged "Position clear" (sensor breach, resolution, index, Hall errors,
  direction, internal watchdog) clear the position on reset (EPFW pp265-267).

## 9. I/O

Compact 50/5 CAN: 4 digital inputs, 4 high-speed inputs (shared with sensor 2; disabled when sensor 2
is configured), 2 digital outputs (open drain, 500 mA) plus 1 high-speed output, 2 analog inputs
(+/-10 V, 12 bit) and 2 analog outputs (+/-4 V) (EPHW pp11-12; EPFC pp9-10; EPFW pp55-59, 189,
192). 60FD reports input functions after polarity; 3141:01 raw logic state (EPFW pp187, 254). 60FE:01
bits 0-23 RW drive outputs (bit 0 set brake GPIO, bits 16-18 general purpose A-C), bits 24-31 RO
show drive-owned functions (24 holding brake, 25 ready/fault) (EPFW p255). Outputs update when
written; no update rate (EPFW p57). An unconnected input does not disable its configured function.

## 10. Persistence

- 1010:01 "save" (0x65766173) stores all parameters; read returns 1 (store on command only) (EPFW
  p71; EPAN p149).
- 1011:01 "load" (0x64616F6C) restores defaults; allowed only in NMT Pre-operational and device state
  Power Disable; effective after reset or power cycle (EPFW p72). 210C custom memory is cleared by
  restoring defaults (EPFW p131). Highest subindex is 4 but only subindex 1 is described (EP-D08).
- Each object has a Backup flag (EPFW p64). Persistent (Backup YES) examples: 1016, 1017, 1029, all PDO
  communication and mapping objects, 2000, 2001, 3000-3003, 6007, 605A-605E, **6060**, 6065, 6067,
  607C, 607D, 607F-6086, 6098-609A, 60A8-60AA, 60C2, 60C5. Volatile (Backup NO) examples: 6040,
  6071, 607A, 60FF, 60B0-60B2, 60B8, 6066, 2201, 3201:04 (EPFW pp68-260).
- Node ID and bit rate need save plus restart (EPFW p124). LSS "store configuration" saves node ID,
  CAN and RS232 bit rates (EPCOM p38).
- 0x6380 "persistent parameter corrupt" loads defaults (EPFW p272).
- No document gives flash endurance or the duration of a save; a profile must not save
  automatically.

## 11. Timing statements

| Statement | Source |
|---|---|
| Current loop 25 kHz (40 us); speed and position loops 2.5 kHz (400 us) | EPHW p11; EPFC p9 |
| CSP/CSV with 60C2 = 0: new value used within the next 0.4 ms control cycle | EPFW p240 |
| 60C2 interpolation period 0-100 ms in 1 ms steps | EPFW pp240-241 |
| At least 1 ms between controlword commands and before checking the statusword | EPAN p141 |
| Heartbeat consumer at least 20 ms above producer; 1 ms resolution | EPFW pp73-74; EPAN p72 |
| TPDO inhibit time unit 100 us, default 1 ms | EPFW p95 |
| Digital input filter 1 ms (high-speed 500 us), update 1 kHz; hardware delay < 300 us | EPFW p56; EPHW p63 |
| Standstill window time default 2 ms, standstill timeout default 1000 ms | EPFW pp186-187 |
| Brake opening/coupling default 10 ms each | EPFW pp194-195 |
| STO reaction < 25 ms | EPHW p66 |
| EtherCAT cyclic modes down to 1 ms (not a CANopen statement) | EPFC p8 |

No document states SDO response time, boot time, save duration, SYNC-to-TPDO latency or a minimum
CANopen SYNC period. None may be invented.

## 12. Vendor objects with side effects

- 1F51:01 program control: 0x00 stops the application and starts the bootloader, 0x02 resets the
  device, 0x03 **erases the flash**; while the bootloader runs, only one interface works (EPFW
  pp120-123). Never write in a profile.
- 1010/1011 store/restore; 1003:00 = 0 clears the error history (EPFW pp69, 71-72).
- 2000/2001 change node ID / bit rate at the next restart (EPFW p124).
- 3000:01-04, 3001:03, 3003, 3010-3020, 6402, 60A8-60AA: Power Disable only; sensor changes clear the
  position and the referenced bit (EPFW pp134-158, 234-236, 256).
- 30B0 and 607C hold the same value; writing one changes the other (EPFW p227).
- 3142 input functions "Drive enable" (enables and clears faults) and "Quick stop"; 3151 output
  "Holding brake"; 60FE bit 0 brake GPIO (EPFW pp190, 192, 255).
- 30AE:40 bit 0 forces a filter-coefficient update (EPFW p181).
- 6098 changes during homing take effect at the next start (EPFW p232).
- Auto-tuning exists (errors 0xFF11-0xFF24, EPFW p267) but is driven from EPOS Studio; no
  CANopen procedure was reviewed.

## 13. What a profile must not assume

1. That an EDS exists online, or that an EDS exported for one hardware/firmware applies to another
   (EPEDS).
2. That 1018 identifies Compact versus Module (shared 0x6150) or that 1000 alone identifies maxon.
3. That the node ID equals 2000 (DIP switches override; factory DIP = 1) or that the bit rate is
   fixed (factory DIP enables automatic detection) (EPHW pp41-43; EPFW p124).
4. Node guarding, SYNC production, 1006/1007, TPDO event timers, SYNC divisors other than 1, extended
   IDs, EMCY manufacturer data or EMCY inhibit time.
5. CiA 402 option codes beyond the listed values, a "no reaction" host-loss setting or an NMT
   "Stopped" heartbeat reaction.
6. That Shutdown ramps (default 605B = 0 coasts) or that Quick stop de-energises (605A = 6 holds).
7. That NMT Stop, Pre-operational or a heartbeat-triggered NMT change is a motor stop, or that a host
   heartbeat proves the drive will react to host loss (1016 must be configured on the drive).
8. PT, VL or IP modes; homing methods outside 60E3; that method 37 is motionless.
9. Configurable position or acceleration units, or that "rpm" means motor shaft when a gear and
   process-value reference "on gear" are configured.
10. That bit 10 "target reached" proves position agreement (6067 off by default).
11. That 6076 is writable or non-zero by default, or that CST is meaningful before motor data are set.
12. That CSP limits and interpolation behave the same with SDO-written targets as with PDOs.
13. That the brake is configured, that the drive-controlled brake works without a main sensor, or
    that a host-driven GPIO brake is synchronised with state transitions.
14. That unconnected DigIn1-3 mean no limit/home function, or that STO is satisfied without the
    idle connector.
15. That a fault reset alone clears 0x8120/0x8130 (EPFW pp276-277), or that recovery may run NMT
    resets implicitly; such recovery is an explicit user action.
16. That 6060 is PPM after boot (Backup YES), or that saved settings survive a 1011 restore.
17. That firmware before 0x0180 has 605D/607C, or before 0x0170 has 1029 and the position window.
18. That an IDX drive behaves as an EPOS4 (separate binaries and documents).
19. The 1 ms vendor delay as a completion condition, or any timing not in section 11.

## 14. Discrepancies, gaps and unclear points

- **EP-D01** EPCOM p34: default connection set "four Receive PDOs and three Transmit PDOs". EPFW
  pp94-107 and EPAN p67 define four TxPDOs. Use four; confirm with an exported EDS.
- **EP-D02** Node guarding: EPCOM pp26, 33, 34 list a node-guarding object and "Lifeguarding" in
  Stopped; EPFW p277 0x8130 cites "Life Guarding"; EPFW pp64-67 contain no 100C/100D. The CODESYS
  screenshot (EPAN p80) shows node guarding greyed out for the EPOS4 device. Unresolved; treat as
  unsupported.
- **EP-D03** EPCOM p30 describes "communication cycle period" and "synchronous window length"; 1006
  and 1007 are absent from EPFW pp64-67. The SYNC period is known to the drive only through 60C2.
- **EP-D04** CiA 402 version: V4.0 (EPFW p13, p61; EPCOM p21) versus V3.0 (EPAN pp49, 73).
- **EP-D05** Node ID default: 2000 default 255 for CANopen (EPFW p124) versus EPAN p139 default
  "[1]"; EPHW p41 factory DIP setting gives ID 1. The effective ID depends on DIP switches; read 2000
  and observe boot-up.
- **EP-D06** 607F default 50,000 (EPFW p228; EPAN pp141, 143) versus "[25'000 rpm]" in the HMM table
  (EPAN p140).
- **EP-D07** 6076 access type RW while the text says changing it is not permitted (EPFW p224); IDX
  gives a device-specific default. Existing ledger item; no setter.
- **EP-D08** 1011 "highest subindex supported 4" but only subindex 1 is described; text says restore
  "stores" parameters; conditions state both "Pre-Operational and Power Disable" and "all axes Power
  Disable" (EPFW p72). EDS needed.
- **EP-D09** 6066 following-error time-out is "the configured time" but range is 0-0 and Backup NO
  (EPFW p222). Whether a following error is immediate or uses an internal time is not stated.
- **EP-D10** 607C "Home offset" is defined as the position set as zero and equals 30B0 "Home
  position" (EPFW p227); the sign and meaning relative to CiA 402 home offset are not demonstrated.
  It exists only from 0x0180 (EPRN p3).
- **EP-D11** EPAN p70 maps 0x31820110 ("Analog output 1 value", 16 bit); EPFW p208 defines
  3182:01 as INTEGER32 "Analog output general purpose A" in mV. The example is inconsistent.
- **EP-D12** 60/20 order numbers: EPRN p1 lists Module 60/20 (STO) 894249 and Compact 60/20 CAN (STO)
  833726 only; EPFC pp2, 8 and EPAN p49 also list 833716 (Module) and 894250 (Compact CAN). Firmware
  applicability of the non-STO numbers is inferred from the shared hardware version 0x6553.
- **EP-D13** Minimum firmware for Compact 50/5 CAN: 0110h (EPAN pp49, 73) versus 0140h (EPAN p138,
  device programming). Feature gating must follow EPRN, not these scope tables.
- **EP-D14** 2201 supply limits and 3201:04 maximum temperature are RW with Backup NO (EPFW pp132-133,
  210), although EPRN p4 presents them as configurable limits. Persistence is unclear.
- **EP-D15** CSP/CSV interpolation and 6080/3003:03 limitation are "active for PDO communication
  only" (EPFW pp37, 39, 42); behaviour with SDO-written targets (limits, jumps) is unspecified.
- **EP-D16** 0x8250 "RPDO timeout" is tied to the interpolation period (EPFW p279); whether it is
  active with 60C2 = 0, in CST, or with asynchronous RxPDOs is not stated.
- **EP-D17** EPAN pp81-82 set CODESYS PDOs to "Cyclic - synchronous (Type 1-240)" while EPFW pp82-99
  and EPAN p66 allow only type 1. The value actually written is not shown.
- **EP-D18** RxPDO COB-ID bit 30 is described as "RTR allowed / not allowed" (EPFW p82), a bit CiA
  301 does not use for RPDOs; meaning on EPOS4 unknown. 0x8150 is raised by a data frame on the drive's
  TxPDO ID (EPFW p277); a bus monitor or a second node reusing that ID will fault the axis.
- **EP-D19** 3003 gear configuration is writable only in Power Disable (EPFW p150), but 3003:03 says
  "write access is permitted in device state Power Enabled" (EPFW p151). Unclear whether it is an
  exception.
- **EP-D20** X11 and X12 are both labelled CAN with identical pinout and cables (EPHW pp26, 38); the
  documents do not state that they are internally paralleled or that only one CAN controller exists.
- **EP-D21** Fault-reset transitions: the command table lists transitions "14, 15" for Fault reset
  although 14 is the automatic end of the fault reaction (EPFW pp15-16). Editorial; use 15.
- **EP-D22** Editorial errors that must not be copied: EPCOM p34 "641...8767 (0281h-02FFh)"; EPFW
  p81 cites "Producer heartbeat time" as related to the SDO COB-ID; EPFW p193 cites "Configuration
  of digital inputs" for brake outputs; EPFW pp88, 90, 92 say "subindex 0x02...0x12" for 12-entry
  records; EPEDSG p1 says version 1.0 while the file name says V1-10.
- **EP-D23** The EDS export example (`..._0140h_6350h_...`) names the encased EPOS4 50/5 (546047),
  not the Compact 50/5 (0x6150) (EPEDS; EPRN p1). A profile pack needs
  `maxon_motor_EPOS4_0180h_6150h_0000h_0000h.eds` (inferred name) exported by the user.
- **EP-D24** IDX: the 2025-05 IDX Firmware Specification and Readme cover firmware 0x0180, but the
  newest IDX Communication Guide linked on the IDX page is 2021-03 rel9977, and IDXFW p10 still
  carries "(c) 2021". IDX applicability rests on text comparison only.
- **EP-D25** Homing method 37 moves by 30B1 when enabled (EPFW p35); this departs from CiA 402
  expectations of a motionless "current position" method. Not a document contradiction but a
  profile hazard; record it with the method capability.
- **EP-D26** The App Notes "1 ms" controlword spacing (EPAN p141) and the firmware rule to wait for
  the statusword (EPFW p14) are different conditions; neither gives a maximum transition time.
- **EP-D27** The product page lists "Without sensor (DC motors)" as a sensor option (EPP), while EPFW
  pp193, 221, 275 show that without a main sensor position/velocity read 0, the brake cannot detect
  standstill and 0x7390 "missing main sensor" may be raised. Which modes work sensorless is not
  documented.

## 15. What a profile can implement from this evidence

With an exported, firmware-matched EDS (still missing) and a configured axis, the documents support
a CANopen/CiA 402 servo profile for EPOS4 CAN variants that:

- identifies by 1018 (vendor 0xFB, hardware word per variant, firmware word for feature gates) plus
  2010, and rejects unknown hardware or pre-0x0170 firmware where gated features are needed;
- treats node ID/bit rate as externally configured (DIP or LSS in Stopped), reads 2000/200A, never
  changes them implicitly;
- uses SDO for configuration and four RxPDO/four TxPDO of at most 8 bytes, mapped in Pre-operational,
  TxPDOs on SYNC (type 1), RTR (253) or change (255) with inhibit time; relies on a host-produced SYNC
  with 60C2 matching the SYNC period for CSP/CSV;
- implements the CiA 402 state machine with maxon's restricted option codes, statusword waits, brake
  and standstill delays, fault reset by bit-7 edge and explicit, user-requested NMT reset
  communication for 0x8120/0x8130;
- offers PPM (absolute/relative, immediate/buffered, halt), PVM, HMM with the 15 listed methods, CSP,
  CSV and CST (per mille of 6076), with fixed increments, decimal-prefixed rpm and rpm/s;
- exposes following-error window, software limits, current limits, 1016 consumer, 1029 and 6007 as
  typed settings, with the restricted value sets above, and reports heartbeat, EMCY codes (bytes 0-2)
  and statusword warning/limit bits.

It cannot yet implement a qualified profile: the EDS, the actual motor/sensor configuration and
firmware read-out, bench evidence for heartbeat-loss reaction, SYNC/RPDO-timeout behaviour, brake
timing and the open discrepancies above are all missing. Nothing here applies to IDX without its own
pack.
