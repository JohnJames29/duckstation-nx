# Netplay feasibility

DuckStation-NX already maps local players to standard PS1 ports and Multitap slots. The multiplayer menu configures these local devices. The preview has no Switch-to-Switch or Switch-to-PC transport.

The archived DuckStation Netplay project provides a precedent for comparing BIOS, game and settings between peers. Its releases and source require a separate license and compatibility review before code reuse. GGPO supplies a rollback networking library with callbacks for input, simulation and save states. Neither establishes determinism in this port. [DuckStation Netplay releases](https://github.com/HeatXD/duckstation-netplay/releases) · [GGPO](https://github.com/pond3r/ggpo)

Start a feasibility experiment with two copies of the same pinned build, BIOS, disc hash, memory-card image and emulator settings. Replay recorded inputs and compare emulated state hashes frame by frame. Include CD reads, save writes, vibration and Multitap inputs. Repeat with two OLED consoles at stock clocks. Cross-architecture Switch-to-PC support additionally needs the same results across ARM64 and x86-64 CPU paths.

A LAN input-delay prototype could then measure round-trip latency and jitter on wired and wireless networks. Rollback additionally needs bounded state-save costs, fast resimulation, audio handling and a policy for irreversible card writes and achievements. Verify those costs on hardware before choosing a rollback window. No network compatibility or performance result is claimed here.
