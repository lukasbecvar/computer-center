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
| Hardware | Processor, board, BIOS, graphics cards, memory modules, batteries, PCI and USB devices |
| System | Distribution, kernel, session, Secure Boot; *Copy report* prepares a summary for a bug report |

## Good to know
- **It only reads.** Nothing is deleted, no process is stopped, no setting is changed.
- **It runs without root.** Only SMART data and memory module details need a password. A separate small program reads them through polkit; it accepts nothing but the name of a physical disk.
- **History lives in memory** and is gone when the application quits. Nothing is sent anywhere.
- **Missing values show N/A.** A sleeping disk or graphics card is not woken up.
- The space analysis counts allocated blocks like `du -x`: symbolic links and other mounted disks are left out, hard links count once. The number differs from the usage of the whole file system, most of all on btrfs, where compression, shared copies and snapshots play a role.
Recommended packages: `smartmontools` (SMART), `dmidecode` (memory modules), `polkit`, `hwdata` (device names). The application tells you when one is missing.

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

## Keys
`Ctrl+1` to `Ctrl+9` pages, `Ctrl+Tab` disk tabs, `Ctrl+F` filter processes, `F5` read again, `F11` maximize, `Ctrl+,` settings, `Ctrl+W` close, `Ctrl+Q` quit.

## Files
- `~/.config/computer-center/config.toml` settings, sensor names and limits
- `~/.local/share/computer-center/logs/` logs

## Source
```text
src/app         window, navigation, settings, sampling, configuration
src/pages       one module per page, independent of the others
src/ui          renderer, font, charts, tables, treemap
src/collectors  CPU, memory, network, disk, process and GPU metrics
src/sensors     temperature sensors and alarms
src/storage     disk list, space analysis, SMART parser
src/sysinfo     hardware and system facts
src/platform    D-Bus, tray, autostart, processes
helper          the program that runs as root
```

## License
MIT, see [LICENSE](LICENSE).
