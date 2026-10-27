# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

See `PROJECT_FUNCTIONS.md` for the current project structure, active features, and the 2026-10-26 plugin removal status.

## Build System

This is a **Qt 5.12+ C++ project** using **qmake** (`.pro` files), targeting Windows (MSVC and MinGW). The entry point is:

```
RealTimeGISMap.pro   (TEMPLATE = subdirs, ordered build)
```

**Build order** (enforced by `CONFIG += ordered`):
1. `lib/` — static/shared libraries
2. `Plugin/` — plugin DLLs
3. `Main/` — main executable (`DemoMain.exe`)

**Build commands:**
```bash
# Generate Makefiles and build (MSVC)
qmake RealTimeGISMap.pro
nmake

# Or open in Qt Creator and build from there
```

The build outputs go to `Debug/` or `Release/` subdirectories (some libs use `Debug_MSVC`/`Release_MSVC` for MSVC builds as configured in `lib/SocketManager/SocketManager.pro`).

Post-link steps in `Main/Main.pro`:
- Copy dependent DLLs (`MyPluginCore`, `MyCustomWidget`, `MyMessageBox`) to the output directory
- Copy `Config/IniConfig.ini` to `<out>/Config/`
- Run `windeployqt` to bundle Qt runtime dependencies (including WebEngine resources)

## Project Architecture

### Three-layer architecture

```
Main (DemoMain.exe)
  ├── lib/           — Shared C++ libraries (compiled first)
  ├── Plugin/        — Dynamically loaded plugin DLLs (compiled second)
  └── Main/          — Host application shell + Cesium GIS frontend (compiled last)
```

### Layer 1: Libraries (`lib/`)

| Library | Type | Purpose |
|---------|------|---------|
| `MyPluginCore` | shared lib | **Plugin interface** (`PluginInterface`) + **message bus** (`PluginMessageBus`) for inter-plugin publish/subscribe communication |
| `IniConfig` | shared lib | INI file reader (used for plugin enable/disable config) |
| `MyCustomWidget` | shared lib | Reusable custom Qt widgets |
| `MyMessageBox` | shared lib | Custom message dialog |
| `MyThreadFile` | shared lib | Thread/file utilities |
| `SocketManager` | **static lib** | TCP/UDP socket I/O — wraps Npcap for raw UDP capture (via wpcap/Packet), includes TCP client/server and multiple UDP receiver backends (IOCP, RIO, pcap, raw) |

**Plugin Interface** (`lib/MyPluginCore/plugininterface.h`):
```cpp
class PluginInterface {
    virtual QString pluginId() const = 0;
    virtual QString pluginTitle() const = 0;
    virtual QWidget *createWidget(QWidget *parent) = 0;
    virtual void attachMessageBus(PluginMessageBus *bus) = 0;
};
```

**Message Bus** (`lib/MyPluginCore/pluginmessagebus.h`): A `QObject` that supports `publish(topic, payload, sourcePluginId)` → `messagePosted` signal. All plugins receive the same bus instance, enabling loosely-coupled inter-plugin communication.

### Layer 2: Plugins (`Plugin/`)

Only GisServer is currently built and loaded via `QPluginLoader`. Ground and OperationsCtrl source directories remain on disk as inactive legacy code.

| Plugin | ID | Title | Description |
|--------|----|-------|-------------|
| **GisServer** | `com.rtgis.GisServer` | `GisServer` | **Core GIS** — Cesium 3D globe with HTTP server (port 9090), WebSocket server, target/device management, UDP data recording & replay |

`CesiumServer.pro` builds the GisServer plugin DLL for loading by the main application.

Key GisServer components:
- `HttpServer` — Embedded HTTP server (port 9090), serves Cesium static files + REST API for satellite database queries
- `WsServer` — WebSocket server for real-time push to the Cesium frontend
- `TargetManager` — Manages a list of `Target` objects (planes, ships, vehicles, satellites) with orbital mechanics (Kepler propagation) for satellite ground track computation
- `ReplayController` — Replays recorded UDP `.bin` files frame-by-frame at configurable speed (1–5×)
- `UdpRecorder` — Records UDP data to `.bin` files with a 1GB buffer limit
- `DeviceManagerDialog` / `AddDeviceDialog` — UI for managing monitored devices

### Layer 3: Main Application (`Main/`)

`Main` is a **thin shell** that:
1. Loads GisServer from the `plugins/` directory using `QPluginLoader`
2. Reads `Config/IniConfig.ini` to determine whether GisServer is enabled
3. Shows the Cesium situation globe directly in the frameless main window

The main application also serves as the **Cesium static file root** — `CESIUM_ROOT` is defined to point to `Main/`, so `index.html`, Cesium JS, CSS, and the `node_modules/cesium/` directory are served by the GisServer HTTP server.

## Key Protocols & Data Structures

### Binary Wire Protocols (`include/`)

- **`ProtoalStruct.h`** — Legacy target struct (`TargetStruct`, 184 bytes packed) and new protocol struct (`TargetStructNew`, ~208 bytes packed) for platform-to-ground UDP telemetry
- **`SatelliteStruct.h`** — Complete satellite database structure (424 bytes packed) with NORAD ID, Kepler elements, orbital metadata, mission data, constellation info
- **`LoadData.h`** — Comprehensive protocol definitions including:
  - `TotalHead` / `TotalHead2` — Unified packet headers for satellite downlink
  - `PayloadFrame` — Payload data frame
  - `PulseInfo` / `PulseInfoData` — Full pulse descriptor words
  - `RadiationSourceDesc` / `RadiationSourceInfo` / `PanoramaScanData` — Emitter/radiation source data
  - `SingleChannelPacketHeader` / `SingleChannelFrameHeader` — IF (intermediate frequency) data
  - `SpectrumFrameHeader` — Spectrum analysis data
  - `OrbitAttitudeBroadcastData` — Orbit and attitude broadcast (J2000 + WGS84 position/velocity, quaternions)

All structs use `#pragma pack(push, 1)` for binary compatibility.

## External Dependencies

- **Qt 5.12+**: `core`, `widgets`, `charts`, `network`, `concurrent`, `webenginewidgets`, `websockets`
- **Npcap SDK** (`npcapsdk/`): Windows packet capture library, used by SocketManager for raw UDP capture. Required `.lib` and `.dll` files are included in the repo.
- **CesiumJS** (`Main/node_modules/cesium/`): 3D globe rendering engine, bundled in the repo (offline mode — Ion services disabled)

## Plugin Enable/Disable

Plugin loading is controlled by `Main/Config/IniConfig.ini`:
```ini
[PluginConfig]
GisServer=1
```
The key name matches the DLL filename stem (without extension, without `lib` prefix on MinGW). Values: `1`/`true`/`yes`/`on` = enabled; `0`/`false`/`no`/`off` = disabled. Missing entries default to enabled.

## Cesium Frontend

The main GIS interface is `Main/index.html`. It loads CesiumJS in offline mode (Ion services explicitly disabled). The page communicates with the GisServer backend via:
- REST API on the C++ HTTP server (port 9090) for satellite database queries
- WebSocket for real-time target position updates

The Ground-specific `index_parse.html` and `index_radar.html` files remain as inactive legacy assets and are no longer deployed or started by the application.

Frontend JavaScript modules are in `Main/js/`:
- `PlotManager.js` — Cesium entity plotting
- `CesiumPlot.umd.js` — UMD bundle
- `websocket.js` — WebSocket client
- `backendBtn.js` / `rightMenu.js` — UI controls
