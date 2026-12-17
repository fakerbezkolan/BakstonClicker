# Bakston Clicker

A lightweight, native **Windows 10 / 11 (x64)** multi-profile auto clicker and keyboard macro tool written in **C++17** using pure **Win32 API** and **GDI+**.

Designed for minimal system overhead (**~0.1–0.3% CPU** while actively running, **~0%** when idle), zero external runtime dependencies, and clean per-profile control over both mouse and keyboard automation.

<!-- Optional: add a clean screenshot at docs/screenshot.png and uncomment the line below -->
<!-- ![Bakston Clicker Screenshot](docs/screenshot.png) -->

---

## Highlights

- **Single standalone executable** — statically linked C++17 / Win32 binary. No .NET, no Python, no Visual C++ Redistributable, no Electron.
- **Ultra-low CPU usage** — event-driven scheduler, high-resolution waitable timers, on-demand mouse hook, and cached GDI UI rendering keep CPU usage around **0.1–0.3%** during active clicking.
- **Up to 256 independent profiles** — run multiple mouse and keyboard macros simultaneously, even sharing the same trigger hotkey.
- **Any mouse button or keyboard key** — supports Left, Right, Middle, X1, X2 mouse buttons and physical keyboard scan codes as both activation triggers and repeated actions.
- **Live-synced CPS & Interval (ms)** — edit either **CPS** (`0.1 – 10,000`) or **Interval in ms** (`0.1 – 3,600,000 ms`, up to 1 hour) side-by-side with automatic conversion.
- **100% offline & private** — imports Windows system DLLs only, makes zero network calls, and never logs keystrokes.
- **Bilingual UI** — instant English / Polish interface toggle built into the application.

---

## Features

### Activation & Input Control
- **Toggle & Hold modes:** Press once to start/stop (`Toggle`) or repeat only while physically holding the trigger (`Hold`).
- **Interactive capture:** Assign triggers and actions by pressing them directly — no hunting through dropdown menus (`Esc` cancels, `F12` is reserved).
- **Block activation input:** Optionally suppress the physical trigger key/button from reaching the target application while macro output continues normally.
- **Self-trigger protection:** Injected events are flagged so generated clicks/keys never re-activate other profiles — even if a profile uses the same button for both activation and action.
- **Global emergency stop (`F12`):** Immediately stops all active profiles and safely releases any held inputs.
- **Editor focus pause:** Macros automatically pause while Bakston Clicker's main window is focused (configurable in Settings).

### Rate & Timing
- **CPS & Interval (ms):** Enter clicks per second or exact millisecond spacing between action starts (`50 ms` = `20 CPS`, `500 ms` = `2 CPS`, `60000 ms` = 1 action/min).
- **Unlimited mode:** Batched `SendInput` dispatch for maximum throughput supported by Windows and the target app.
- **Random CPS ±% (`0 – 90%`):** Randomizes per-cycle frequency within the configured percentage range.
- **Press duration / Duty cycle (`0 – 90%`):** Controls how long the button stays held down during each cycle (`0%` = instant tap). Multi-profile output locking prevents profiles sharing the same key from releasing it prematurely.

### Advanced Automation
- **Limits & Start delay:** Set an exact click limit (up to `10¹²`), maximum run duration (up to 7 days), or initial start delay (up to 1 hour).
- **Fixed cursor position:** Click at the current pointer location or move to fixed `X, Y` coordinates (supports multi-monitor desktops including negative coordinates, with a **Pick in 3 sec** helper).
- **Foreground application filter:** Restrict any profile to specific executable names (e.g. `notepad.exe; calc.exe`) via manual input or a running-process picker. Macros pause automatically when another window is focused.

### Utilities & Ergonomics
- **Built-in CPS / Input Tester:** Independent top-level window for verifying received mouse/keyboard events and real-time CPS even when editor pause is enabled.
- **System tray & optional autostart:** Minimizes to the tray while keeping macros running; autostart launches minimized (`--tray`) with all macros stopped.
- **Atomic config persistence & backups:** Automatically saves to `%APPDATA%\BakstonClicker\profiles.json` with `.bak` fallback and corrupt-file preservation. Full JSON import/export included.
- **Per-Monitor DPI v2 aware** dark UI.

---

## Quick Start

1. Download `BakstonClicker.exe` from the [Releases]([https://github.com/YOUR_USERNAME/BakstonClicker/releases/latest](https://github.com/fakerbezkolan/BakstonClicker/releases/tag/v1.0)) page and run it (no installation required).
2. Select **Profile 1** or click **+ Add profile**.
3. Click the **01 / ACTIVATION** field and press your desired hotkey or mouse button (default: `F6`).
4. Click **02 / ACTION** (or use quick buttons **Left / Right / Middle**) to pick the repeated input.
5. Set the speed in **03 / RATE** using either **CPS** or **Interval (ms)** — the other field updates automatically.
6. Switch to your target window (or open **CPS tester**) and press your activation hotkey. Press **`F12`** at any time to stop everything.

---

## Performance & Architecture

Bakston Clicker is built directly on Win32 primitives to avoid common CPU traps found in typical auto clickers:

| Component | Implementation |
| :--- | :--- |
| **Scheduler** | Dedicated worker thread sleeping in `WaitForSingleObject(INFINITE)` when idle or paused; wakes only on watched trigger key edges, `F12`, or foreground window events. |
| **Timer precision** | Uses `CreateWaitableTimerExW` with `CREATE_WAITABLE_TIMER_HIGH_RESOLUTION` (avoids changing system-wide timer resolution; falls back to `timeBeginPeriod(1)` only if unavailable). |
| **Input hooks** | `WH_KEYBOARD_LL` runs on a dedicated hook thread. `WH_MOUSE_LL` is installed **on demand** only when a profile uses a mouse trigger or during key capture, and bypasses `WM_MOUSEMOVE` immediately. |
| **Foreground filter** | Event-driven `SetWinEventHook(EVENT_SYSTEM_FOREGROUND)` with lazy executable name lookup only when a profile actually defines an app filter. |
| **UI rendering** | Static layout is cached in an offscreen bitmap; dynamic status updates draw only the clipped status bar using pure GDI (zero GDI+ calls during active clicking), and the UI timer stops completely when minimized or idle. |

---

## Building from Source

### Option 1: One-click build on Windows (Visual Studio 2022 or MinGW-w64)
Run **`build_vs.cmd`** from the repository root. It automatically locates Visual Studio via `vswhere.exe` (or falls back to `g++` on `PATH`) and outputs the binary to `exe\BakstonClicker.exe`.

### Option 2: Visual Studio 2022 IDE
1. Open **`BakstonClicker.sln`**.
2. Select **`Release`** and **`x64`**.
3. Build the solution (`Ctrl+Shift+B`) — output is written to `exe\BakstonClicker.exe`.

### Option 3: Command line (MSVC / MinGW-w64 / Linux cross-compile)
- **Windows (x64 Native Tools Command Prompt or MinGW-w64):**
  ```cmd
  cd source
  build.cmd
  ```
- **Linux cross-compilation (`x86_64-w64-mingw32-g++`):**
  ```bash
  bash source/build-cross.sh
  ```

---

## Testing

### Portable core unit tests (Linux or Windows)
Verifies rate calculations, CPS/interval synchronization, activation state machine (Toggle/Hold), JSON round-tripping, malformed input normalization, app filters, and config migration (51 checks):
```bash
g++ -std=c++17 -O2 -Wall -Wextra -Wno-misleading-indentation -Werror source/tests_core.cpp -o tests_core
./tests_core
```

### Windows Win32 integration self-test
Spawns an isolated receiver window and verifies real `SendInput` keyboard/mouse delivery, intervals, limits, multi-profile concurrency, injected-input isolation, and `F12` emergency stop without modifying saved profiles:
```cmd
BakstonClicker.exe --self-test
```
*(Do not touch the mouse or keyboard while the test runs. Results are written to `bakston-self-test.txt`.)*

---

## Security, Privacy & SmartScreen

- **No network access:** The binary imports standard Windows system libraries only (`USER32`, `GDI32`, `GDIPLUS`, `KERNEL32`, `SHELL32`, `SHLWAPI`, `OLE32`, `ADVAPI32`, `COMCTL32`, `COMDLG32`). See [`docs/PE_IMPORTS.txt`](docs/PE_IMPORTS.txt).
- **Local configuration only:** Settings are stored strictly in `%APPDATA%\BakstonClicker\profiles.json`. No telemetry, analytics, or keystroke logs exist.
- **Windows SmartScreen notice:** Release binaries are currently unsigned, so Windows may display *"Windows protected your PC"* on first launch. You can verify the source code and compile the executable yourself directly from this repository using `build_vs.cmd`.
- **Compatibility:** Input is sent via standard Win32 `SendInput`. Target applications running as Administrator require Bakston Clicker to run with matching privileges to receive input. Always respect the rules and terms of service of any software or game you use it with.

---

## Project Structure

```text
BakstonClicker/
├── BakstonClicker.sln          # Visual Studio 2022 solution
├── build_vs.cmd                # One-click Windows build script
├── LICENSE                     # GNU General Public License
├── source/
│   ├── main.cpp                # Win32 UI, tray, dialogs, CPS tester
│   ├── engine.hpp              # Event-driven macro engine & hooks
│   ├── core.hpp                # Profile data model, rate sync & logic
│   ├── skin.hpp                # Dark theme GDI/GDI+ renderer
│   ├── platform.hpp            # Win32 file I/O, registry, key names
│   ├── json.hpp                # Zero-dependency strict JSON parser
│   ├── storage.hpp             # Config directory & legacy migration
│   ├── selftest.hpp            # Win32 integration test suite (--self-test)
│   ├── tests_core.cpp          # Portable core unit tests
│   ├── resources.rc            # Version info, manifest & embedded icon
│   ├── app.manifest            # Per-Monitor DPI v2 & Common Controls v6
│   ├── bakston.ico / .svg      # Application icon & vector source
│   ├── BakstonClicker.vcxproj  # Visual Studio 2022 project file
│   ├── build.cmd               # MSVC / MinGW CLI build script
│   └── build-cross.sh          # Linux MinGW-w64 cross-compile script
├── docs/                       # Changelog, validation notes & notices
└── .github/workflows/build.yml # CI workflow (core tests + Windows x64 build)
```

---

## License

Released under the [GNU General Public License](LICENSE).
