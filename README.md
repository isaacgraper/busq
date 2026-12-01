<p align="center">
  <img src="public/busq-banner.jpg" alt="busq" width="720">
</p>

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

[Configuration](docs/configuration.md) - profiles, transports, framing, fields, and fake responses.
[Building](docs/building.md) - toolchain setup and platform notes.
[Example profile](config/bench.yaml)

## License

[MIT](LICENSE) © Isaac Kleimmann Graper
