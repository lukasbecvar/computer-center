# Computer Center
A native Linux desktop application that shows what is going on inside the computer: CPU, memory, disks, temperatures, hardware and the operating system. Written in C++20 with its own SDL3 interface.
![Dashboard](.github/assets/preview.png)

## Pages
| Page | What it shows |
|---|---|
| Dashboard | CPU, memory, GPU, network, disk I/O, storage, temperatures, top processes; cards open the details |
| CPU | Usage split into user, system and I/O wait, every thread with its clock, load, pressure, processes |
| Memory | What uses the memory, RAM and swap history, pressure, processes with PSS of the selected one |
| GPU | Load, memory, temperature and power with history, clocks and driver |
| Disks | Disks and partitions with live rates, space analysis (treemap and folder tree), the largest files, file types, SMART |
| Network | Traffic of all interfaces or a single one, addresses, link speed, totals and errors |
| Temperatures | All sensors and fan speeds with history, minimum and maximum, own names, limits and alarms |
| Logging | Saves temperatures, fan speeds, voltages, power and load to a CSV file at a fixed interval, with export |
| Hardware | Processor, board, BIOS, graphics cards, memory modules, batteries, PCI and USB devices |
| System | Distribution, kernel, session, Secure Boot; *Copy report* prepares a summary for a bug report |
| System log | Messages of the kernel, services and programs, live, by level, start, source and words; `-word` hides messages |

## Build
```bash
./build.sh              # uses Docker when the SDL3 or D-Bus headers are missing
./build.sh --werror     # warnings are errors
./start.sh              # runs it (builds it first if it is missing)
./test.sh               # tests, offline
./test.sh -R Scanner    # some of them (ctest options)
./clean.sh              # removes build/ and dist/
```
Without Docker you need a C++20 compiler, CMake, Ninja, pkg-config, SDL3, libdbus, nlohmann-json and GoogleTest (or `--no-tests`). A build uses two jobs at the lowest priority unless you pass `-j`.SMART and memory modules work from the build folder too, polkit then shows its generic dialog.

## Packages
```bash
./package.sh --docker           # DEB and RPM in dist/
./package.sh --docker -p DEB
```

## License
MIT, see [LICENSE](LICENSE).
