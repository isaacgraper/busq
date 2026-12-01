<p align="center">
  <img src="public/busq-banner.jpg" alt="busq" width="360">
</p>

<h1 align="center">busq</h1>

<p align="center">Config-driven communication service for lab hardware.</p>

Describe the wire, the frame, and the commands in YAML. busq builds the
request, validates the reply, and prints named values. Swap the profile to move
from a fake device to a serial port or a remote service; the command definitions
stay the same.

## Install

Requires CMake 3.25+, a C++20 compiler, and vcpkg.

```powershell
cmake --preset windows-x64
cmake --build --preset windows-x64
ctest --preset windows-x64
```

See [Building](docs/building.md) for toolchain setup and platform notes.

## Usage

```powershell
busq validate -c config/bench.yaml
busq list -c config/bench.yaml
busq call get_status_data --set target=1 -c config/bench.yaml
busq call ping --hex -c config/bench.yaml
```

## Documentation

- [Configuration](docs/configuration.md) — profiles, transports, framing, fields, and fake responses.
- [Protocol 101](docs/protocol-101.md) — buses, UART, checksums, and designing a board protocol.
- [Building](docs/building.md) — toolchain setup and platform notes.
- [Example profile](config/bench.yaml)

## Status

Phase 1 ships YAML profiles, the binary codec, the fake transport, the CLI, and
the test suite. Serial, TCP, `busq sim`, and the SignalR/NTL profile are next.

## License

[MIT](LICENSE) © Isaac Kleimmann Graper
