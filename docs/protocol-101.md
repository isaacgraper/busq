# Protocol 101

A practical primer for anyone connecting `busq` to a board for the first time.
It explains what a bus is, what UART and parity actually do, how Whirlpool's
WIN protocol works, and how to design a small, reliable protocol of your own.

`busq` does not require you to know any of this to run a command. It does make
debugging much easier when a frame is rejected.

## 1. Layers, not one thing

"Bus" gets used for four different things. Keep them separate:

| Layer | Question it answers | Examples |
|---|---|---|
| Electrical | What voltage, how many wires, who may drive the line | TTL UART, RS-232, RS-485, CAN |
| Framing | Where does a message start and end | DLE/STX, `AA 55` + length, COBS `0x00` |
| Message | Who is talking, what command, which fields | dest/src nibbles, `cmd`, `seq` |
| Application | What the data means | NTL `GetStatusData`, a status struct |

`busq` follows the same split:

- the **transport** owns the electrical layer (serial, TCP, SignalR),
- the **codec** owns framing and field encoding,
- the **YAML command** owns the application meaning.

Swapping a board never touches the command definition.

## 2. Point-to-point vs bus

- **Point-to-point**: exactly two devices, one wire pair. No addressing, no
  arbitration. A laptop connected to one STM32 is point-to-point.
- **Bus**: three or more devices share the same wires. That adds *addressing*
  (who is this message for?) and *arbitration* (who may speak now?).

UART itself is point-to-point. To build a bus on top of it you add transceivers
(for example RS-485) and rules such as master/slave or token passing. WIN is a
bus: up to 14 nodes share one data line, so it needs both addressing and
arbitration.

- **Full-duplex**: both directions at once (UART has separate TX and RX wires).
- **Half-duplex**: one direction at a time (one shared wire, like WIN or
  RS-485), which requires turn-taking.

## 3. UART in 60 seconds

UART has no clock wire. Both sides agree on a speed (**baud**) and every byte
carries its own synchronization:

```text
idle ──┐     ┌── data bits (8) ──┐     ┌── idle
       └─start(0)─ 1 0 1 1 0 0 1 0 ─ parity? ─ stop(1) ─
```

- **Baud** is bits per second on the wire, including overhead. At 115200 with
  8N1 each byte costs 10 bits (1 start + 8 data + 1 stop), so about 11.5 kB/s.
- **8N1** means 8 data bits, **N**o parity, 1 stop bit. It is the default
  almost everywhere and what WIN uses (`UART_PARITY_NONE`,
  `UART_STOP_BIT_1` in the firmware).
- **Parity** adds a ninth bit per character so the receiver can check whether
  the number of `1` bits is even or odd. It detects a single flipped bit (and
  any odd number of flips) per character. It cannot correct, cannot detect two
  flips, and costs 10% of the bandwidth.
- **CRC** is per *frame*, not per character, and is much stronger. That is why
  WIN uses 8N1 plus CRC8, and why `busq` recommends CRC16 for your own board.
  When you have a CRC you do not need parity.

Common electrical variants:

| Name | Wires | Topology | Typical use |
|---|---|---|---|
| TTL UART | TX, RX, GND | point-to-point, short | STM32 to USB-UART |
| RS-232 | TX, RX, GND | point-to-point, ±12 V | legacy PCs |
| RS-485 | A/B differential | multi-drop, long, noisy | industrial |
| CAN | CANH/CANL differential | multi-master, arbitration | cars, machines |
| LIN | 1 wire | master/slave | car body electronics |
| I2C / SPI | 2 / 4 wires | on-board chips | sensors, flash |

A laptop to STM32 link is plain TTL UART through a USB-UART chip. No
transceiver, no termination, no magic.

## 4. How WIN works

From the appliance firmware (`Win.c`, `Win.h`, `Win_prm.h`):

```text
DLE 0x10 | STX 0x02 | address(dest:4, src:4) | sap(sap:4, msg_count:4) | length | payload | CRC8
```

- **DLE/STX** marks the start; the length tells the receiver how much to read.
- **CRC8** is computed from init `0xFF` over the header and payload. A bad CRC
  drops the frame and increments an error counter.
- **ACK 0x06** must come back within about 3 ms or the frame is retried
  (3 attempts).
- **Nodes 0-13**. Each node gets a time slot `(node * 2) + 4` ms after the line
  goes idle. A node that wants the bus writes `~node` (the bitwise complement
  of its address) and listens for the echo. If the echo matches, it owns the
  bus; if not, another node won.
- **34 ms of silence** resets the contention state.

This is why WIN is "coupled": it is not just a frame format, it is a shared-line
arbitration scheme with timing and acknowledgements. `WP.Hub.Service.exe` and
the CCB2 bridge hide all of that and expose a SignalR API over USB.

Key takeaway: WIN is a *bus protocol*. A laptop and one STM32 do not need a bus
protocol, they need a point-to-point frame protocol, which is much simpler.

## 5. What every protocol needs

Every protocol answers the same six questions:

| Need | Why | Simplest answer |
|---|---|---|
| Framing | Find messages after noise or truncation | `AA 55` sync + length byte |
| Integrity | Detect corruption | CRC16 |
| Correlation | Match a reply to its request | `seq` echoed back |
| Timeout | Never hang forever | 500 ms, N retries |
| Encoding | Interpret bytes | explicit types and endianness |
| Versioning | Change later without breaking | one `version` byte |

Addressing and arbitration are only needed with three or more devices. Skip
both for a laptop-to-board link.

## 6. The busq reference frame

```text
AA 55 | ver | seq | cmd | len | payload... | crc16(lo, hi)
```

| Field | Size | Purpose |
|---|---|---|
| `AA 55` | 2 | Sync. Lets the receiver resync after garbage. |
| `ver` | 1 | Protocol version. Change the payload without a second protocol. |
| `seq` | 1 | Request id, echoed by the reply. Drops stale replies. |
| `cmd` | 1 | Command number. `0x81` is the reply to `0x01`. |
| `len` | 1 | Payload length, 0-255. Binary payloads need no escaping. |
| `payload` | `len` | Encoded request or response fields. |
| `crc16` | 2 | CRC16/MODBUS over `ver..payload`, transmitted low byte first. |

A real exchange:

```text
-> AA 55 01 07 01 01 01 <crc>        get_status_data, target=1
<- AA 55 01 07 81 03 00 12 34 <crc>  result=0, status=0x1234
```

That is the whole protocol. The board-side parser is a state machine of about
100 lines: find `AA 55`, read the length, collect `len` payload bytes plus two
CRC bytes, verify, dispatch on `cmd`, encode a reply, send it.

## 7. Expressing it in YAML

```yaml
transport:
  type: serial
  port: COM7
  baud: 115200
  timeout: 500ms
  retries: 1
  framing:
    header: [0xAA, 0x55]
    version: 1
    crc: crc16-modbus

commands:
  get_status_data:
    request:
      cmd: 0x01
      fields:
        - { name: target, type: u8, default: 1 }
    response:
      cmd: 0x81
      fields:
        - { name: result, type: u8 }
        - { name: status, type: u16, endian: big }
```

The command name is the only thing the caller sees:

```powershell
busq call get_status_data --set target=1
```

Swap the `transport` block and the same command runs somewhere else. The same
command over TCP to `busq sim` requires no board at all.

## 8. Designing your own protocol

If you own both ends (your board, your firmware), you may choose everything.
The compatibility problem only exists because the ACU and CCB2 already speak
WIN.

You still must not hand-wave framing, CRC, timeouts, and versioning. Everything
else can be as simple as you like:

- no addressing, no arbitration, no ACKs for a point-to-point link,
- a fixed `AA 55` sync and a length byte,
- CRC16/MODBUS as a standard algorithm,
- strict request/response with `seq`,
- one version byte.

"Custom protocol" does not mean "reinvent everything". Borrow standard parts:
CRC16/MODBUS, COBS framing, 8N1. What you are defining is only the contract.

## 9. Alternatives

| Option | What it is | Strengths | Costs |
|---|---|---|---|
| Custom `AA 55` + CRC16 | this document | trivial firmware, easy to read in a terminal, binary-safe | you own the spec |
| Modbus RTU | standard industrial protocol | off-the-shelf tools, known by integrators, standard errors | register model, strict 3.5-character timing, 256-byte cap |
| COBS / SLIP + CRC16 | standard framing, custom payload | perfect resync, no byte stuffing | payload still custom, delimiter-based |
| CBOR / MessagePack | self-describing binary payload | schema evolution, PC libraries | more MCU code and RAM, still needs framing |
| WIN (DLE/STX/CRC8) | Whirlpool proprietary bus | real ACU compatibility | addressing, msg-count, timing, plus the whole NTL application layer |

Two different goals, worth separating:

- **Level 1, test busq:** any framed request/response. The board is just a
  peer. Days.
- **Level 2, run RAFE suites at home:** the board must emulate the ACU at WIN
  and NTL level (node addresses, API 005/018/019/220, opcodes, status layout).
  The STM32 can physically speak WIN over UART without CCB2, but the
  application emulation is the real cost. Weeks, and a separate project.

## 10. A learning path

1. **`busq sim` over TCP.** No wire, no board. Watch frames, CRC, timeouts.
2. **USB-UART loopback.** Jumper TX to RX; every byte is echoed. Proves the
   framing and CRC against a real COM port.
3. **STM32 as an echo or responder.** The same frame, now across two machines.
4. **Only if needed, emulate WIN/NTL.** A separate, much larger project.

## 11. Glossary

- **UART**: byte-level serial hardware (start/data/stop bits).
- **Baud**: line speed in bits per second, overhead included.
- **8N1**: 8 data bits, no parity, 1 stop bit.
- **Parity**: one extra bit per character, a weak per-character error check.
- **CRC**: strong per-frame checksum. CRC8 in WIN, CRC16 recommended here.
- **Half-duplex**: one direction at a time; needs turn-taking.
- **Multi-master**: several devices may initiate; needs arbitration.
- **Arbitration**: the rule for who talks next (WIN uses time slots and a
  grant byte).
- **Framing**: how the receiver finds message boundaries.
- **Resync**: recovering after a truncated or corrupted frame.
