#ifndef SIMULATOR_H
#define SIMULATOR_H

#include "Event.h"
#include "InventoryItem.h"
#include "Order.h"
#include "Vehicle.h"
#include "Warehouse.h"

#include <list>
#include <queue>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

/**
 * Entry stored inside the VIP std::priority_queue (Max-Heap).
 * Higher priorityScore has higher priority. Ties break by earlier RT, then smaller orderID.
 */
struct VIPQueueEntry {
    Order* order;
    double priorityScore;

    bool operator<(const VIPQueueEntry& other) const {
        const double EPS = 1e-9;
        if (priorityScore < other.priorityScore - EPS) return true;
        if (priorityScore > other.priorityScore + EPS) return false;
        if (order->getRT() != other.order->getRT()) {
            return order->getRT() > other.order->getRT(); // Earlier RT wins
        }
        return order->getOrderID() > other.order->getOrderID(); // Smaller ID wins
    }
};

/**
 * Tracks dynamic road updates (Reroute 'U' events) for UI highlighting & logging.
 */
struct RerouteRecord {
    int timestamp;
    int nodeI;
    int nodeJ;
    int oldTime;
    int newTime;
};

/**
 * Aggregate KPI metrics snapshot.
 */
struct KPIStats {
    int totalOrders = 0;
    int vipOrders = 0;
    int stdOrders = 0;

    int fullCount = 0;
    int partialCount = 0;
    int unfilledCount = 0;
    int canceledCount = 0;
    int inTransitCount = 0;
    int waitingCount = 0;

    double avgWaitingTime = 0.0;
    double avgTransitTime = 0.0;
    double totalRevenue = 0.0;
    int onTimeCount = 0;
    double onTimeRate = 0.0;

    int totalBusyTimesteps = 0;
    double vehicleUtilization = 0.0;
    int totalSimulationTime = 0;
};

/**
 * Simulator
 * ---------
 * Central discrete-event simulation engine.
 * Manages:
 *  - Global clock (currentTime, starting execution at TS = 1)
 *  - Road Network Travel-Time Matrix T[i][j]
 *  - Event Queue (std::queue<Event*>)
 *  - VIP Priority Queue (std::priority_queue<VIPQueueEntry>) & STD FIFO Queue (std::queue<Order*>)
 *  - Warehouses, Item Catalog, and Vehicle Status Lists (Available, Outbound, Returning, Maintenance)
 *  - Delivered / Canceled / Unfilled order lists, KPIs, and File I/O
 */
class Simulator {
public:
    // Configurable VIP Priority Formula constants:
    // Priority = (ALPHA * OrderValue) / (BETA * (CurrentTime - RT + 1))
    //            + GAMMA * DeadlineUrgency - DELTA * SizePenalty
    static constexpr double ALPHA = 1.0;
    static constexpr double BETA  = 1.0;
    static constexpr double GAMMA = 200.0;
    static constexpr double DELTA = 2.0;

    static constexpr int MAX_TIMESTEPS = 100000;

private:
    // Scenario & simulation clock state
    int currentTime;
    bool loaded;
    bool finished;
    bool deadlockTriggered;
    std::string scenarioName;
    std::string rawInputCache; // Stored for instant Reset

    // Network dimensions & matrix
    int numWarehouses;         // W
    int numItemTypes;          // N
    int numVehicles;           // V
    int numDestinations;       // D
    int numNodes;              // W + D
    bool oneBasedNodes;        // Auto-detected from input file
    bool zeroBasedItems;       // Auto-detected from input file
    std::vector<std::vector<int>> travelTimeMatrix; // T[i][j]
    std::vector<RerouteRecord> rerouteHistory;

    // Owned entity pointer collections (freed cleanly in clear()/destructor)
    std::vector<InventoryItem*> itemCatalog;
    std::unordered_map<int, InventoryItem*> itemMap;

    std::vector<Warehouse*> warehouses;
    std::unordered_map<int, Warehouse*> warehouseMap;

    std::vector<Vehicle*> allVehicles;
    std::unordered_map<int, Vehicle*> vehicleMap;

    std::vector<Order*> allOrders;
    std::unordered_map<int, Order*> orderMap;

    // Core simulation data structures (non-owning pointers into owned vectors above, except eventQueue)
    std::queue<Event*> eventQueue;               // Chronological event queue (owns Event*)
    std::priority_queue<VIPQueueEntry> vipQueue; // Dynamic max-heap for VIP orders
    std::queue<Order*> stdQueue;                 // FCFS FIFO queue for Standard orders

    // Vehicles grouped explicitly by status
    std::list<Vehicle*> availableVehicles;
    std::list<Vehicle*> outboundVehicles;
    std::list<Vehicle*> returningVehicles;
    std::list<Vehicle*> maintenanceVehicles;

    // Completed / terminal order lists
    std::vector<Order*> deliveredOrders; // Sorted by FT ascending
    std::vector<Order*> canceledOrders;
    std::vector<Order*> unfilledOrders;

    // Sequence counter & activity logs
    int nextOrderSeq;
    std::vector<std::string> currentStepLogs;
    std::vector<std::string> recentHistoryLogs;

    // Internal helpers
    void initDefaultItemCatalog(int count);
    void logAction(const std::string& msg);
    int computeTransitTime(int fromNode, int toNode, double vehicleSpeed) const;

    // Timestep phases
    void updateActiveVehiclesAndMaintenance();
    void executeEventsAtCurrentTime();
    void prioritizeAndAssignOrders();
    void trackVehicleMetrics();
    void checkTerminationAndDeadlock();

    // Matching & diagnostics
    bool tryAssignOrder(Order* order);
    std::string diagnoseUnfilledReason(const Order* order) const;
    void moveVehicleStatus(Vehicle* v,
                           std::list<Vehicle*>& fromList,
                           std::list<Vehicle*>& toList);

public:
    Simulator();
    ~Simulator();

    // Non-copyable to guarantee safe pointer ownership
    Simulator(const Simulator&) = delete;
    Simulator& operator=(const Simulator&) = delete;

    // Lifecycle & File I/O
    void clear();
    bool loadFromFile(const std::string& filePath, std::string& errorMsg);
    bool loadFromString(const std::string& content, const std::string& name, std::string& errorMsg);
    bool reset(std::string& errorMsg);

    // Simulation execution
    bool step();        // Advances clock by 1 timestep (TS = currentTime + 1). Returns false if already finished.
    void runToEnd();    // Runs all timesteps until completion or deadlock guard.

    // Event handler callbacks invoked by polymorphic Event::execute(*this)
    void handleArrival(int orderID,
                       int destNode,
                       int dueBy,
                       PriorityClass pClass,
                       const std::vector<std::pair<int, int>>& demand);
    void handleRestock(int wid, const std::vector<std::pair<int, int>>& items);
    void handleCancel(int orderID);
    void handleMaintenance(int vid, int duration);
    void handleReroute(int nodeI, int nodeJ, int newTime);

    // VIP Priority formula (public so UI and defense demos can inspect exact live score)
    double computeVIPPriority(const Order* order, int ts) const;

    // Output formatting & export
    std::string generateOutputText() const;
    bool writeOutputFile(const std::string& filePath, std::string& errorMsg) const;

    // KPI computation
    KPIStats computeKPIs() const;

    // Read-only snapshots for ConsoleUI & WebServer
    int getCurrentTime() const { return currentTime; }
    bool isLoaded() const { return loaded; }
    bool isFinished() const { return finished; }
    bool wasDeadlockTriggered() const { return deadlockTriggered; }
    const std::string& getScenarioName() const { return scenarioName; }

    int getNumWarehouses() const { return numWarehouses; }
    int getNumItemTypes() const { return numItemTypes; }
    int getNumVehicles() const { return numVehicles; }
    int getNumDestinations() const { return numDestinations; }
    int getNumNodes() const { return numNodes; }
    bool isOneBasedNodes() const { return oneBasedNodes; }

    const std::vector<std::vector<int>>& getTravelTimeMatrix() const { return travelTimeMatrix; }
    const std::vector<RerouteRecord>& getRerouteHistory() const { return rerouteHistory; }

    const std::vector<InventoryItem*>& getItemCatalog() const { return itemCatalog; }
    const std::vector<Warehouse*>& getWarehouses() const { return warehouses; }
    const std::vector<Vehicle*>& getAllVehicles() const { return allVehicles; }
    const std::vector<Order*>& getAllOrders() const { return allOrders; }

    const std::list<Vehicle*>& getAvailableVehicles() const { return availableVehicles; }
    const std::list<Vehicle*>& getOutboundVehicles() const { return outboundVehicles; }
    const std::list<Vehicle*>& getReturningVehicles() const { return returningVehicles; }
    const std::list<Vehicle*>& getMaintenanceVehicles() const { return maintenanceVehicles; }

    const std::vector<Order*>& getDeliveredOrders() const { return deliveredOrders; }
    const std::vector<Order*>& getCanceledOrders() const { return canceledOrders; }
    const std::vector<Order*>& getUnfilledOrders() const { return unfilledOrders; }

    std::vector<VIPQueueEntry> getVIPQueueSnapshot() const;
    std::vector<Order*> getSTDQueueSnapshot() const;
    std::vector<const Event*> getUpcomingEventsSnapshot(size_t maxCount = 25) const;

    const std::vector<std::string>& getCurrentStepLogs() const { return currentStepLogs; }
    const std::vector<std::string>& getRecentHistoryLogs() const { return recentHistoryLogs; }
    const InventoryItem* getItemByID(int itemID) const;
    const Warehouse* getWarehouseByWID(int wid) const;
};

#endif // SIMULATOR_H
