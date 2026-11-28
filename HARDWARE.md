# Hardware notes

## Infrared

Researched 2026-11-28 from LilyGo's schematic and the Vishay datasheet. Nothing
here has been tested on hardware, and the firmware does not use IR yet.

### Parts and pins

| Part | Device | GPIO | Notes |
|---|---|---:|---|
| Receiver | Vishay TSOP75338 | 1 | `IR_RX`; 38 kHz demodulating receiver |
| Emitter | Vishay VSMY14940 | 2 | Driven through an MMBT3904 transistor |

LilyGo calls GPIO2 `IR_EN`, but on the schematic it drives the emitter's
transistor, so it is the transmit pin.

The receiver only responds to light pulsed at 38 kHz and outputs the envelope of
those pulses. The transmitter must generate the carrier.

### Receiver limits

One carrier cycle is 26.3 µs.

| Constraint | Value |
|---|---|
| Minimum burst | 6 cycles (158 µs) |
| Minimum gap after a burst of 6 to 35 cycles | 10 cycles (263 µs) |
| Minimum gap after a burst over 35 cycles | More than 9 x the burst length |
| Maximum continuous short bursts | 2000 per second |
| Output pulse width | Input width -3 to +3.5 cycles (about +/-90 µs) |
| Output delay | 4 to 10 cycles |

### Maximum speed

About **2 kbit/s** raw with the encoding proposed below, and less after framing,
checksums and acknowledgements. This is a calculated figure.

- The receiver sets the limit. The emitter and transistor can switch faster.
- 2400 baud UART on a 38 kHz carrier is about 16 cycles per bit, but long runs of
  zeros break the long-burst rule: a `0x00` byte is about 140 cycles of carrier
  followed by only a stop bit. A lower baud rate does not fix this.
- Standard remote-control protocols such as NEC are slower.
- IrDA rates (115 kbit/s and up) are not possible with this receiver, even though
  the ESP32 UART has an IrDA mode. They would need extra hardware.

## IR protocol proposal

A proposal for device-to-device transfer, such as cloning settings. All values
are starting points to tune on real units.

### Symbol encoding

Pulse-distance encoding: every burst has the same length, and the gap after it
carries two bits.

| Bits | Burst (cycles) | Gap (cycles) | Total |
|---|---:|---:|---:|
| `00` | 8 | 12 | 20 (526 µs) |
| `01` | 8 | 22 | 30 (789 µs) |
| `10` | 8 | 32 | 40 (1053 µs) |
| `11` | 8 | 42 | 50 (1316 µs) |

- Average rate with random data: 35 cycles per symbol, about 2.2 kbit/s. The
  range is 1.5 to 3.8 kbit/s depending on content.
- The fastest case is about 1900 bursts per second, close to the 2000 limit.
- The decoder times from the start of one burst to the start of the next, with
  thresholds halfway between the nominal totals (25, 35 and 45 cycles).
- A final burst closes the last symbol.
- Generate and capture with the ESP32-S3 RMT peripheral.

The 10-cycle spacing allows 5 cycles of timing error. The datasheet's output
delay can vary by 6 cycles, so measure the real jitter first. If symbols are
misread, widen the spacing and accept a lower rate.

### Framing

| Field | Size | Purpose |
|---|---:|---|
| Start marker | 1 burst and gap | A length that no data symbol uses; value to be chosen |
| Version | 1 byte | Protocol version |
| Type | 1 byte | Offer, data, acknowledge or abort |
| Sequence | 1 byte | Block number |
| Length | 1 byte | Payload bytes, 0 to 64 |
| Payload | 0 to 64 bytes | Settings data |
| CRC | 2 bytes | CRC-16 over version to the end of the payload |

The start marker must also follow the burst and gap limits above.

### Transfer

- Half duplex. Ignore the receiver while transmitting, as it may see reflections
  of the device's own emitter.
- Send one block, wait for its acknowledgement, and retry a limited number of
  times after a timeout.
- Apply the new settings only after every block has arrived and a check over the
  whole transfer passes.
- The receiving device must be put into an accept mode by its user.

At these rates 1 KB takes roughly 4 to 5 seconds with the devices pointed at each
other.

### To measure on hardware

- Range and alignment tolerance.
- Timing jitter at short and long range, and in sunlight or indoor lighting.
- Error rate for each gap spacing.
- Whether the receiver suppresses a long continuous transfer.

## Sources

- [LilyGo T-Embed CC1101 repository](https://github.com/Xinyuan-LilyGO/T-Embed-CC1101)
  (schematic in `hardware/`, dated 2024-07-29)
- [Vishay TSOP753 datasheet](https://www.vishay.com/docs/82495/tsop753.pdf)
