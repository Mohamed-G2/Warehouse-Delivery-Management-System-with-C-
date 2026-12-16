# Warehouse & Delivery Management System (Discrete-Event Simulation)

A 100% C++17 Data Structures & Algorithms discrete-event logistics simulator with:
- **Interactive Web Dashboard** (`http://localhost:8080`) served directly by an embedded single-header C++ HTTP server (`include/httplib.h`).
- **Console Interactive Mode** (step-by-step on `Enter`).
- **Console Silent Mode** (runs to completion and writes `output.txt`).

## Quick Start

### Build
- **Windows (MinGW-w64 `g++`):**
  ```bat
  build.bat
  ```
- **Linux / macOS:**
  ```bash
  make
  ```

### Run
- **Interactive Menu (choose Web, Console Interactive, or Silent Mode):**
  ```bash
  ./warehouse_sim.exe
  ```
- **Launch Web Dashboard directly:**
  ```bash
  ./warehouse_sim.exe --web 8080
  ```
  Then open `http://localhost:8080` in your browser.
- **Run Console Interactive Mode:**
  ```bash
  ./warehouse_sim.exe --interactive samples/sample_full_scenario.txt output.txt
  ```
- **Run Silent Mode:**
  ```bash
  ./warehouse_sim.exe --silent samples/sample_full_scenario.txt output.txt
  ```

## Project Structure
- `include/` — Clean OOP C++ headers (`InventoryItem`, `Order`, `Vehicle`, `Warehouse`, `Event`, `Simulator`, `ConsoleUI`, `httplib.h`, `WebServer`)
- `src/` — C++17 implementations + `main.cpp`
- `web/` — Offline dark-mode logistics dashboard (`index.html`, `styles.css`, `app.js`)
- `samples/` — `sample_basic.txt`, `sample_full_scenario.txt`, `sample_stress.txt`
- `DEFENSE_GUIDE.md` — 5-minute oral defense cheat sheet & Big-O complexity guide
