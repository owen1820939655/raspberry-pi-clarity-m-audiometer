# AMTR v2 serial protocol

The Mac writes one 443-byte frame per update, nominally 60 per second at 460800 baud, 8N1, with no hardware flow control. Multi-byte fields are little-endian. Floating-point fields use IEEE 754 binary32. Offsets are zero-based from the start of each frame.

| Byte offset | Size | Contents |
| --- | ---: | --- |
| 0 | 4 | ASCII AMTR |
| 4 | 1 | Version 2 |
| 5 | 2 | Payload length 428 |
| 7 | 4 | Unsigned sequence number, starts at zero |
| 11 | 24 | Six floats in order — L peak, R peak, L RMS, R RMS, correlation, sample rate in Hz |
| 35 | 64 | Left spectrum, unsigned bytes |
| 99 | 64 | Right spectrum, unsigned bytes |
| 163 | 256 | 64 interleaved L/R signed 16-bit pairs, scaled by 32767 |
| 419 | 20 | Five floats in order — integrated, short-term, momentary, loudness range, maximum true peak |
| 439 | 4 | CRC-32 of bytes 0 through 438, as returned by Python zlib.crc32 |

The first four floats use dBFS. Correlation spans −1 to +1. Spectrum values 0–100 represent −100 to 0 dB. The 64 bands per channel are logarithmic from 20 Hz to the lower of 20 kHz and Nyquist. The Mac uses a 4096-sample Hann window. Each column takes the largest bin magnitude in its range. Loudness is in LUFS, range in LU and true peak in dBTP.

The receiver searches for AMTR, checks version, length and CRC, and skips forward on invalid input. It counts sequence gaps and displays the latest valid frame. Sending the single ASCII byte R from the Pi resets the sender's measurement session. The scope transmits the most recent 64 pairs from each window, with gaps between windows.

The test fixture [tone.bin](../pi/tone.bin) is one complete synthetic frame at 48 kHz. It contains no system recording.
