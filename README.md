#### ⚙️ HAVOK — End-User Guide & GUI Reference
##### 💥 Internet Connector!

<a target="_self" title="CLICK HERE to ENTER the GATEWAY FREE!" href="https://mercwar.github.io/Constellation/index.html">
  <img
    src="https://raw.githubusercontent.com/mercwar/Robo-Knight-Gallery/refs/heads/main/Version%207/image_d2a07390.png"
    alt="Mercwar Constellation"
    style="width: 100%; height: auto;"
  />
</a>

> **Native 64-bit Windows 3D Starmap & Live Telemetry Client**  
> Pure C & Win32 APIs • Zero External Runtime Bloat • Real-Time HTTP/JSON Node Exploration

![havok](images/hv1.jpg)

**HAVOK** is a native 64-bit Windows desktop client built for real-time 3D starmap visualization, spatial node exploration, and live HTTP/JSON data telemetry. Engineered in pure C and Win32 APIs for maximum speed and minimal resource overhead, HAVOK delivers an immediate, responsive interface with zero external runtime bloat.

---

## System Requirements



| Requirement | Specification |
| :--- | :--- |
| **Operating System** | Windows 10 or Windows 11 (64-bit / x64) |
| **Architecture** | `x86_64` (64-bit) |
| **Privileges** | Administrator elevation required during `setup.exe` installation |
| **Network** | Active internet connection for live HTTPS/JSON endpoint queries |
| **Bundled Runtime DLLs** | Packaged inside `setup.exe` (`libcurl-x64.dll`, `dc2cjson.dll`) |

---

## Download & Install (`setup.exe`)

> **Before running CLI commands:** Replace `"https://github.com"` with the direct release URL to `setup.exe`.

Choose any of the methods below to download and launch **`setup.exe`** on Windows

![havok](images/hv5.jpg)

###### "<i>I am CVBGOD, and I have given it to you<i>!"

## 🚀 First Launch & Installer Setup

📥 **[Download HAVOK Installer](https://github.com/mercwar/HAVOK/raw/refs/heads/main/setup.exe)**

When you run `setup.exe`, the installer performs the following steps:

* 🔐 **Administrator Prompt:** `setup.exe` requests administrator privileges to deploy files cleanly and register shortcuts.
* 📦 **Automatic Extraction:** Unpacks the main executable (`havok.exe`) along with `libcurl-x64.dll` and `dc2cjson.dll` into the target installation folder.
* ▶️ **Launching HAVOK:** Once installation completes, launch `havok.exe` from your **Desktop** shortcut, **Start Menu**, or installation folder.


### Option 1: PowerShell (`irm` — Invoke-RestMethod)
```powershell
irm "https://github.com/mercwar/HAVOK/raw/refs/heads/main/setup.exe" -OutFile "$env:TEMP\setup.exe"; Start-Process "$env:TEMP\setup.exe" -Verb RunAs
```

Option 2: PowerShell (iwr — Invoke-WebRequest)



```PowerShell
iwr -Uri "https://github.com/mercwar/HAVOK/raw/refs/heads/main/setup.exe" -OutFile "$env:TEMP\setup.exe"; Start-Process "$env:TEMP\setup.exe" -Verb RunAs
```

Option 3: Command Prompt (curl.exe — Built into Windows 10/11)



```DOS
curl -L "https://github.com/mercwar/HAVOK/raw/refs/heads/main/setup.exe" -o "%TEMP%\setup.exe" && start "" "%TEMP%\setup.exe"
```

Option 4: Command Prompt (bitsadmin)



```DOS
bitsadmin /transfer "HAVOKSetup" /download /priority high "https://github.com/mercwar/HAVOK/raw/refs/heads/main/setup.exe" "%TEMP%\setup.exe" && start "" "%TEMP%\setup.exe"
```

Option 5: PowerShell (Start-BitsTransfer)



```PowerShell
Start-BitsTransfer -Source "https://github.com/mercwar/HAVOK/raw/refs/heads/main/setup.exe" -Destination "$env:TEMP\setup.exe"; Start-Process "$env:TEMP\setup.exe" -Verb RunAs
```

Option 6: PowerShell (Start-BitsTransfer)

```PowerShell
Start-BitsTransfer -Source "https://github.com/mercwar/HAVOK/raw/refs/heads/main/setup.exe" -Destination "$env:TEMP\setup.exe"; Start-Process "$env:TEMP\setup.exe" -Verb RunAs
```

Option 7: WinZip

```dos
start "" "https://github.com/mercwar/HAVOK/raw/refs/heads/main/setup.exe"
```

Option 8: WinZip

```bath
git clone "https://github.com/mercwar/HAVOK/"
```
... Then run setup.exe


### 🌐 Option 6: Direct Browser Download (Manual)

1. 📥 Download `setup.exe` directly from your web browser.
2. 📂 Open your **Downloads** folder and double-click `setup.exe`.
3. 🛡️ Click **Yes** when prompted by Windows User Account Control (UAC).
4. ⚙️ Follow the on-screen installer steps to extract `havok.exe` and its runtime libraries.

---


---

![havok](images/hv4.jpg)

## 🖥️ GUI Reference

The **HAVOK** interface is organized into five functional zones designed for rapid visual navigation and live data inspection.

### 1. 🪟 Main Application Window
* 🏷️ **Title Bar:** Displays the active application title, version indicator, and standard window controls (*Minimize*, *Maximize*, *Close*).
* 📐 **Responsive Layout:** Resizing the window dynamically scales the 3D starmap canvas and adjusts surrounding panels without distorting node proportions.

### 2. 🌌 3D Starmap Viewport
The centerpiece of **HAVOK** is an interactive 3D spatial projection engine that renders starmap nodes, coordinate axes, and connection vectors in real time.
* 🔵 **Node Rendering:** Displays individual starmap nodes positioned in 3D space (`X`, `Y`, `Z`) with visual state indicators (🟡 *selected*, 🟢 *active*, 🔵 *linked*, or ⚪ *idle*).
* 🔗 **Connection Links:** Renders vector lines between connected nodes so you can trace cluster topology and network paths at a glance.
* 🧭 **Depth & Perspective:** Uses real-time 3D projection math to maintain depth cues as you rotate, pan, and zoom through dense star clusters.

### 3. 🎛️ Control Toolbar & Action Bar
Located along the top/side of the interface for one-click access to core actions:
* 🔄 **Sync / Refresh Data:** Triggers an asynchronous HTTP/HTTPS request via `libcurl` to pull fresh JSON telemetry and update starmap nodes.
* 🎯 **Reset Camera / View:** Immediately snaps the 3D camera back to the default origin, pitch, yaw, and zoom distance.
* 🔍 **Node Search / Filter:** Allows you to locate a specific node by label, identifier, or attribute and center the viewport on it.
* 👁️ **View Mode / Display Toggles:** Switch visual overlays such as node labels, connection lines, or grid guides.

### 4. 📋 Node Inspector & Telemetry Panel
Clicking any node in the 3D viewport populates the Node Inspector with detailed metadata parsed via `dc2cjson`:
* 🆔 **Node Identifier & Label:** Displays the unique ID and human-readable name of the selected node.
* 📍 **3D Coordinates:** Shows exact `X`, `Y`, and `Z` spatial coordinates.
* `{ }` **JSON Payload Viewer:** Displays formatted key-value fields returned from the remote endpoint for that node.
* 🕸️ **Neighbor / Link Summary:** Lists adjacent connected nodes and link states.

### 5. 📊 Status Bar & Diagnostics
Located at the bottom of the main window:
* 🟢 **Connection Status:** Indicates whether the last HTTP/JSON fetch succeeded, is currently syncing, or encountered a network error.
* 🔢 **Node & Link Counter:** Shows the total number of loaded starmap nodes and active connections.
* 🎥 **Camera / Cursor Readout:** Displays current zoom factor, rotation angles, or hovered node ID.

---


![havok](images/hv2.jpg)
## 🎮 Mouse & Keyboard Controls

| Input | Action |
| :--- | :--- |
| 🖱️ **Left-Click** *(on Node)* | Select node and load its details into the Node Inspector |
| 🔄 **Left-Click + Drag** | Orbit / rotate the 3D starmap camera around the focal point |
| ↔️ **Right-Click + Drag** | Pan the camera laterally across the starmap |
| 🔎 **Mouse Wheel Up / Down** | Zoom in and out smoothly |
| 🎯 **Double-Click** *(on Node)* | Focus and center the camera directly on the target node |
| ⌨️ **`R` / Reset Button** | Reset camera angle and zoom to default |
| ⌨️ **`F5` / Sync Button** | Refresh live HTTP/JSON starmap data |
| ⌨️ **`Esc`** | Deselect current node or close active dialog |

---

## 📡 Telemetry JSON Structure & Integration

**HAVOK** fetches JSON feeds over HTTPS using `libcurl-x64.dll` and parses node and link objects using `dc2cjson.dll`. A typical telemetry response models 3D coordinates, node state, custom attributes, and neighbor connections:



```JSON
{
  "cluster": "havok-sector-01",
  "timestamp": "2026-12-04T00:00:00Z",
  "nodes": [
    {
      "id": "node-alpha-01",
      "label": "Relay Alpha",
      "state": "active",
      "pos": { "x": 12.5, "y": -4.0, "z": 28.2 },
      "links": ["node-beta-02", "node-gamma-03"],
      "meta": {
        "latency_ms": 14,
        "region": "us-east"
      }
    }
  ]
}
```

![havok](images/hv3.jpg)

> 💡 **Pro Tip:** Keep endpoint responses compact and flat where possible so `dc2cjson` parses large node counts with minimal latency during **`F5` / Sync / Refresh** cycles.

---

## 📦 Installed Files & Architecture

**HAVOK** keeps its footprint self-contained in a single directory:

| File | Purpose |
| :--- | :--- |
| 🚀 `havok.exe` | Main 64-bit Windows GUI application and 3D starmap engine |
| 🌐 `libcurl-x64.dll` | Native HTTP/HTTPS networking library for live endpoint requests |
| ⚡ `dc2cjson.dll` | Fast JSON parser and serializer for node payloads and telemetry |

---

## 🧹 Uninstallation & Cleanup

1. 🛑 Close `havok.exe` if it is currently running.
2. 🗑️ Remove `havok.exe`, `libcurl-x64.dll`, and `dc2cjson.dll` from your installation directory, along with any **Desktop** or **Start Menu** shortcuts created by `setup.exe`.
3. 📁 *(Optional)* Delete any temporary installer binary at `%TEMP%\setup.exe`.

---

## 🛠️ Troubleshooting & FAQ

### 🛡️ Windows SmartScreen or UAC Prompt Appears
* **🔴 Cause:** `setup.exe` is signed with a self-signed digital certificate (`CN=Mercwar AI`) and requests administrator privileges to install files.
* **🟢 Solution:** Click **More info → Run anyway** (if SmartScreen appears) and click **Yes** on the UAC prompt.

### 🧩 Missing DLL Error (`libcurl-x64.dll` or `dc2cjson.dll` not found)
* **🔴 Cause:** `havok.exe` was moved out of its installation folder without its companion `.dll` files.
* **🟢 Solution:** Keep `havok.exe`, `libcurl-x64.dll`, and `dc2cjson.dll` together in the same folder, or re-run `setup.exe` to restore all runtime files.

### 📡 Starmap Shows No Data After Launch
* **🔴 Cause:** Offline network state or unreachable telemetry endpoint.
* **🟢 Solution:** Verify your internet connection and click **Sync / Refresh** (`F5`) in the toolbar to re-fetch the JSON feed.


Solution: Verify your internet connection and click Sync / Refresh in the toolbar to re-fetch the JSON feed.

#

<p align="left">
  <b>Mercwar AI • Constellation Gateway Uplink • Cyborg Ecosystem</b><br/>
  <sub>Copyright © Mercwar AI. All rights reserved.</sub>
</p>
