# Configuration

A busq profile is one YAML file. It defines the transport, the frame layout, and
every command the tool may send. The same file is used by `validate`, `list`,
`describe`, and `call`.

Pass it explicitly with `--config`, or let busq look for `busq.yaml` in the
current directory and then `config/busq.yaml`.

```yaml
version: 1
name: bench

transport:
  type: fake
  timeout: 200ms
  retries: 1
  framing:
    header: [0xAA, 0x55]
    version: 1
    crc: crc16-modbus

commands:
  ping:
    request:
      cmd: 0x00
    response:
      cmd: 0x80
      fields:
        - { name: result, type: u8 }
```

## Top level

| Key | Required | Meaning |
|---|---|---|
| `version` | no | Schema version. Must be `1` when present. |
| `name` | no | Profile name shown by the CLI. Defaults to `unnamed`. |
| `transport` | yes | How bytes reach the device. |
| `commands` | yes | Non-empty map of command name to request/response layout. |

## Transport

| Key | Transports | Meaning |
|---|---|---|
| `type` | all | `fake`, `serial`, `tcp`, or `signalr`. |
| `timeout` | all | Default reply timeout. Bare numbers are milliseconds; `ms`, `s`, and `m` suffixes are accepted. |
| `retries` | all | Extra attempts after the first. Default `0`. |
| `port` | serial | Port name, for example `COM7`. |
| `baud` | serial | Line speed. Default `115200`. |
| `host`, `tcp_port` | tcp | Remote endpoint. |
| `url` | signalr | Hub URL. |
| `framing` | all | Frame layout, described below. |
| `fake` | fake | Canned replies, described below. |

Phase 1 implements the `fake` transport. The other types are parsed so a profile
can be prepared ahead of time; `call` reports that the transport is not built
yet.

## Framing

```text
header | [version] | [seq] | cmd | len | payload | crc | [footer]
```

| Key | Default | Meaning |
|---|---|---|
| `header` | `[0xAA, 0x55]` | Sync bytes used to find a frame. |
| `footer` | none | Optional trailing bytes, checked after the CRC. |
| `version` | `1` | Value placed in the version field. |
| `include_version` | `true` | Set to `false` to omit the version byte. |
| `include_seq` | `true` | Set to `false` to omit the sequence byte. |
| `crc` | `crc16-modbus` | `none`, `crc16-modbus`, `crc16-ccitt`, `xor8`, or `sum8`. |
| `crc_endian` | `little` | Byte order of a 16-bit CRC. |

The CRC covers every byte between the header and the CRC itself: version,
sequence, command, length, and payload. `len` is one byte, so a payload is
limited to 255 bytes.

Byte lists accept YAML sequences and strings:

```yaml
header: [0xAA, 0x55]
header: "AA 55"
header: "0xAA,0x55"
```

A string containing hex letters or a `0x` prefix is read as hex. A string of
plain numbers such as `"170, 85"` is read as decimal.

## Commands

```yaml
commands:
  get_status_data:
    description: Read the device status block.
    request:
      cmd: 0x01
      fields:
        - { name: target, type: u8, default: 1, min: 1, max: 247 }
    response:
      cmd: 0x81
      fields:
        - { name: result, type: u8, match: 0 }
        - { name: status, type: u16, endian: big }
    timeout: 500ms
    retries: 2
```

| Key | Required | Meaning |
|---|---|---|
| `request.cmd` | yes | Command byte sent to the device. |
| `response.cmd` | no | Expected reply command. Defaults to `request.cmd \| 0x80`. |
| `request.fields`, `response.fields` | no | Ordered field list. Omit for an empty payload. |
| `description` | no | Shown by `list` and `describe`. |
| `timeout`, `retries` | no | Override the transport values for this command. |

## Fields

Each field is encoded in order, with no padding between fields.

```yaml
- { name: status, type: u16, endian: big, description: Device status word }
```

### Types

| Type | Size | Notes |
|---|---|---|
| `u8`, `i8` | 1 | Unsigned / signed integer. |
| `u16`, `i16` | 2 | Default big-endian. |
| `u32`, `i32` | 4 | Default big-endian. |
| `f32` | 4 | IEEE-754, default big-endian. |
| `bool` | 1 | `0` or `1`. |
| `bytes` | variable | Requires `length` or `rest: true`. |
| `ascii` | variable | Requires `length` or `rest: true`; padded with NUL on encode, trailing NULs trimmed on decode. |

### Modifiers

| Key | Applies to | Meaning |
|---|---|---|
| `default` | request and fake reply | Value used when the field is omitted. |
| `const` | integer, bool | Fixed value. A caller may omit it; if supplied it must match. |
| `match` | integer, bool | Expected reply value. A mismatch rejects the response. |
| `min`, `max` | numeric | Inclusive bounds, checked at load time and at call time. |
| `length` | bytes, ascii | Fixed size in bytes. |
| `rest` | bytes, ascii | Consume the remaining payload. Must be the last field. |

Rules enforced when the profile loads:

- field names are unique within a command;
- `rest` cannot be combined with `length`, and must be last;
- `bytes` and `ascii` need one of the two;
- `length` and `rest` are only valid on `bytes` and `ascii`;
- defaults, constants, and matches must fit their declared type and range.

### Values

Integers accept decimal, hexadecimal (`0x`), binary (`0b`), and octal (`0o`)
input. Booleans accept `true`/`false`, `1`/`0`, `on`/`off`, and `yes`/`no`.
Byte fields accept the same strings as framing headers.

```powershell
busq call get_status_data --set target=1
busq call write_block --set address=0x20 --set data="AA 55 01"
```

## Fake replies

The `fake` transport answers from the profile, so commands work without a board.

```yaml
transport:
  type: fake
  fake:
    responses:
      ping:
        fields:
          result: 0
      get_status_data:
        fields:
          result: 0
          mode: 3
          status: 4660
```

| Key | Meaning |
|---|---|
| `fields` | Named response values, encoded with the command's response spec. |
| `raw` | A complete frame as bytes, including header and CRC. |
| `delay_ms` | Optional delay before the reply. |
| `cmd` | Optional reply command override. |

Use `fields` for normal work and `raw` when a test needs an exact frame.
`busq validate` encodes and decodes every configured fake reply, which catches
spec drift before a call is made.

## Environment variables

Any scalar may reference the environment:

```yaml
transport:
  type: serial
  port: "${env:BUSQ_PORT:-COM7}"
```

`${env:NAME}` fails to load when the variable is missing. `${env:NAME:-fallback}`
uses the fallback instead.

## Checking a profile

```powershell
busq validate -c config/bench.yaml
busq list -c config/bench.yaml
busq describe get_status_data -c config/bench.yaml
```

`validate` checks the schema and the fake replies. `describe` prints the request
and response layout, including defaults, ranges, and expected values.
