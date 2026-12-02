# ESP32-S2 runtime inventory and serial trials, 2 December 2026

The ESP-Prog-2 on COM15 (serial `94A990398B40`) connected the PC to ESP32-S2FH4 UART0. The S2 controlled one 1 Mbit/s CAN interface with CL86-C nodes 1 and 2. All images used ESP-IDF 5.5.5 and reported route protocol 20 during the rate trials. The 921600-baud monitored move ran on `14b10499`. The repaired export ran at 2,000,000 baud on `b0c397f8` and at 921600 and 3,000,000 baud on `126b416c`. Each trial includes the image hash reported by the running firmware.

## Retained measurements

| PC UART baud | Node 1 trial | Bytes per dump | Seconds per dump | Loss and rejection counter increases |
| ---: | ---: | ---: | --- | ---: |
| 921,600 | 2075040 | 14,634 | 2.875, 2.860 | 0 |
| 2,000,000 | 2075030 | 15,189 | 2.937, 2.922 | 0 |
| 3,000,000 | 2075050 | 14,756 | 2.859, 2.859 | 0 |

Each pair contains two byte-identical complete copies of the addressed record. The snapshots before and after each pair showed zero for `inputDropped`, `consoleDropped`, `outputRejected` and `benchDiscard`. The summary also checks the row counts and the record's primary and tail loss flags. Times run from the dump notification through the matching END received by the PC. These measurements cover the reader, bridge, firmware and its bounded output schedule.

## Reading the evidence

[Download the raw records and summaries](fixture-records.zip). ZIP SHA-256 `a3067c0fe5be94e40f07726ac89e62b55bb6194bc53e8ef69f7305a78f4c778a`. Paths below start at the archive root.

- `rate-921600-sealed`, `rate-2000000` and `rate-3000000` contain the measurements in the table. Each `measurement` directory holds the exact `rx.bin`, request, timed transcript and summary. Each rate has a matched firmware ping, two 22-read drive regressions, local record releases, and memory and node-table pages.
- `rate-921600/measurement` preserves the first failed repeated dump. Heartbeats extended the live tail during output. `archived-921600/measurement` preserves two matching 15,418-byte dumps from the same earlier firmware after moving the result to compact storage. The sealed 921600 run repeats the live-record case after the fix.
- `monitor-motion` contains the passive observations, readbacks, enable, arming, requested move, terminal and stationary quick stop. `restored` inside that directory holds the final two-node checks. The host retained the raw collector's initial refusal and the local record release refusal while a dump was active. `verification.json` contains the offline replay results.
- The `flash-<rate>` directories, including `flash-921600-sealed`, retain build and flash metadata, layout, MAC check and flash log. The early `pre*` and `before-flash-*` captures record the preceding image and baseline.
- After extracting the archive, use the repository's `scripts/s2_evidence.py` to replay the individual drive records. The `assess` function in `scripts/s2_uart_trial.py` takes the raw measurement bytes and the baud, node and trial from its adjacent `request.json`. [Stage report](../../reports/prompt_75.md)

Run the archived motion checks from the repository with `python EXTRACT/monitor-motion/verify_offline.py --hil EXTRACT --helpers EXTRACT/offline --scripts scripts --output replay.json`, substituting the extraction path.

Final position and standstill are drive readbacks. Nobody at the bench independently observed the shafts, fault LEDs or electrical levels.
