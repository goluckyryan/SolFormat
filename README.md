# SolFormat

The SOLARIS `.sol` raw-data format: one copy, shared by
SOLARIS_DAQ (writes it, `Aux/EventBuilder` reads it) and SOLARIS_Analysis
(`armory/builder/SolBuilder` reads it). Each parent uses this repository as a git submodule.

| File | What |
|---|---|
| `Hit.h` | one digitizer hit (PHA / PSD fields, traces); `DataFormat`, `DPPTypeOf()`, `MaxTraceLenght` |
| `SolReader.h` | reads `.sol` files block by block |
| `solDump.cpp` | prints `.sol` files as text (`make` builds `solDump`; no ROOT needed) |

## solDump

```bash
make
./solDump FILE.sol...              # one line per block, then a summary per file
./solDump -c FILE.sol...           # summary only: formats, blocks, time span, rate, hits per channel
./solDump -n 20 -s 1000 FILE.sol   # 20 blocks from block 1000
./solDump --ch 3 FILE.sol          # channel 3 only
./solDump -t FILE.sol              # with trace samples (analog probe 0); -T all probes
./solDump -v FILE.sol              # every field of each block
```
Exit 1 when a file cannot be opened or is damaged.

## Block layout

Every block starts with a 2-byte identifier `0xAA00 | format`, plus `0x10` for PSD firmware. All fields are
little-endian and packed. `[PSD]` fields exist only in PSD blocks.

| format | fields after the identifier |
|---|---|
| ALL (0x0) | channel 1, energy 2, [energy_short 2], timestamp 6, fine_timestamp 2, flags_high 1, flags_low 2, downSampling 1, board_fail 1, flush 1, trigger_threshold 2, event_size 8, aggCounter 4, traceLength 8 (N), analog probe types 2, digital probe types 4, analog probes 2 × 4N, digital probes 4 × N |
| OneTrace (0x1) | channel 1, energy 2, [energy_short 2], timestamp 6, fine_timestamp 2, flags_high 1, flags_low 2, traceLength 8 (N), analog probe type 1, analog probe 4N |
| NoTrace (0x2) | channel 1, energy 2, [energy_short 2], timestamp 6, fine_timestamp 2, flags_high 1, flags_low 2 |
| Minimum (0x3) | channel 1, energy 2, [energy_short 2], timestamp 6 |
| MiniWithFineTime (0x4) | channel 1, energy 2, [energy_short 2], timestamp 6, fine_timestamp 2 |
| Raw (0xA) | dataSize 8, data (dataSize bytes) |

File names: `<exp>_<run:03d>_<board:02d>_<serial>_<part:03d>.sol`; a new part starts at 2 GB. Parse
them from the right: an experiment name may contain `_`.

## `ReadNextBlock()` return values

| | |
|---|---|
| 0 | a block was read into `hit` |
| -1 | end of file (or no file) |
| -2 | bad block identifier |
| -3 | a trace or raw length beyond the `Hit` buffers (corrupt data); the rest of the file is skipped |
| -4 | the last block is cut off (the DAQ stopped mid-write); the rest of the file is skipped |

## Changes from the copies in SOLARIS_DAQ

- `SolReader.h` includes `"Hit.h"` (not `"../Hit.h"`).
- The `-3` and `-4` checks above. Before them a corrupt length field overran the probe arrays.
- `Hit.h`: `RawBufferSize` names the 20 MB raw buffer.

Still to come: the block writer, taken out of `Digitizer2Gen::SaveDataToFile()`, so that the writer and
the reader live in one file.
