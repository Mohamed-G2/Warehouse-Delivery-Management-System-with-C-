# Oral Defense Study Guide — Warehouse & Delivery Management System

Use this 5-minute walkthrough to explain the architecture, data structures, Big-O complexities, and exact simulation lifecycle confidently during your defense.

---

## 1. High-Level Architecture (30 Seconds)

- **100% C++17 Core:** Every data structure, OOP entity, event, scheduling decision, KPI formula, and file I/O operation runs purely in C++.
- **Three Modes from One Engine (`Simulator`):**
  1. **Web Dashboard Mode (`--web`):** Embeds a lightweight single-header C++ HTTP server (`include/httplib.h`) serving `web/index.html` at `http://localhost:8080`. Every button (`Next Step`, `Play`, `Run Silent`, `Reset`, `Download output.txt`) calls a C++ REST endpoint (`/api/step`, `/api/run`, etc.). Zero simulation logic lives in JavaScript.
  2. **Console Interactive Mode (`--interactive`):** Prints live queues, inventory, fleet status, and KPIs after every timestep on `Enter`.
  3. **Console Silent Mode (`--silent`):** Executes to completion immediately and writes `output.txt`.
- **Clean Memory Management:** All entities (`Order*`, `Vehicle*`, `Warehouse*`, `InventoryItem*`, `Event*`) are stored as pointers and freed deterministically inside `Simulator::clear()` and `~Simulator()`. Executed `Event*` objects are deleted immediately after `event->execute(*this)`. `Simulator` disables copying to prevent double-free bugs.

---

## 2. OOP Class Design & Responsibilities (1 Minute)

| Class | Files | Responsibility |
| :--- | :--- | :--- |
| **`InventoryItem`** | `InventoryItem.h/.cpp` | Item catalog metadata: `itemID`, `name`, `isPerishable`, `ttl`, `unitWeight`, `unitVolume`, `unitPrice`. |
| **`Order`** | `Order.h/.cpp` | Customer request (`VIP` / `STD`), demand list `vector<pair<int,int>>`, lifecycle status (`Waiting`, `In-Transit`, `Delivered`, `Canceled`, `Unfilled`), and metrics (`RT`, `AT`, `DT`, `FT`, `WT`, `TransitTime`, `AssignedWID`, `AssignedVID`). |
| **`Vehicle`** | `Vehicle.h/.cpp` | Delivery truck (`STD` / `REF`), `speed`, `capacity`, `homeWID`, status (`Available`, `Outbound`, `Returning`, `Maintenance`), `currentOrder`, `eta`, and `busyTimesteps`. Validates capacity & refrigeration via `canCarryOrder()`. |
| **`Warehouse`** | `Warehouse.h/.cpp` | Fulfillment center at `locationNode`. Stores `unordered_map<int,int> inventory` and `queue<Order*> dispatchQueue`. Provides `hasStock()`, `reserveStock()`, and `restock()`. |
| **`Event` (Abstract)** | `Event.h/.cpp` | Polymorphic base class with pure virtual `execute(Simulator& sim) = 0;`. Derived classes: **`ArrivalEvent` (`R`)**, **`RestockEvent` (`S`)**, **`CancelEvent` (`C`)**, **`MaintenanceEvent` (`M`)**, and **`RerouteEvent` (`U`)**. |
| **`Simulator`** | `Simulator.h/.cpp` | Central discrete-event engine: global clock (`currentTime`), Travel-Time Matrix `T[i][j]`, all queues/lists, dynamic VIP prioritization, warehouse-vehicle matching, deadlock guard, KPI calculation, and file I/O. |
| **`ConsoleUI`** | `ConsoleUI.h/.cpp` | Terminal menu, Interactive Mode step renderer, and Silent Mode runner. |
| **`WebServer`** | `WebServer.h/.cpp` | Routes HTTP requests via `httplib.h` to `Simulator` and serializes live state to JSON. |

---

## 3. Data Structures & Big-O Complexity Table (1.5 Minutes)

Let $W$ = warehouses, $V$ = vehicles, $N$ = item types, $K$ = items in an order, $P$ = waiting VIP orders, $S$ = waiting STD orders, $E$ = total events.

| Component | Data Structure | Operations & Time Complexity | Why This Structure? |
| :--- | :--- | :--- | :--- |
| **Event Queue** | `std::queue<Event*>` | Enqueue: $O(1)$<br>Pop next at `TS`: $O(1)$ | Events are sorted chronologically on load, so FIFO order processes events at `TS` in constant time. |
| **VIP Waiting Orders** | `std::priority_queue<VIPQueueEntry>` (Max-Heap) | Push / Pop: $O(\log P)$<br>Dynamic priority rebuild per step: $O(P \log P)$<br>Cancel by ID: $O(P \log P)$ | Always serves the highest-scoring VIP order first. Rebuilding at `TS` guarantees time-dependent scores (`CurrentTime - RT + 1` and `DeadlineUrgency`) stay 100% exact. |
| **Standard Waiting Orders** | `std::queue<Order*>` | Enqueue / Dequeue: $O(1)$<br>Cancel by ID: $O(S)$ | Enforces strict First-Come First-Served (FCFS) fairness for standard orders. |
| **Warehouse Inventory** | `std::unordered_map<int, int>` | Stock lookup: $O(1)$ avg<br>`hasStock` / `reserveStock`: $O(K)$ avg<br>`restock`: $O(1)$ avg | Fast constant-time lookups and updates by `ItemID`, regardless of catalog size $N$. |
| **Warehouse Dispatch Log** | `std::queue<Order*>` | Enqueue / Dequeue: $O(1)$ | Records chronological order dispatches per warehouse. |
| **Vehicles by Status** | 4 × `std::list<Vehicle*>` (`Available`, `Outbound`, `Returning`, `Maintenance`) | Push: $O(1)$<br>Transition between lists: $O(V)$ (small $V$) | Separates active vs. idle vehicles cleanly so each timestep only inspects relevant fleets. |
| **Entity Fast Lookup** | `std::unordered_map<int, T*>` (`orderMap`, `vehicleMap`, `warehouseMap`, `itemMap`) | Lookup by ID: $O(1)$ avg | Makes `CancelEvent(orderID)`, `RestockEvent(wid)`, and `MaintenanceEvent(vid)` instant. |
| **Road Network** | `std::vector<std::vector<int>>` (`T[i][j]`) | Distance lookup: $O(1)$<br>Dynamic `Reroute (U)` update: $O(1)$ | Direct 2D array indexing gives instant travel-time queries and instant live updates. |
| **Delivered Orders** | `std::vector<Order*>` | Append on delivery: $O(1)$ amortized<br>Final sort by `FT`: $O(D \log D)$ | Preserves finish-time ordering for `output.txt` and summary KPIs. |

---

## 4. VIP Priority Formula (30 Seconds)

Implemented in `Simulator::computeVIPPriority(order, ts)`:

$$\text{Priority} = \frac{\alpha \cdot \text{OrderValue}}{\beta \cdot (\text{CurrentTime} - \text{RT} + 1)} + \gamma \cdot \text{DeadlineUrgency} - \delta \cdot \text{SizePenalty}$$

- $\text{DeadlineUrgency} = \max\!\left(0.0,\; \frac{1.0}{\max(1,\; \text{DueBy} - \text{CurrentTime} + 1)}\right)$
- $\text{SizePenalty} = \text{totalLoad}$ (sum of $\text{qty} \times \text{unitWeight}$)
- Default weights (`Simulator.h`): $\alpha = 1.0,\; \beta = 1.0,\; \gamma = 200.0,\; \delta = 2.0$.
- **Why dynamic recomputation matters:** As `CurrentTime` approaches `DueBy`, `DeadlineUrgency` surges toward `1.0` (`+200` bonus), preventing urgent VIP orders from missing their SLA!

---

## 5. Single Timestep Walkthrough (`Simulator::step()`) (1.5 Minutes)

When the clock advances to timestep `TS` (`currentTime++`, starting at `TS = 1`), five strict phases execute in order:

1. **Update Active Vehicles & Maintenance (`updateActiveVehiclesAndMaintenance`):**
   - **Outbound (`eta == TS`):** Mark order `Delivered` (`FT = TS`), append to `deliveredOrders`, compute return travel time from `T[destNode][homeNode]` scaled by vehicle speed, and move vehicle to `Returning`.
   - **Returning (`eta == TS`):** Return vehicle to `homeWID`. If a maintenance event was queued while it was on the road, enter `Maintenance`; otherwise move to `Available`.
   - **Maintenance (`eta == TS`):** Finish service and move vehicle back to `Available`.
2. **Execute Scheduled Events (`executeEventsAtCurrentTime`):**
   - While `eventQueue.front()->timestamp <= TS`, pop the polymorphic `Event*`, call `ev->execute(*this)`, and `delete ev`:
     - `R`: Create `Order*`, compute value/load/perishability from catalog, push to `vipQueue` or `stdQueue`.
     - `S`: Add stock to warehouse `WID`'s `unordered_map`.
     - `C`: If order is still `Waiting`, mark `Canceled` and remove it from `vipQueue` or `stdQueue`.
     - `M`: Put vehicle `VID` into `Maintenance` for `Duration` steps (or queue maintenance if mid-trip).
     - `U`: Update `T[i][j] = NewTime` (and `T[j][i]` if the road network is undirected) in $O(1)$.
3. **Decoupled Order Prioritization & Resource Assignment (`prioritizeAndAssignOrders`):**
   - **VIP First:** Recompute live priority scores for all waiting VIP orders, rebuild the max-heap, and pop highest score first.
   - **STD Second:** Process `stdQueue` in strict FCFS order.
   - **Matching (`tryAssignOrder`):** Scan all warehouses that satisfy `w->hasStock(demand)` and have an `Available` vehicle stationed there that passes:
     1. Capacity check (`order.totalLoad <= vehicle.capacity`)
     2. Refrigeration check (perishable orders require `REF` vehicle)
     3. Perishable TTL check (`transitTime <= minPerishableTTL`)
     - Pick the **nearest warehouse** (minimum `T[warehouseNode][destNode]`), preferring `STD` trucks for non-perishable orders so `REF` trucks stay free for perishables.
     - Reserve stock, record `AT = DT = TS`, `WT = AT - RT`, `TransitTime = ceil(T[i][j] / speed)`, `eta = DT + TransitTime`, move vehicle to `Outbound`.
     - If no match exists right now, leave the order `Waiting` for future restocks or returning trucks.
4. **Metrics Tracking (`trackVehicleMetrics`):**
   - Increment `busyTimesteps` for every vehicle currently `Outbound` or `Returning`.
5. **Termination & Deadlock Guard (`checkTerminationAndDeadlock`):**
   - If `eventQueue` is empty and all vehicles are `Available`:
     - If no waiting orders remain -> sort `deliveredOrders` by `FT` ascending and finish cleanly.
     - If waiting orders still remain -> **Deadlock Guard** triggers! Because no future restocks or vehicle returns will ever occur, those orders are impossible (e.g., permanent stock shortage, oversized load, or TTL violation). Mark them `Unfilled` with an exact diagnostic reason and terminate cleanly instead of looping infinitely.

---

## 6. Likely Professor Questions & Crisp Answers

- **Q: Why didn't you just keep VIP orders in a static `std::priority_queue` without rebuilding?**
  - *A:* Because the VIP formula depends on `CurrentTime` (both `CurrentTime - RT + 1` and `DueBy - CurrentTime + 1`). If we never refreshed priorities, an order whose deadline is 1 timestep away would keep its stale score from when it arrived. Rebuilding the heap once per timestep in $O(P \log P)$ keeps priorities mathematically exact while staying trivial and fast.
- **Q: What happens if a `Maintenance` event arrives while a truck is currently delivering an order?**
  - *A:* Instead of dropping the maintenance event or teleporting a truck mid-delivery, we record `pendingMaintenanceDuration` on the `Vehicle`. The moment it finishes returning to its home warehouse, it transitions straight into `Maintenance` before becoming `Available`.
- **Q: How does your parser handle different matrix sizes or 0-based vs. 1-based input files?**
  - *A:* We auto-detect `W + D` by counting the integers on the first row of the Travel-Time Matrix, and auto-detect 0-based vs. 1-based node and item IDs from the file's warehouse/destination/item indices.
- **Q: How is the GUI connected to C++?**
  - *A:* `WebServer` embeds `httplib.h` (pure C++ Winsock2/POSIX sockets with `select()`). Clicking **Next Step** sends `POST /api/step` to C++, which executes `Simulator::step()` and returns the updated state as JSON. The browser only renders what C++ computes.
