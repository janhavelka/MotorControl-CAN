# maxon EPOS4 CANopen evidence review (family code EP)

Reviewed 2026-11-19 from the local originals listed in [SOURCES.json](SOURCES.json).
The `vendor/` directory is local-only. The [pack README](README.md) explains how
to obtain those documents. A checkout alone cannot reproduce the page checks.
This is a document review only. No drive, firmware, EPOS Studio or vendor tool was run, and nothing
here is a hardware observation. Citations are `<source id> p<one-based PDF page>`. For EPFW and the
other maxon manuals the PDF page number equals the printed page number after the chapter prefix
(for example printed "6-221" is PDF page 221). Tables cited below were checked against rendered
pages where the extracted text was ambiguous (EPRN p1, EPFC pp8-12 and p15, EPFW pp14, 64, 125, 194,
EPHW pp41 and 43, EPAN p80, EPCOM p38). Audit round 1 (2026-12-05) checked every correction and every
new entry on rendered pages; section 16 lists the corrections with their pages.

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

Feature gates by firmware (EPRN pp3-9; EPFW pp287-294). A profile reads 1018:03 and gates each
function on its own row. Firmware outside this history (a later release, or 0x0181 on a row other than
the Micro 24/1.5) is outside the reviewed evidence; this table gives no reason to refuse it (promptset
audit round 1, lead decision D1). "Inferred" marks an object mapped from a release-note phrase that
does not name the object.

| Function | First firmware | Source |
|---|---|---|
| 605D Halt option code, 607C Home offset, CSV torque offset | 0x0180 | EPRN p3 |
| Halt behaviour in homing, target handling in disabled state corrected | 0x0180 (bug fix; behaviour differs before) | EPRN p3 |
| 1029 configurable NMT reaction to heartbeat error | 0x0170 | EPRN p4 |
| Position window (6067/6068) for PPM and HMM | 0x0170 | EPRN p4 |
| Node-ID 255 "undefined" default | 0x0170 | EPRN p4 |
| Undervoltage, overvoltage and thermal overload error limit objects (inferred: 2201, 3201:04) | 0x0170 | EPRN p4 |
| Actual PWM duty cycle object (inferred: 3203:01) | 0x0170 | EPRN p4 |
| 30A2:05 velocity controller filter cut-off frequency | 0x0170 | EPRN p4 |
| 30A1:09 position controller I gain unit; 30A1:02 had another unit before (EP-D34) | 0x0170 | EPRN p4; EPFW pp168, 170 |
| 3-channel encoder without index supervision (inferred: index type 3 of 3010:02/3020:02) | 0x0170 | EPRN p4; EPFW p153 |
| SSI encoder homing methods with (virtual) index | 0x0170 | EPRN p4 |
| Fix: "CAN Rx queue overflow error" at overlapping PDO and SYNC frames | 0x0170 | EPRN p4 |
| LSS (CiA 305) for node ID and bit rate | 0x0160 | EPRN p5; EPAN p49 |
| Analog set value for CST and CSV; touch probe input; extended SSI interface; STO state display | 0x0160 | EPRN p5 |
| Dual loop control; NMT commands through the USB/RS232-to-CAN gateway; velocity units 1e-4, 1e-5 and 1e-6 rpm | 0x0150 | EPRN p6 |
| CSV; gear support; current-threshold homing methods; velocity units drpm, crpm, mrpm; software position limits also active when unreferenced | 0x0140 | EPRN p7 |
| CSP; custom persistent memory (inferred: 210C) | 0x0130 | EPRN p8 |
| Input functions "Drive enable" and "Quick stop"; watchdog handling | 0x0120 | EPRN p8 |
| USB/RS232-to-CAN gateway (SDO only); SSI encoders; autonomous holding brake; software position limits; standstill window | 0x0110 | EPRN p9 |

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

**Frames.** Only the 11-bit standard frame format is supported (EPCOM p24). PDO COB-IDs have bits
29-11 fixed 0 (CAN base frame); bits 10-0 take 0x181-0x57F, or 0x000 only while bit 31 = 1 (PDO not
valid) (EPFW p82 Tables 6-71/6-72, p94 Tables 6-78/6-79). No FD.

**Physical, bit rate, node ID (Module and Compact 50/5; the pack has no hardware reference for other
rows, so none of these hardware facts applies to them).**
- Two identical 4-pin CLIK-Mate connectors X11 "CAN 1" and X12 "CAN 2": pin 1 CAN high, 2 CAN low,
  3 GND, 4 shield (EPHW p38; EPAN p53; EPFC p11). maxon sells CAN-COM and CAN-CAN cables for both
  (EPHW p26), which suggests a daisy chain of one interface; internal paralleling is not stated
  (EP-D20).
- DIP switch SW1 is on the CB 50/5 CAN connector board, so only the Compact 50/5 CAN has it (EPHW
  pp41-43): switches 1-5 binary node ID 1-31; all OFF means the ID comes from 2000. Switch 6 automatic
  bit-rate detection; switch 7 120 ohm termination; switch 8 digital-input level. **Factory setting:
  switch 1 ON (ID 1), switch 6 ON (automatic bit rate), 7 OFF, 8 OFF** (rendered EPHW pp41, 43).
- A Module 50/5 (534130) on a custom motherboard has no SW1. Its node ID comes from motherboard pins
  B29-B33 (EPHW pp23, 73); the ID in 2000 applies when the pins read 0 (p74). Automatic bit-rate
  detection is selected by pin B34 tied to GND (pp24, 74). EPHW p72 gives only the general notes:
  terminate both bus ends with 120 ohm, and the factory bit rate is 1 Mbit/s with automatic detection
  set "for connector boards and Compact CAN versions". Without SW1 the Module termination comes from
  the motherboard or the bus (inference).
- 2000 Node-ID U8 RW, range 1-127 and 255, default 255 when the active fieldbus is CANopen; DIP
  switches override it; read at boot; changes need store then restart (EPFW p124). The 255 default
  exists from firmware 0x0170 ("used as default value if no valid preset", EPRN p4). EPAN p139 lists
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

**Other masters: USB/RS232 and the gateway.** A USB or RS232 master (for example EPOS Studio) can reach
other CAN nodes through an EPOS4: a command for Node-ID 0 (gateway) or the DIP-switch node ID executes
locally, any other Node-ID is forwarded to the CAN bus as a CiA 301 SDO (EPCOM p45, Figure 5-40 and
step table). The USB-to-CAN and RS232-to-CAN gateways reach other EPOS4, EPOS2 and CiA 301 devices
(EPFW p62). The gateway carried SDO only in 0x0110 (EPRN p9); NMT commands through it were added in
0x0150 (EPRN p6). Such a session is a second SDO client and NMT source on the bus that the CAN owner
did not send, and USB/RS232 writes to the gateway drive itself do not appear on CAN at all.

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
expedited transfer. EPAN p59 says only the data recorder buffer must be read with segmented SDO, but
the dictionary has further objects longer than 4 bytes: 1008 VISIBLE_STRING "EPOS4" (5 bytes, EPFW
p70), 2100:01 UNSIGNED64 (p128) and 3012:0D UNSIGNED64 RO (p163). A reader needs segmented upload for
those too (EP-D33). 1F50 program data is a DOMAIN used for firmware download (EPFW p120). Abort codes
are CiA 301 plus maxon codes above 0x0F000000, including 0x0F00FFC0 "wrong NMT state" and 0x0F00FFBE
"password error" (EPFW p285; EPCOM p47). 0x06090030 "value range of parameter exceeded" is the CiA 301
range abort (EPFW p285). Of the CANopen object pages only 607B names it, for any value other than 0
(EPFW p225); 10F3 names it too but is EtherCAT-only (p78). It is not documented for objects without a
stated range, such as 607A and 60FF (value range "-", pp225, 256).

**PDO resources and mapping rules.**
- Four RxPDOs (1400-1403/1600-1603) and four TxPDOs (1800-1803/1A00-1A03) (EPFW pp82-107). EPCOM
  p34 says "four Receive PDOs and three Transmit PDOs" although its own Table 3-13 lists four
  (EP-D01).
- RxPDO communication record has only subindices 1-2 (COB-ID, transmission type); transmission type
  1 (synchronous) or 255 (asynchronous) (EPFW pp82-85). Type 1 data are applied after the next SYNC;
  type 255 immediately (EPAN p69).
- TxPDO record has only subindices 1-3: COB-ID, transmission type 1 / 253 (RTR only) / 255 (on
  change of a mapped value), inhibit time in 100 us units, default 10 = 1 ms (EPFW pp94-100).
  **There is no event timer (subindex 5)**, so there is no periodic asynchronous TPDO. Only SYNC rate
  1 is supported, not types 2-240 (EPAN p66); types 0 and 254 are outside the value range (EPFW
  p95). The CODESYS example labels its choice "Type 1-240" (EPAN pp81-82; EP-D17).
- With type 253 "the PDO is only transmitted on remote transmission request (RTR)" (EPFW p95). COB-ID
  bit 30 is "RTR allowed on this PDO" when 0 and "no RTR allowed on this PDO" when 1 (Table 6-79), and
  every default TxPDO COB-ID has bit 30 = 1 (1800:01 0x40000180+ID, 1801:01-1803:01
  0xC0000280/380/480+ID; EPFW pp94, 96, 97, 99). Type 253 with a default COB-ID therefore never
  answers, and the host also needs an owner that sends the RTR frame. Whether the drive accepts bit 30
  = 0 is not shown. The promptset decodes 253 in read-back records only and refuses to configure it
  (audit round 1, lead decision D9).
- Mapping: up to 12 entries per PDO, at most 8 bytes on CANopen; write only in NMT Pre-operational;
  procedure: write 0 to subindex 0, write entries, write count (EPFW p86, p100). EPAN p70 says the
  change is active immediately (no reset). EPAN p67 puts the whole PDO configuration under that
  condition ("For PDO Configuration, the device must be in state Pre-Operational!"), including the
  COB-ID and transmission-type steps (EPAN pp67-69); the EPFW communication records (pp82, 94) state no
  NMT-state condition, so the reaction to such a write in Operational is undocumented.
- Defaults (EPFW pp82-107): RxPDO1 0x200+ID {6040}; RxPDO2 0x300+ID {6040, 6060}; RxPDO3 0x400+ID
  {6040, 607A}; RxPDO4 0x500+ID {6040, 60FF}; all RxPDOs valid and asynchronous. TxPDO1
  0x40000180+ID {6041}, **valid**, asynchronous on change; TxPDO2-4 0xC0000280/380/480+ID {6041+6061},
  {6041+6064}, {6041+606C}, **invalid**. After Start Remote Node the default device therefore
  accepts controlword writes on four RxPDO IDs and sends the statusword on change.
- PDO configuration is persistent only after 1010 save (EPAN p70; Backup YES on every PDO object).
- The PDO mapping column uses the codes TXPDO and RXPDO (EPFW p64), but some rows print "YES", which
  names no direction: 3012:06 (p159), 3012:0C (p163), 3202:01 (p211), 3202:02 (p212) and 3203:01
  (p213). Such a row stays raw until an exported EDS shows the direction (EP-G02).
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

**LSS.** CiA 305 via 0x7E5/0x7E4. EPCOM p35 says LSS is "only accessible in NMT slave state
Stopped" and points to Stop Remote Node, while EPCOM p32 says LSS communication is active while
initialization is active and a node without a valid node ID stays in initialization; EPCOM p33 lists
LSS among the Stopped services (EP-D32). A configured node reaches Stopped only through Stop Remote
Node, which also removes its SDO and PDO path (EPCOM p31); Stop Remote Node to node 0 is a broadcast
that stops every node on the bus (EPCOM p33). An unconfigured node (255) does not leave
initialization, so on the p32 reading it is reached without any NMT command (inference). Supported:
switch state global/selective, configure node ID (1-127), configure/activate bit
timing (table selector 0, CiA bit-rate indices), store configuration (stores node ID, CAN bit rate and
RS232 bit rate), inquire identity (vendor, product, revision, serial, node ID), identify remote slave,
identify non-configured slave (EPCOM pp35-40). Fastscan (0x51) is not listed. Unconfigured node ID is
0xFF (EPCOM p35). LSS needs firmware 0x0160 or later (EPRN p5; EPAN p49).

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
an example in any document. It is an illustration only: an identity check compares the documented
fields (vendor 1018:01, hardware word and application number in 1018:02, software version and
application version in 1018:03, 1000, 2010), not composed literals. Module 50/5, Compact 50/5 CAN and
Compact 50/5 EtherCAT share 0x6150, so 1018 cannot tell a Module on a custom motherboard from a
Compact CAN; 2010 tells CANopen from EtherCAT. Several objects exist only on some fieldbuses
(CANopen-only 1003, 1005, 1014, 1016, 1017, 1029, 1200, 1400-1403, 1800-1803, 2001, 200A;
EtherCAT-only 10F3 Diagnosis History, 1C00-1C33, 2101 and F000-F050; the mapping records
1600-1603/1A00-1A03 exist on both) (EPFW pp64-67, rendered).

Standard firmware has application number (low word of 1018:02) and application version (low word of
1018:03) 0x0000: "The AppNumber and AppVersion is always "0x0000" in case of standard firmware
versions" (EPEDS; field layout EPFW p75). A non-zero application version is not standard firmware.
While the program is stopped and the bootloader is active, 1000 reads 0x0000012E, 1018:02 keeps the
hardware version with low word 0x0000, and 1018:03 reads 0x00000000; only a few objects are accessible
in that state (EPAN p48, Tables 4-32 and 4-33). Such a drive matches vendor and hardware word but does
not run the application object dictionary.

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
  Statusword is changed accordingly" (EPFW p14). EPAN p141 adds "at least 1 ms" before checking the
  statusword and between controlword commands, in footnotes [a] and [b] to rows E and F of the PPM
  command table only; no other sequence table in EPAN pp139-147 has such a footnote (the "[1 ms]" on
  pp144-145 is the 60C2 entry, EP-D28). Applying 1 ms to every device-control word is a profile choice.
  A fixed 1 ms is a vendor minimum, not a completion guarantee; a profile must wait for the
  statusword.
- With a configured brake, enabling waits for the brake opening time and disabling keeps torque until
  the coupling time has passed (EPFW p194 figure).
- Transitions out of Operation enabled (to Switch on disabled, Ready to switch on, Switched on) and
  Fault reaction active to Fault wait for standstill per 30E0 (EPFW pp185-187). 30E0:01 window in
  velocity units, default 30; 4,294,967,295 switches detection off and standstill "is deemed to be
  reached at the end of the trajectory" (p185). 30E0:02 time, default 2 ms. 30E0:03 timeout, default
  1000 ms, "the point of time standstill is supposed to be reached, even if the standstill conditions
  are not yet fulfilled", to prevent hangs; 65,535 disables the timeout (p187). When the timeout
  expires the transition proceeds on a possibly moving shaft, and a drive-controlled brake (output
  function 24) then presumably engages on it (inference); EPFW p193 warns that the brake or the motor
  may be damaged if the holding brake activates before full standstill. A completed transition is
  therefore not standstill evidence.
- Fault reset is a rising edge of bit 7 (0x0000 then 0x0080) (EPFW p16; EPAN p147). Transition 15
  resets "if no fault is present" (EPFW p16). Each error code has its own documented recovery (EPFW
  pp267-283), and several are not a plain fault reset:
  - reset device: 0x1080-0x1088 (p267), 0x1090 (p268, a firmware update if the reset fails), 0x5280
    and 0x5281 (p270), 0x5480-0x5483 (p271), 0x8181 (p277);
  - fault reset only once the value is back in range: 0x3210 overvoltage, 0x4210 and 0x4380 (p269),
    0x5113 (p270);
  - NMT Reset Communication, then fault reset: 0x8120 (p276), 0x8130 (p277);
  - clear the diagnosis or error history: 0x8A8A (p280, also check the card and connections), 0xFF01
    (p281, sets the warning bit);
  - physical check: 0x5282 card insertion (p270); 0x6080 and 0x6081 extension 1 connection, with a
    fault reset (p271); 0x8A8B check the STO signals, then fault reset (p281);
  - fault reset, then set or load the parameters again: 0x6380 (p272).

  No page says that a fault reset alone fails for 0x8120 or 0x8130; the documented recovery is the
  longer sequence.
- Controlword bit 15 in PPM is a vendor "endless movement" bit; bits 9-14 reserved (EPFW p215). In
  CSP/CSV/CST no mode bits are used (EPFW pp39, 42, 45), and Table 6-147 leaves their bit 8 cells
  empty (p215). The device-control commands are coded by bits 0-3 and 7 only (p16, Table 2-7; p215), and no page
  gives quick stop precedence over halt, so stop words keep bit 8 set when halt is set or unknown in
  every mode (EP-D30).
- Statusword: bit 7 warning, bit 9 remote (NMT Operational), bit 11 "internal limit active" (I2t,
  current, max velocity or max system speed depending on mode), bit 14 reserved 0, bit 15 "position
  referenced to home position", cleared on position counter overflow or position sensor error
  (EPFW pp216-217; EPFW p27 notes bit 11 is shared with I2t in PVM).
- 6060 default 1 (PPM) and **Backup YES**: a saved mode returns after reset (EPFW p220). maxon
  recommends checking 6061 after a change (EPFW p220).

Stop and reaction option codes (EPFW pp213, 217-219):

| Object | Allowed values | Default | Meaning of default |
|---|---|---|---|
| 605A Quick stop | **6 only** | 6 | quick-stop ramp 6085, then stay in Quick stop active, enabled, power applied to the motor (pp15, 217); what is held after the ramp is not documented |
| 605B Shutdown | 0, 1 | **0** | power stage off immediately (no ramp) |
| 605C Disable operation | 0, 1 | 1 | slow-down ramp, then disable |
| 605D Halt (FW >= 0x0180) | 1, 2 | 1 | slow-down ramp, stay enabled; 2 = quick-stop ramp |
| 605E Fault reaction | 0, 1, 2 | 2 | quick-stop ramp, then disable |
| 6007 Abort connection | **2, 3 only** | 3 | quick-stop ramp, then disable; 2 = Disable voltage |

Consequences: the CiA 402 quick-stop codes 1, 2, 3, 5, 7, 8 are absent. After a quick stop the drive
stays enabled with power applied to the motor (EPFW p15) until the host sends Disable voltage
(transition 12, "Disable drive function and power section") or Enable operation (transition 16, whose
action cell is empty) (EPFW pp15-16); Shutdown has no transition from Quick stop active (p16). No page
states whether transition 16 re-applies a held 607A or 60FF. EPFW p26 says a new target velocity is
not assumed before the controlword is written, and firmware 0x0180 corrected "target position and
target velocity handling in disabled state" (EPRN p3), so the answer may depend on firmware. The
default Shutdown command while moving switches the power stage off without a ramp. With 6007 = 2 the
host-loss reaction is a Disable voltage command (p213); from Operation enabled that is transition 9,
which stops "according to Shutdown option code" (p15), so with the default 605B = 0 the reaction is
presumably a coast (inference; no page states it). Errors marked "d"
(sensor, over/under-voltage, overcurrent, thermal, STO and other critical errors) always disable the
drive regardless of 605E/6007 (EPFW pp213, 219, 265-267).

**Brake.** Output functions (3151): 24 "holding brake" (drive-controlled) or 0 "Set brake (GPIO)"
driven by the host through 60FE bit 0 "in conformance to CiA 402"; defaults are general purpose A/B,
so **no brake output is configured by default** (EPFW pp192, 255). The automatic brake needs a
configured main sensor and standstill configuration; it is not meant to brake loads (EPFW p193).
3158:01 coupling and :02 opening time, 0-5000 ms, default 10 ms; :03 state RO; brake voltage objects
:04/:05 exist only on Disk and 60/20 (EPFW pp194-197). Output current limits come from the hardware
reference (EPFW p193; EPHW pp64-65: open drain, 500 mA sink). With function 0 the brake is the
host's: no page says the drive operates it on Disable voltage, a fault reaction or Abort connection,
so a release or stop does not engage it. 60FE bit 0 "Set brake (GPIO)" has no description in its
row; p255 says only that a set bit with polarity 0 drives the pin high. Whether bit 0 = 1 means
"brake engaged" (the CiA 402 name) or only "pin high", which with an open-drain output depends on the
wiring, is not documented (EPFW pp192, 255). With function 24 the drive closes the brake after the
standstill conditions or the standstill timeout (see 30E0 above and p193).

**STO.** Compact 50/5 CAN has two optically isolated STO inputs; the power stage enables only if both
are powered or the supplied STO idle connector is plugged; reaction < 25 ms; not certified (EPHW
pp36, 66; EPFC p12). 3202:01 (RO U8) reports 0x00 "No STO Input active", 0x01 and 0x02 for one input
and 0x03 "STO Input 1 and STO Input 2 active" (EPFW p211). No EPFW page defines "active" as
"powered"; EPAN p167 Table 9-89 and EPHW pp36, 66 suggest it, so reading 0x03 as "both inputs
powered" stays unconfirmed until a fixture records it. 3202 does not exist on Disk 60/8, Disk 60/12,
Micro 24/1.5 and Micro 24/5 (EPFW p211). Error 0x8A88 when STO drops while enabled (EPFW p280).

## 6. Supported modes and their objects

6502 = 0x000003A5: PPM 1, PVM 3, HMM 6, CSP 8, CSV 9, CST 10. Not supported: Velocity mode 2,
Profile torque 4, Interpolated position 7, CST with commutation angle (EPFW pp220, 257; EPFC p12).
Presence of CST does not imply PT.

**PPM** (EPFW pp21-24). Controlword bit 4 new setpoint, 5 change set immediately, 6 abs/rel, 8 halt,
15 endless movement (speed 6081, direction from the sign of 607A). Statusword bit 10 target reached,
12 setpoint acknowledge, 13 following error. Only linear (trapezoidal) profile 6086 = 0 (EPFW p231).
**6067 position window defaults to 0xFFFFFFFF (off)**, so bit 10 is set when the demand reaches the
target, independent of actual position (EPFW p222). Two claims about 607D stand side by side
(EP-D31): "In PPM, the new target position is limited to the min/max position limit" (EPFW p227) and
"A new target position will be checked against these limits" (p22), while 0x8A82 "Movement commanded
or actual position runs out of software position limit" uses the fault reaction (p280). With a
clamped target, bit 10 reports the demand reaching the limit, not the commanded target. Relative
basis: "Relative movement: P_end = Position demand value + Target position", absolute "P_end =
Target position" (EPFW p22, Figure 3-6), so a relative move is relative to the demand value 6062,
not the actual position 6064; with change set immediately = 0 the drive finishes the actual
positioning before starting the next (p23). Which demand value applies with change set immediately
= 1 is not shown. maxon's command examples: 0x001F absolute, 0x003F absolute immediate, 0x005F
relative, 0x007F relative immediate, then 0x000F to clear the new-setpoint bit (EPAN p141).

**PVM** (EPFW pp25-27). 60FF target velocity; a new value is not assumed until the controlword is
written (EPFW p26). Bit 8 halt; status bit 10 target reached, 12 speed = 0, 11 "internal limit
active": in PVM I2t, current (30D0 against 3001:02) or max velocity (606B against 607F), shared with
I2t, and the bit does not say which limit acted (EPFW pp27, 216).

**HMM** (EPFW pp28-36, 232-234, 244-249). Start bit 4, halt bit 8; status bits 10/12/13 encode in
progress / interrupted / attained / error (EPFW p30). Methods (6098 I8 default 7, Backup YES, a change
takes effect at the next start, p232; 60E3 is an ARRAY with highest subindex 15, each subindex
INTEGER8 CONST, :01 = 37, :02 = 34, p244): 37 actual position, 34, 33 index, 27, 23 home switch, 18,
17 limit switch, 11, 7 home switch and index, 2, 1 limit switch and index, -1 to -4 current threshold
(end stop) with or without index (current-threshold methods from firmware 0x0140, EPRN p7). Not
supported: 3-6, 8-10, 12-14, 19-22, 24-32, 35. Method 37 with operation enabled **moves by the home
offset move distance 30B1** before setting the home position (EPFW p35), unlike a CiA 402 "current
position" method. Homing objects: 6099:01 switch-search speed default 100, :02 zero-search speed
default 10, 609A default 1000, 30B0 home position, 30B1 home offset move distance, 30B2 current
threshold mA default 500, 607C home offset (FW >= 0x0180, same value as 30B0) (EPFW pp181-182, 227,
233-234). Software position limits are inactive during homing (EPFW p227). Touch probe and homing
cannot run together; homing clears touch-probe states (EPFW p238). The index may be a virtual SSI
index (EPFW p31 note [a], pp156, 232) for methods 34, 33, 11, 7, 2, 1, -1 and -2; "SSI encoder: Homing
methods with (virtual) index added" in firmware 0x0170 (EPRN p4).

**CSP** (EPFW pp37-40; firmware 0x0130 or later, EPRN p8). Inputs 607A, 60B0 position offset, 60B2
torque offset. Linear interpolation over 60C2 is **active for PDO communication only**; 6080/3003:03
speed limitation is likewise "active during PDO communication only" (EPFW pp37, 39; EP-D15). Status
bit 12 "drive follows command value",
bit 13 following error. 6084/6085 are used for stopping only (EPFW p39). 60C5 max acceleration is
ignored in cyclic modes (EPFW p241).

**CSV** (EPFW pp41-43; firmware 0x0140 or later, EPRN p7). 60FF, 60B1 velocity offset, 60B2 torque
offset (FW >= 0x0180). Interpolation and the 6080/3003:03 speed limitation are PDO-only as in CSP
(EPFW pp41, 42).

**CST** (EPFW pp44-46, 224). 6071 I16 and 60B2 in per mille of 6076 motor rated torque; 6076 = 3001:01
nominal current x 3001:05 torque constant in uNm; **3001:05 defaults to 0, so 6076 is 0 until motor
data are set** (EPFW pp148, 224). No speed limit object other than 6080/3003:03 is listed for CST,
and the CST pages carry no "PDO communication only" qualifier for interpolation or speed limitation
(EPFW pp44-46; p45 lists 6080 and 3003 without it). Statusword bit 11 in CSV and CST includes "Max.
speed": 606B against 3000:06 max system speed (EPFW p216).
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
  (EPFW p145, Table 6-112).
- 3000:06 max system speed (U32, RO, Backup NO, velocity units) is the drive's derived limit: with
  no gear the max motor speed; with a gear the max gear input speed (or the max motor speed) divided
  by the absolute gear reduction (EPFW p145, Table 6-111). 6080 and 3003:03 are rpm (pp229, 151);
  607F is in velocity units with range 1..3000:06 (p228). A velocity-unit request compares with 607F
  and 3000:06, never directly with 6080 or 3003:03.
- 60A9 applies to "all objects that support user-defined units" (EPFW p17) and is written in Power
  Disable (p235). No page says whether stored velocity-unit values (607F, 6081, 6083-6085, 60C5,
  30E0:01) are rescaled when 60A9 changes.
- Increments come from the main sensor (3000:02 bits 19-16) and its mounting (motor or gear) and
  "process value reference" (motor or gear) (EPFW pp135-136). 3000:05 shows main-sensor resolution
  in inc/rev (EPFW p144). A digital incremental encoder counts 4 increments per pulse (3010:01 default
  500 pulses, range 16-2,500,000) (EPFW p152; EPAN p83 example 500 -> 2000). SinCos resolution is
  periods x 2^interpolation bits (EPFW p155); SSI uses its single-turn/multi-turn bits (EPFW p157).
  The documents do not give a conversion formula from gear-mounted increments to motor or load
  units; a profile must read 3000 and 3003 rather than assume one. 3000:02 bit 12 says whether a gear
  is configured (0 none, 1 mounted, pp135-136). Tables on pp138-140 list "gear configured, process
  value reference on motor" rows; note (*4) "Gear configuration has no effect on system behavior"
  belongs only to the rows without a main sensor (p140). No page gives the velocity or position scale
  for a configured gear with the reference on the motor; Table 6-111 (p145) suggests gear-output
  velocity units (inference).
- 6080 max motor speed and 3003:03 max gear input speed are always rpm (not velocity units); 6080
  maximum 100,000 rpm (DC), 50,000/pole pairs (EC sinus), 100,000/pole pairs (EC block); defaults
  50,000 and 100,000 (EPFW pp151, 229).
- Defaults in velocity/acceleration units: 607F 50,000; 6081 1000; 6083/6084/6085 10,000; 609A 1000;
  60C5 0xFFFFFFFF (EPFW pp228-234, 241). Gear 3003:01/02 numerator/denominator default 1/1; :04 bit 0
  inverts direction (EPFW pp150-151). 3000:04 is a bit field (EPFW p144, Table 6-110): bit 0 axis
  polarity, bit 8 = 1 disables main sensor supervision, bit 9 = 1 disables commutation sensor
  supervision ("commutation errors cannot be detected and the motor might possibly behave
  incorrectly", note [a]), other bits reserved 0. Encoder index type 3 in 3010:02/3020:02 selects
  "3-channel, without index supervision" (p153).
- Current: 30D1:01 averaged (50 Hz low-pass) and :02 actual, I32 mA; 30D0 demand mA (EPFW
  pp182-183). Torque 6077 and 30D2:01 (50 Hz average) per mille of 6076 (EPFW pp184, 224). Velocity
  606C and 30D3:01 (5 Hz average) in velocity units (EPFW p185, p223). Supply voltage 2200:01 in
  0.1 V; power-stage temperature 3201:01 in 0.1 degC (EPFW pp131, 209). Following error 60F4 in
  position units (EPFW p253).
- 6064 is 0 if no main sensor is configured; 606C likewise (EPFW pp221, 223). Changing sensor
  configuration, control structure, commutation sensors or 3000:04 clears 6064, 60E4 and the
  "referenced" bit (EPFW pp134-144). Motor type 6402 = 1 (brushed DC) sets the Hall field of 3000:01
  to none (p134), so a 6402 write is also a sensor-configuration change; 3000:03 values need a
  supported motor type (p143 [a]) and 3000:02 needs 3000:01 configured first (p135).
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
  0x8A82 (fault reaction); inactive in HMM (EPFW pp227-228, 280). In PPM a new target is also said to
  be limited to the range (p227) and checked against it (p22); see EP-D31. Before firmware 0x0140
  the limits were inactive while the axis was unreferenced ("Software position limits are also
  activated in unreferenced state", EPRN p7). 607B position range limit is not implemented (only 0)
  (EPFW p225).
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
  The two limits form a pair: "If the undervoltage limit is set higher than the overvoltage limit,
  the overvoltage limit will be adjusted accordingly" (p132), and the 2201:02 minimum depends on
  2201:01 plus both hystereses (p133). 2201 and 3201:04 are inferred to be the limit objects added
  in firmware 0x0170 (EPRN p4 wording).
- **Speed** 6080 (rpm, p229), 3003:03 (rpm, p151) and 607F (velocity units, range 1..3000:06, p228)
  are settable; 3000:06 max system speed is RO, Backup NO, in velocity units (p145). See section 7.
- **Watchdogs and host loss.**
  - Heartbeat consumer timeout raises 0x8130; reaction per 6007 (2 or 3; there is no "no reaction"
    value), NMT per 1029:01 (0 = to Pre-operational if Operational, default; 1 = no change; no
    "Stopped" option) (EPFW pp73, 76, 213, 277). With 6007 = 2 the reaction is a Disable voltage
    command whose ramp from Operation enabled presumably follows 605B (pp15, 213, 217; inference, see
    section 5). Documented recovery: NMT Reset Communication, then fault reset (EPFW p277).
  - 0x8250 "RPDO timeout": interpolation aborted in a cyclic mode because no PDO arrived within the
    interpolation period, also on master timing violations of synchronous PDOs; Abort connection
    reaction (EPFW p279). This is the only RPDO watchdog: there is no RPDO event-timer object, and
    PPM, PVM and HMM have no receive watchdog other than the heartbeat consumer.
  - Other CAN errors with the Abort connection reaction: 0x8110/0x8111 overrun, 0x8120 passive,
    0x8150 COB-ID collision, 0x81FD bus off, 0x81FE/0x81FF Rx/Tx queue overflow, 0x8210 PDO length
    (EPFW pp266, 276-279). A noisy bus or an over-fast TPDO configuration therefore triggers the
    Abort connection reaction: with 6007 = 3 a quick-stop ramp, then disable; with 6007 = 2 a
    Disable voltage command, which with 605B = 0 may coast (EPFW pp15, 213, 217; inference).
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
  communication and mapping objects, 2000, 2001, the RW subindices of 3000-3003 (3000:05 and
  3000:06 are RO, Backup NO, pp144-145), 6007, 605A-605E, **6060**, 6065, 6067, 6068 (p223), 607C,
  607D, 607F-6081, 6083-6086 (there is no 6082, p67), 6098-609A, 60A8-60AA, 60C2, 60C5. Volatile
  (Backup NO) examples: 6040, 6071, 607A, 60FF, 60B0-60B2, 60B8, 6066, 2201, 3201:04 (EPFW
  pp68-260).
- A restore (1011) takes effect only at the next reset or power cycle, so RAM keeps the old values
  until then (EPFW p72). No page addresses a save (1010) between the restore and the reset; such a
  save presumably stores the RAM values again and undoes the restore (inference).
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
| At least 1 ms between controlword commands and before checking the statusword (footnotes [a]/[b] to rows E and F of the PPM command table only; EPAN pp144-145 "[1 ms]" is 60C2, EP-D28) | EPAN p141 |
| Heartbeat consumer at least 20 ms above producer; 1 ms resolution | EPFW pp73-74; EPAN p72 |
| TPDO inhibit time unit 100 us, default 1 ms | EPFW p95 |
| Digital input filter 1 ms (high-speed 500 us), update 1 kHz; hardware delay < 300 us | EPFW p56; EPHW p63 |
| Standstill window time default 2 ms; standstill timeout default 1000 ms, after which the transition proceeds "even if the standstill conditions are not yet fulfilled"; 65,535 disables the timeout | EPFW pp186-187 |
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
- 2000/2001 change node ID / bit rate only after a store (1010) and a restart ("storing all
  parameters after a change is required, then restart"); an unsaved change is lost on Reset Node
  (EPFW p124; EPCOM p32).
- 3000:01-04, 3001:03, 3003, 3010-3020, 6402, 60A8-60AA: Power Disable only; sensor changes clear the
  position and the referenced bit (EPFW pp134-158, 234-236, 256); 6402 = 1 sets the Hall field of
  3000:01 to none (EPFW p134).
- 3161 values 8 and 9 assign the analog set value; with 9 in CSV the drive sets 60B1 to 0, with 8 in
  CST it sets 60B2 to 0; each function can be mapped only once (EPFW p199). 3142 has the same
  one-function-per-input rule (p189).
- 2201:01 above 2201:02 makes the drive raise 2201:02 itself (EPFW p132).
- 30E0:01 = 4,294,967,295 switches standstill detection off and standstill "is deemed to be reached
  at the end of the trajectory" (p185); 30E0:03 = 65,535 disables the standstill timeout (p187).
  Both affect when the drive brake (function 24) closes (p193).
- 3000:04 bits 8 and 9 disable main and commutation sensor supervision (EPFW p144).
- 30A1:09 selects the unit of 30A1:02 (default 0xFA040300, alternative 0xFD040300); it is absent
  before firmware 0x0170, when 30A1:02 was in uA/(rad s) (EPFW pp168, 170; EPRN p4). The decoded
  unit of the default code is itself contradictory (EP-D34). A 30A1:09 write invalidates a cached
  30A1:02.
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
3. That the node ID equals 2000 or that the bit rate is fixed: on a Compact 50/5 CAN the SW1 DIP
   switches override 2000 (factory ID 1, automatic bit-rate detection ON) (EPHW pp41-43; EPFW p124);
   on a Module 50/5 pins B29-B33 and B34 do the same (EPHW pp23-24, 73-74); LSS can change both
   (EPCOM pp35-38). The pack has no hardware reference for other rows.
4. Node guarding, SYNC production, 1006/1007, TPDO event timers, SYNC divisors other than 1, extended
   IDs, EMCY manufacturer data or EMCY inhibit time; or that TxPDO type 253 answers: every default
   TxPDO COB-ID has bit 30 = 1, "no RTR allowed" (EPFW pp94-99, Table 6-79), and the host needs an
   owner RTR service, so a profile only decodes 253 in a read-back (section 3).
5. CiA 402 option codes beyond the listed values, a "no reaction" host-loss setting or an NMT
   "Stopped" heartbeat reaction.
6. That Shutdown ramps (default 605B = 0 switches the power stage off), that Quick stop de-energises
   (605A = 6 stays in Quick stop active, enabled, with power applied; what is held after the ramp is
   not documented), or that a host loss with 6007 = 2 ramps (it follows 605B; inference).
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
15. That every error clears with a fault reset: the documented recovery differs by code (reset
    device, value back in range, NMT Reset Communication then fault reset for 0x8120/0x8130,
    history clear, physical check; EPFW pp267-283, section 5). No page says that a fault reset alone
    fails for 0x8120/0x8130. Recovery that needs NMT resets or a device reset is an explicit user
    action, never implicit.
16. That 6060 is PPM after boot (Backup YES), or that saved settings survive a 1011 restore.
17. That a feature exists below the firmware row that added it (section 1.1): for example 605D/607C
    before 0x0180, 1029 and the position window before 0x0170, LSS before 0x0160, CSV and
    current-threshold homing before 0x0140, CSP before 0x0130, or active software limits in an
    unreferenced axis before 0x0140.
18. That an IDX drive behaves as an EPOS4 (separate binaries and documents).
19. The 1 ms vendor delay as a completion condition, as a rule for every controlword (it is a
    footnote to the PPM command table, EPAN p141), or any timing not in section 11.
20. That the host is the only master: EPOS Studio over USB/RS232 can reach CAN nodes through the
    drive's gateway, and USB/RS232 writes are not visible on CAN (section 3).
21. That a completed state transition proves standstill: the standstill timeout (default 1000 ms)
    lets the transition, and the drive brake, proceed on a moving shaft (EPFW pp185-187, 193).
22. That 3202:01 value 0x03 means both STO inputs powered (not defined in EPFW p211), or that 3202
    exists on every row (absent on Disk 60/8, Disk 60/12, Micro 24/1.5, Micro 24/5).
23. That 1000 = 0x00020192 and a 1018 read prove standard firmware: a bootloader reports 1000 =
    0x0000012E with 1018:03 = 0 (EPAN p48), and standard firmware has application version 0 in the
    low word of 1018:03 (section 4).

## 14. Discrepancies, gaps and unclear points

- **EP-D01** EPCOM p34: default connection set "four Receive PDOs and three Transmit PDOs". EPFW
  pp94-107 and EPAN p67 define four TxPDOs, and EPCOM p34's own Table 3-13 lists four TxPDOs
  (1800h-1803h), so the sentence contradicts its own table. Use four; confirm with an exported EDS.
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
  only" (EPFW pp37, 39, 41, 42); behaviour with SDO-written targets (limits, jumps) is unspecified.
  The CST pages (pp44-46) carry no such statement, so whether the CST limitation depends on PDO
  communication is not stated either.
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
- **EP-D26** The App Notes "1 ms" controlword spacing (EPAN p141, footnotes [a] and [b] to rows E and
  F of the PPM command table only) and the firmware rule to wait for the statusword (EPFW p14) are
  different conditions; neither gives a maximum transition time.
- **EP-D27** The product page lists "Without sensor (DC motors)" as a sensor option (EPP), while EPFW
  pp193, 221, 275 show that without a main sensor position/velocity read 0, the brake cannot detect
  standstill and 0x7390 "missing main sensor" may be raised. Which modes work sensorless is not
  documented.
- **EP-D28** EPAN p144 (CSP, Table 7-71) and p145 (CSV) list 60C2 "Interpolation time period [b]"
  with "Master's SYNC period (Cycle ticks) [1 ms]" in the column headed "User value [default value]".
  EPFW p241 gives 60C2:01 U8 default 0 (interpolation off), range 0-100, Backup YES, and 60C2:02 =
  -3; EPAN footnote [b] itself describes the behaviour with 0. "[1 ms]" is not the firmware default;
  a profile reads 60C2 and sets it to the actual SYNC period by an explicit request. Owner: stage 09b.
- **EP-D29** 3012 SSI absolute encoder: "Highest subindex supported 13" (EPFW p156), while subindices
  0x01-0x03 and 0x05-0x0E are described (pp156-163): 13 equals the number of described subindices,
  the highest is 0x0E = 14, and 0x04 is not described. 3012:03 "SSI encoding type" shows default
  "0x001" (bits 3..0: 0 binary, 1 Gray) while every default in Table 6-121 is 0 (p158). Record the
  declared highest subindex and the described subindices separately; never generate 3012:04. EDS
  needed (EP-G02). Owner: stage 08a.
- **EP-D30** Controlword bit 8 in CSP/CSV/CST against the shared halt rule. EPFW p215 Table 6-147
  gives bit 8 "Halt" for PPM, PVM and HMM and leaves the CSP, CSV and CST cells for bit 8 empty (bit
  15 is "reserved" in those columns); pp39, 42 and 45 say these modes do not use mode-specific
  controlword bits. EPFW p16 Table 2-7 codes the device-control commands by controlword bits 0-3 and
  7 only, pp14-16 give no precedence of quick stop over halt, and pp23 and 26 define halt 0 as
  execute/continue. The shared rule (canopen_shared 02, State transitions) therefore applies in every
  mode: a stop word keeps bit 8 set (0x010B) when halt is set or unknown and sends 0x000B only when
  halt is known clear (lead decision D3). An empty cell is not "another meaning". The drive's
  reaction to 0x010B in CSx is not documented; it is a first-contact question (stage 12a Q10).
  Audit note: reports R1/R2 called the CSx bit 8 cells "reserved"; the rendered p215 shows them
  empty. The disposition is the same. Owner: stage 04.
- **EP-D31** PPM target outside the 607D range. "In PPM, the new target position is limited to the
  min/max position limit" (EPFW p227) and "A new target position will be checked against these
  limits" (p22, also p45), while 0x8A82 "Movement commanded or actual position runs out of software
  position limit" uses the fault reaction (p280), and p227 also says "An error is launched if the
  actual position value or the demand position value exceed their limits". Whether an out-of-range
  target is clamped, faults, or is clamped and then faults is unresolved. A clamped target would
  set bit 10 at the limit, not at the commanded target. Stage 05 item 10 rejects an out-of-range
  absolute target, or relative end position, before TX when 607D is not 0/0, so the profile never
  provokes the reaction and it stays unmeasured. Owner: stage 05.
- **EP-D32** LSS state. EPCOM p35 says LSS is "only accessible in NMT slave state Stopped" and points
  to Stop Remote Node; EPCOM p33 lists LSS among the services in Stopped. EPCOM p32 says LSS
  communication is active while the node is in initialization and that a node without a valid node
  ID stays there. The pages disagree on where LSS is reachable; an unconfigured node (255) would be
  reached on the p32 reading without any NMT command, while a configured node needs Stop Remote Node,
  which also removes its SDO and PDO path (p31) and, sent to node 0, stops every node (p33). Owner:
  stage 10 item 4.
- **EP-D33** Segmented SDO. EPAN p59 says only the data recorder buffer must be read with segmented
  SDO, while 1008 is a 5-byte VISIBLE_STRING (EPFW p70), 2100:01 is UNSIGNED64 (p128) and 3012:0D is
  UNSIGNED64 RO (p163). Those reads need segmented upload too. Owner: stage 03.
- **EP-D34** 30A1:09 "SI unit position controller I gain" (U32, RW, RXPDO, Backup YES; EPFW p170).
  The value table gives 0xFA040300 "micro ampere / radian second" with the symbol uA*s/rad and
  0xFD040300 "milli ampere / radian second" with mA*s/rad. Decoded with the coding of EPFW pp17-18
  (prefix 0xFA = 1e-6, numerator 0x04 = ampere, denominator 0x03 = second, no radian index), the code
  reads uA/s. EPFW p168 says the I gain was in uA/(rad s) before firmware 0x0170 and asks to
  reconfirm values when importing or exporting parameter files across that release. Tables 6-126 and
  6-127 are captioned "SI units velocity" (editorial). The three forms do not agree, so the unit of
  30A1:02 stays unresolved until an EDS or a measurement shows it; report 30A1:02 with the raw
  30A1:09 code and do not convert it. Owner: stage 08d.

## 15. What a profile can implement from this evidence

With an exported, firmware-matched EDS (still missing) and a configured axis, the documents support
a CANopen/CiA 402 servo profile for EPOS4 CAN variants that:

- identifies by comparing the documented fields of 1018 (vendor 0xFB, hardware word and application
  number per variant, software version and application version), 1000 and 2010, never a composed
  32-bit literal; requires application version 0 and reports a bootloader identity as its own state;
  uses the software version only for per-operation gates from section 1.1, so an operation refuses
  before TX only when its own gate is not met, and a firmware outside the history runs as
  unqualified under the 0x0180 row with declared and observed identity in every result (audit round
  1, lead decisions D1 and D2);
- treats node ID/bit rate as externally configured (SW1 DIP switches on a Compact CAN, pins B29-B34
  on a Module, or LSS; EP-D32), reads 2000/200A, never changes them implicitly;
- uses SDO for configuration and four RxPDO/four TxPDO of at most 8 bytes, configured in
  Pre-operational, TxPDOs on SYNC (type 1) or change (255) with inhibit time; type 253 (RTR) is
  decoded in read-back records only and never configured (lead decision D9); relies on a
  host-produced SYNC with 60C2 matching the SYNC period for CSP/CSV;
- implements the CiA 402 state machine with maxon's restricted option codes, statusword waits, brake
  and standstill delays, stop words that keep bit 8 set when halt is set or unknown (EP-D30), fault
  reset by bit-7 edge and explicit, user-requested NMT reset communication for 0x8120/0x8130;
- offers PPM (absolute/relative, immediate/buffered, halt), PVM, HMM with the 15 listed methods, CSP,
  CSV and CST (per mille of 6076), with fixed increments, decimal-prefixed rpm and rpm/s;
- exposes following-error window, software limits, current limits, 1016 consumer, 1029 and 6007 as
  typed settings, with the restricted value sets above, and reports heartbeat, EMCY codes (bytes 0-2)
  and statusword warning/limit bits.

It cannot yet implement a qualified profile: the EDS, the actual motor/sensor configuration and
firmware read-out, bench evidence for heartbeat-loss reaction, SYNC/RPDO-timeout behaviour, brake
timing and the open discrepancies above are all missing. Nothing here applies to IDX without its own
pack. Host heartbeat production (S11), RTR frames for node guarding (S12, needed only if EP-D02
were resolved in favour of guarding; an RTR for TxPDO type 253 has no seam), host SYNC (S13) and
cyclic RPDO set-value streams (S14) depend on the shared seams in the
[canopen_shared README](../../prompts/optional/canopen_shared/README.md) and stay unsupported until they land.

## 16. Audit round 1 corrections (2026-12-05)

Each entry gives the old claim, the rendered evidence and the replacement. Report IDs (R1-R7) refer
to the audit round 1 reviews summarized in the promptset's audit.md.

- **Firmware gate table (1.1).** Old: "Feature gates by firmware (EPRN pp3-5; EPFW pp288-290)" with
  rows for 0x0160-0x0180 only, LSS cited to EPAN p49 alone, and a hard firmware refusal. Evidence:
  the history runs over EPRN pp3-9 and EPFW pp287-294; EPRN p4 adds 30A1:09, 30A2:05, PWM duty cycle,
  limit objects and index type 3 at 0x0170; EPRN pp5-9 add the 0x0110-0x0160 features; EPRN p5 names
  LSS. New: full table with inferred objects marked; gates are per operation and a firmware outside
  the history is unqualified, not refused (lead decision D1). R3-01, R3-02, R7-07.
- **PDO COB-ID bits (3).** Old: "PDO COB-IDs have bit 29 fixed 0 and range 0x181-0x57F". Evidence:
  EPFW p82 Tables 6-71/6-72 and p94 Tables 6-78/6-79 fix bits 29-11 and allow 0x000 only while bit
  31 = 1. New: "bits 29-11 fixed 0; bits 10-0 take 0x181-0x57F, or 0x000 only while bit 31 = 1".
  R6-10.
- **DIP switch scope (3, 13 item 3, 15).** Old: SW1 described under "Compact 50/5 CAN" as if it
  were the only node-ID path. Evidence: SW1 sits on the CB 50/5 CAN board (EPHW pp41-43); a Module
  uses pins B29-B33 and B34 (EPHW pp23-24, 73-74; p72 is the general CAN note). New: separate Compact
  and Module bullets; no claim for rows without a hardware reference. R3-05.
- **Segmented SDO (3).** Old: "segmented transfer is needed only for the data recorder buffer (EPAN
  p59)". Evidence: 1008 is 5 bytes (EPFW p70), 2100:01 and 3012:0D are UNSIGNED64 (pp128, 163). New:
  both claims side by side as EP-D33. R6-08, R3-09.
- **Abort 0x06090030 (3).** Old: "A value outside a documented range returns 0x06090030 (for example
  607B, EPFW p225)". Evidence: on the CANopen object pages only 607B names it (p225); 10F3 is
  EtherCAT-only (p78); 607A and 60FF have no range (pp225, 256). New: no general range-abort claim.
  R5-09.
- **LSS precondition (3).** Old: "maxon states LSS is accessible only in NMT Stopped (EPCOM p35), so a
  master must send Stop Remote Node first"; firmware gate cited to EPAN p49 only. Evidence: EPCOM p32
  places LSS in initialization for a node without a valid ID; Stop Remote Node removes SDO/PDO (p31)
  and node 0 stops every node (p33); EPRN p5 gives the gate. New: EP-D32 with both readings. R6-03,
  R6-06, R6-11, R3-08.
- **PDO configuration state (3).** Old: mapping written only in Pre-operational, other PDO objects
  silent. Evidence: EPAN p67 "For PDO Configuration, the device must be in state Pre-Operational!"
  covering COB-ID and transmission type (pp67-69); EPFW pp82, 94 state no condition. New: the whole
  PDO configuration is done in Pre-operational; the reaction in Operational is undocumented. R6-01.
- **TxPDO type 253 (3, 13 item 4, 15).** Old: "TxPDOs on SYNC (type 1), RTR (253) or change (255)".
  Evidence: type 253 needs RTR (EPFW p95) and every default TxPDO COB-ID has bit 30 = 1, "no RTR
  allowed" (pp94-99, Table 6-79). New: 253 decoded in read-back only, never configured (lead
  decision D9). R6-02, R1-17.
- **EP-D01 (14).** Old: EPCOM p34 "three Transmit PDOs" against EPFW. Evidence: the same page's
  Table 3-13 lists 1800h-1803h. New: the sentence contradicts its own table. R6-09.
- **EtherCAT-only objects (4).** Old: list without EtherCAT-only objects, cited to EPFW pp64-65.
  Evidence: EPFW p64 marks 10F3 EtherCAT-only; pp64-67 list 1C00-1C33, 2101 and F000-F050. New:
  EtherCAT-only list added, cited pp64-67. R3-06, R7-12.
- **Identity literal (4, 15).** Old: composed 0x61500000/0x01800000 used as the expected read and
  "rejects unknown hardware or pre-0x0170 firmware". Evidence: EPFW p75 defines fields only; EPEDS
  says application number and version are 0x0000 for standard firmware; EPAN p48 Tables 4-32/4-33
  give the bootloader identity. New: compare fields, require application version 0, report a
  bootloader identity separately, gate per operation (lead decisions D1, D2). R3-03, R3-04.
- **1 ms spacing (5, 11, 13 item 19, EP-D26).** Old: "at least 1 ms between controlword commands and
  before reading the statusword" as a general EPAN rule. Evidence: EPAN p141 footnotes [a]/[b] attach
  to rows E and F of the PPM command table only; the "[1 ms]" on EPAN pp144-145 is the 60C2 entry
  (EP-D28). New: scoped to the PPM table; applying it to every word is a profile choice. R4-12.
- **Standstill timeout (5, 11, 12).** Old: "wait for standstill per 30E0 (window default 30 velocity
  units, time 2 ms, timeout 1000 ms; window 0xFFFFFFFF disables detection)". Evidence: 30E0:03 is the
  time standstill "is supposed to be reached, even if the standstill conditions are not yet
  fulfilled" and 65,535 disables it (EPFW p187); the window sentinel is 4,294,967,295 and standstill
  is then deemed reached at the end of the trajectory (p185); brake damage warning (p193). New: a
  completed transition is not standstill evidence; both sentinels listed in section 12. R4-02, R7-09.
- **Fault reset (5, 13 item 15, 15).** Old: "CAN errors 0x8120 and 0x8130 need an NMT Reset
  Communication before the fault reset" and "That a fault reset alone clears 0x8120/0x8130".
  Evidence: EPFW pp276-277 give the recovery "Send NMT command reset communication, then reset fault"
  but no page says a fault reset alone fails; pp267-283 give other recovery classes. New: recovery
  classes listed; the documented recovery is recorded without the stronger claim. R4-04, R4-11.
- **Quick stop wording (5, 13 item 6).** Old: "stay in Quick stop active (enabled, holding)", "stays
  energised", "605A = 6 holds". Evidence: EPFW p217 "stay in Quick stop active, enabled"; p15 "power
  is applied to the motor"; no page describes holding. New: "enabled, power applied to the motor;
  what is held after the ramp is not documented"; transition 16 and 6007 = 2 consequences added.
  R4-10, R4-03, R4-07.
- **Host-loss reaction (8).** Old: "A noisy bus or an over-fast TPDO configuration therefore stops
  the axis." Evidence: 6007 = 2 is a Disable voltage command (EPFW p213) that from Operation enabled
  follows the Shutdown option code (p15), default 605B = 0 power stage off (p217). New: "triggers the
  Abort connection reaction ... which with 605B = 0 may coast" (inference). R4-07.
- **Brake and STO (5).** Old: GPIO brake mentioned without its consequences; "3202:01 shows STO
  input states". Evidence: EPFW pp192, 255 (bit 0 has no description; pin-high rule), p211 (values,
  rows without 3202). New: host-operated brake not engaged by the drive; bit 0 meaning unresolved;
  "active" not defined as powered. R4-05, R4-06.
- **PPM target limit (6, 8).** Old: "607D limits the new target (EPFW p227)". Evidence: p227 clamp,
  p22 check, p280 0x8A82 fault reaction. New: EP-D31 with both claims. R5-03.
- **PPM relative basis (6).** Old: not stated. Evidence: EPFW p22 Figure 3-6 "P_end = Position demand
  value + Target position"; p23 change set immediately = 0. New: relative to 6062. R5-04.
- **PVM bit 11 (6).** Old: "11 speed limited". Evidence: EPFW p216 PVM column "I2t, Current, Max
  velocity"; p27 note. New: "internal limit active" with the three causes. R5-07.
- **HMM gates (6).** Old: no firmware rows for current-threshold or SSI virtual-index methods.
  Evidence: EPRN p7 (0x0140), EPRN p4 (0x0170), EPFW p31 note [a], p232. New: gates added; 60E3 and
  6098 details from pp232, 244. R5-06, R3-07.
- **CSP citation (6).** Old: "(EPFW pp37, 39; EP-D16)". Evidence: the PDO-only statement is EP-D15;
  EP-D16 is the RPDO timeout. New: EP-D15; CSV adds p41; the CST pages carry no PDO-only qualifier
  (pp44-46). R5-08.
- **Max system speed (7, 8).** Old: "**Speed** 6080, 3003:03, 607F and 3000:06 (EPFW pp145,
  228-229)". Evidence: 3000:06 is RO, Backup NO, velocity units, derived from 6080/3003:03 and the
  gear (p145, Tables 6-111/6-112); 6080 and 3003:03 are rpm (pp229, 151). New: settable and RO
  objects separated; velocity-unit requests compare with 607F and 3000:06 only. R5-01, R7-04, R7-15.
- **Gear with reference on motor (7).** Old: "The documents do not give a conversion formula". Added:
  3000:02 bit 12, the pp138-140 rows, note (*4) scope and the p145 inference. R5-02.
- **3000:04 (7, 12).** Old: "3000:04 bit 0 inverts axis polarity". Evidence: EPFW p144 Table 6-110
  bits 8 and 9 disable sensor supervision; p153 index type 3. New: full bit field. R7-05.
- **6402 and 60A9 side effects (7, 12).** Added: 6402 = 1 sets the Hall field to none (EPFW p134);
  60A9 rescaling of stored values undocumented (pp17, 235). R7-02, R7-11.
- **Supply limits (8, 12).** Added: the 2201 pair rule (EPFW pp132-133). R7-03.
- **Software limits below 0x0140 (8).** Added: inactive while unreferenced before 0x0140 (EPRN p7).
  R3-01.
- **Backup list (10).** Old: "3000-3003 ... 607F-6086" without 6068. Evidence: 3000:05/:06 RO,
  Backup NO (pp144-145); no 6082 in the object list (p67); 6068 Backup YES (p223). New: corrected
  list. R7-14, R6-05.
- **Restore then save (10).** Added: a save between restore and reset is not addressed (EPFW p72).
  R6-04.
- **Node ID and bit rate store step (12).** Old: "2000/2001 change node ID / bit rate at the next
  restart (EPFW p124)". Evidence: p124 "storing all parameters after a change is required, then
  restart"; EPCOM p32 unsaved parameters lost on Reset Node. New: store, then restart. R6-07.
- **Analog set value (12).** Added: 3161 values 8/9 zero 60B1/60B2 (EPFW p199). R7-01.
- **30A1:09 (1.1, 12).** Added: unit selector from 0x0170 and EP-D34. R7-06.
- **3012 subindices (14).** Added: EP-D29. R7-08.
- **Raw PDO mapping "YES" (3).** Added: rows that print "YES" stay raw (EPFW p64). R7-17.
- **Other masters (3, 13 item 20).** Added: EPOS Studio through the USB/RS232 gateway (EPCOM p45;
  EPFW p62; EPRN pp6, 9). R6-12, R1-14.
- **Shared seams (15).** Old: no seam dependency stated. New: S11-S14 dependencies with the S12
  scope of lead decision D9. R1-29.
- **CSx bit 8 (5, 14).** Added: EP-D30. Reports R1/R2 called the CSx bit 8 cells
  "reserved"; rendered EPFW p215 shows them empty, which does not change the disposition.

Rejected or not applied in this file: none rejected with page evidence. Findings located only in
promptset files are applied there by the other fix agents.
