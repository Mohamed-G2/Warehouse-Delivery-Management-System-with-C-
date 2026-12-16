#include "Simulator.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>

namespace {

std::string trimStr(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string toUpperStr(const std::string& s) {
    std::string out = s;
    std::transform(out.begin(), out.end(), out.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return out;
}

std::string stripInlineComment(const std::string& line) {
    size_t hashPos = line.find('#');
    size_t slashPos = line.find("//");
    size_t cut = std::min(hashPos, slashPos);
    if (cut == std::string::npos) return line;
    return line.substr(0, cut);
}

struct RawVehicleSpec {
    int vid = 0;
    VehicleType type = VehicleType::STD;
    double speed = 1.0;
    double capacity = 10.0;
    bool refrigerated = false;
    int homeWID = 0;
};

struct RawWarehouseSpec {
    int wid = 0;
    std::vector<int> quantities;
};

struct RawEventSpec {
    char type = ' ';
    int ts = 0;
    int orderID = 0;
    int destNode = 0;
    int dueBy = 0;
    PriorityClass pClass = PriorityClass::STD;
    int wid = 0;
    int vid = 0;
    int duration = 0;
    int nodeI = 0;
    int nodeJ = 0;
    int newTime = 0;
    std::vector<std::pair<int, int>> items;
};

struct CustomItemDirective {
    int id = 0;
    std::string name;
    bool perishable = false;
    int ttl = 0;
    double weight = 1.0;
    double price = 10.0;
};

} // namespace

Simulator::Simulator()
    : currentTime(0),
      loaded(false),
      finished(false),
      deadlockTriggered(false),
      numWarehouses(0),
      numItemTypes(0),
      numVehicles(0),
      numDestinations(0),
      numNodes(0),
      oneBasedNodes(false),
      zeroBasedItems(false),
      nextOrderSeq(1) {}

Simulator::~Simulator() {
    clear();
}

void Simulator::clear() {
    // Delete any unexecuted events left in Event Queue
    while (!eventQueue.empty()) {
        delete eventQueue.front();
        eventQueue.pop();
    }

    // Clear non-owning queues and lists
    while (!vipQueue.empty()) vipQueue.pop();
    while (!stdQueue.empty()) stdQueue.pop();

    availableVehicles.clear();
    outboundVehicles.clear();
    returningVehicles.clear();
    maintenanceVehicles.clear();

    deliveredOrders.clear();
    canceledOrders.clear();
    unfilledOrders.clear();

    // Free all owned heap entities
    for (Order* o : allOrders) delete o;
    allOrders.clear();
    orderMap.clear();

    for (Vehicle* v : allVehicles) delete v;
    allVehicles.clear();
    vehicleMap.clear();

    for (Warehouse* w : warehouses) delete w;
    warehouses.clear();
    warehouseMap.clear();

    for (InventoryItem* item : itemCatalog) delete item;
    itemCatalog.clear();
    itemMap.clear();

    travelTimeMatrix.clear();
    rerouteHistory.clear();
    currentStepLogs.clear();
    recentHistoryLogs.clear();

    currentTime = 0;
    loaded = false;
    finished = false;
    deadlockTriggered = false;
    numWarehouses = 0;
    numItemTypes = 0;
    numVehicles = 0;
    numDestinations = 0;
    numNodes = 0;
    oneBasedNodes = false;
    zeroBasedItems = false;
    nextOrderSeq = 1;
}

void Simulator::initDefaultItemCatalog(int count) {
    struct ItemPreset {
        const char* name;
        bool perishable;
        int ttl;
        double weight;
        double price;
    };

    static const ItemPreset PRESETS[] = {
        {"Medical Vaccines", true,  6, 1.0, 120.0},
        {"Fresh Produce",    true,  8, 1.5,  45.0},
        {"Electronics Kit",  false, 0, 2.0, 150.0},
        {"Industrial Tools", false, 0, 2.5,  85.0},
        {"Dairy Pack",       true,  5, 1.5,  35.0},
        {"Dry Groceries",    false, 0, 1.0,  20.0},
        {"Frozen Seafood",   true,  7, 2.0,  95.0},
        {"Office Supplies",  false, 0, 1.0,  30.0}
    };
    const int presetCount = static_cast<int>(sizeof(PRESETS) / sizeof(PRESETS[0]));

    int startID = zeroBasedItems ? 0 : 1;
    for (int i = 0; i < count; ++i) {
        int id = startID + i;
        InventoryItem* item = nullptr;
        if (i < presetCount) {
            const auto& p = PRESETS[i];
            item = new InventoryItem(id, p.name, 0, p.perishable, p.ttl, p.weight, p.weight, p.price);
        } else {
            bool perishable = (id % 3 == 1);
            int ttl = perishable ? (6 + (id % 5)) : 0;
            double weight = 1.0 + static_cast<double>(id % 4) * 0.5;
            double price = 25.0 + static_cast<double>(id % 6) * 20.0;
            item = new InventoryItem(id, "Item #" + std::to_string(id), 0, perishable, ttl, weight, weight, price);
        }
        itemCatalog.push_back(item);
        itemMap[id] = item;
    }
}

void Simulator::logAction(const std::string& msg) {
    std::ostringstream oss;
    oss << "[TS " << currentTime << "] " << msg;
    std::string line = oss.str();
    currentStepLogs.push_back(line);
    recentHistoryLogs.push_back(line);
    if (recentHistoryLogs.size() > 150) {
        recentHistoryLogs.erase(recentHistoryLogs.begin());
    }
}

bool Simulator::loadFromFile(const std::string& filePath, std::string& errorMsg) {
    std::ifstream in(filePath);
    if (!in.is_open()) {
        errorMsg = "Could not open input file: " + filePath;
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();

    // Extract display filename
    size_t slash = filePath.find_last_of("/\\");
    std::string displayName = (slash == std::string::npos) ? filePath : filePath.substr(slash + 1);
    return loadFromString(buffer.str(), displayName, errorMsg);
}

bool Simulator::loadFromString(const std::string& content, const std::string& name, std::string& errorMsg) {
    clear();

    // Collect non-empty content lines and optional #ITEM metadata overrides
    std::vector<std::string> cleanLines;
    std::vector<CustomItemDirective> customItems;

    std::istringstream lineStream(content);
    std::string rawLine;
    while (std::getline(lineStream, rawLine)) {
        if (!rawLine.empty() && rawLine.back() == '\r') {
            rawLine.pop_back();
        }
        std::string trimmed = trimStr(rawLine);
        if (trimmed.empty()) continue;

        // Optional item metadata directive: #ITEM <id> <name_no_spaces> <0|1> <ttl> <weight> <price>
        if (trimmed.rfind("#ITEM ", 0) == 0) {
            std::istringstream diss(trimmed.substr(6));
            CustomItemDirective dir;
            int pFlag = 0;
            if (diss >> dir.id >> dir.name >> pFlag >> dir.ttl >> dir.weight >> dir.price) {
                dir.perishable = (pFlag != 0);
                std::replace(dir.name.begin(), dir.name.end(), '_', ' ');
                customItems.push_back(dir);
            }
            continue;
        }

        std::string noComment = trimStr(stripInlineComment(trimmed));
        if (!noComment.empty()) {
            cleanLines.push_back(noComment);
        }
    }

    if (cleanLines.size() < 2) {
        errorMsg = "Input file is empty or incomplete.";
        return false;
    }

    // 1. Parse Line 1: W N V
    int W = 0, N = 0, V = 0;
    {
        std::istringstream iss(cleanLines[0]);
        if (!(iss >> W >> N >> V) || W <= 0 || N <= 0 || V < 0) {
            errorMsg = "Invalid Line 1 header. Expected: W N V (positive W, N and non-negative V).";
            return false;
        }
    }

    // 2. Auto-detect matrix dimension (W + D) from the first matrix row
    std::vector<int> firstRow;
    {
        std::istringstream iss(cleanLines[1]);
        int val = 0;
        while (iss >> val) {
            firstRow.push_back(val);
        }
    }
    int totalNodes = static_cast<int>(firstRow.size());
    if (totalNodes < W) {
        errorMsg = "Travel-Time Matrix dimension (" + std::to_string(totalNodes) +
                   ") is smaller than W (" + std::to_string(W) + ").";
        return false;
    }
    if (static_cast<int>(cleanLines.size()) < 1 + totalNodes) {
        errorMsg = "Incomplete Travel-Time Matrix. Expected " + std::to_string(totalNodes) + " rows.";
        return false;
    }

    std::vector<std::vector<int>> matrix(totalNodes, std::vector<int>(totalNodes, 0));
    matrix[0] = firstRow;
    for (int r = 1; r < totalNodes; ++r) {
        std::istringstream iss(cleanLines[1 + r]);
        for (int c = 0; c < totalNodes; ++c) {
            if (!(iss >> matrix[r][c])) {
                errorMsg = "Malformed Travel-Time Matrix at row " + std::to_string(r) + ".";
                return false;
            }
        }
    }

    // Build a token stream for all remaining lines after the Travel-Time Matrix.
    // This seamlessly supports both inline and multi-line inventory blocks / event demand pairs.
    std::ostringstream restStream;
    for (size_t i = static_cast<size_t>(1 + totalNodes); i < cleanLines.size(); ++i) {
        restStream << cleanLines[i] << '\n';
    }
    std::istringstream tokens(restStream.str());

    // 3. Parse V vehicles: VID Type Speed Capacity RefrigeratedFlag HomeWID
    std::vector<RawVehicleSpec> rawVehicles;
    rawVehicles.reserve(static_cast<size_t>(V));
    for (int i = 0; i < V; ++i) {
        RawVehicleSpec rv;
        std::string typeToken, refToken;
        if (!(tokens >> rv.vid >> typeToken >> rv.speed >> rv.capacity >> refToken >> rv.homeWID)) {
            errorMsg = "Failed reading vehicle #" + std::to_string(i + 1) +
                       ". Expected: VID Type Speed Capacity RefrigeratedFlag HomeWID";
            return false;
        }
        std::string upperType = toUpperStr(typeToken);
        rv.type = (upperType == "REF" || upperType == "REFRIGERATED") ? VehicleType::REF : VehicleType::STD;
        std::string upperRef = toUpperStr(refToken);
        rv.refrigerated = (upperRef == "1" || upperRef == "TRUE" || upperRef == "YES" || rv.type == VehicleType::REF);
        if (rv.refrigerated) {
            rv.type = VehicleType::REF;
        }
        rawVehicles.push_back(rv);
    }

    // 4. Parse W warehouse inventory blocks: WID followed by q1 q2 ... qN
    std::vector<RawWarehouseSpec> rawWarehouses;
    rawWarehouses.reserve(static_cast<size_t>(W));
    for (int w = 0; w < W; ++w) {
        RawWarehouseSpec rw;
        if (!(tokens >> rw.wid)) {
            errorMsg = "Failed reading warehouse block #" + std::to_string(w + 1) + ".";
            return false;
        }
        rw.quantities.resize(static_cast<size_t>(N), 0);
        for (int k = 0; k < N; ++k) {
            if (!(tokens >> rw.quantities[static_cast<size_t>(k)])) {
                errorMsg = "Failed reading inventory quantities for warehouse WID=" + std::to_string(rw.wid) + ".";
                return false;
            }
        }
        rawWarehouses.push_back(rw);
    }

    // 5. Parse M events
    int M = 0;
    if (!(tokens >> M) || M < 0) {
        errorMsg = "Failed reading event count M.";
        return false;
    }

    std::vector<RawEventSpec> rawEvents;
    rawEvents.reserve(static_cast<size_t>(M));
    bool sawZeroNode = false;
    bool sawMaxNode = false;
    bool sawItemZero = false;
    bool sawItemN = false;
    int minDestNode = std::numeric_limits<int>::max();

    for (int e = 0; e < M; ++e) {
        std::string evCode;
        if (!(tokens >> evCode)) {
            errorMsg = "Unexpected end of file while reading event #" + std::to_string(e + 1) + " of " + std::to_string(M) + ".";
            return false;
        }
        char code = static_cast<char>(std::toupper(static_cast<unsigned char>(evCode[0])));
        RawEventSpec re;
        re.type = code;

        if (code == 'R') {
            std::string classToken;
            int K = 0;
            if (!(tokens >> re.ts >> re.orderID >> re.destNode >> re.dueBy >> classToken >> K)) {
                errorMsg = "Malformed ArrivalEvent (R) at event #" + std::to_string(e + 1) + ".";
                return false;
            }
            std::string upperCls = toUpperStr(classToken);
            re.pClass = (upperCls == "VIP" || upperCls == "V") ? PriorityClass::VIP : PriorityClass::STD;

            if (re.destNode == 0) sawZeroNode = true;
            if (re.destNode == totalNodes) sawMaxNode = true;
            minDestNode = std::min(minDestNode, re.destNode);

            for (int k = 0; k < K; ++k) {
                int itemID = 0, qty = 0;
                if (!(tokens >> itemID >> qty)) {
                    errorMsg = "Malformed item line in ArrivalEvent Order #" + std::to_string(re.orderID) + ".";
                    return false;
                }
                if (itemID == 0) sawItemZero = true;
                if (itemID == N) sawItemN = true;
                re.items.emplace_back(itemID, qty);
            }
        } else if (code == 'S') {
            int K = 0;
            if (!(tokens >> re.ts >> re.wid >> K)) {
                errorMsg = "Malformed RestockEvent (S) at event #" + std::to_string(e + 1) + ".";
                return false;
            }
            for (int k = 0; k < K; ++k) {
                int itemID = 0, qtyDelta = 0;
                if (!(tokens >> itemID >> qtyDelta)) {
                    errorMsg = "Malformed item line in RestockEvent at TS=" + std::to_string(re.ts) + ".";
                    return false;
                }
                if (itemID == 0) sawItemZero = true;
                if (itemID == N) sawItemN = true;
                re.items.emplace_back(itemID, qtyDelta);
            }
        } else if (code == 'C') {
            if (!(tokens >> re.ts >> re.orderID)) {
                errorMsg = "Malformed CancelEvent (C) at event #" + std::to_string(e + 1) + ".";
                return false;
            }
        } else if (code == 'M') {
            if (!(tokens >> re.ts >> re.vid >> re.duration)) {
                errorMsg = "Malformed MaintenanceEvent (M) at event #" + std::to_string(e + 1) + ".";
                return false;
            }
        } else if (code == 'U') {
            if (!(tokens >> re.ts >> re.nodeI >> re.nodeJ >> re.newTime)) {
                errorMsg = "Malformed RerouteEvent (U) at event #" + std::to_string(e + 1) + ".";
                return false;
            }
            if (re.nodeI == 0 || re.nodeJ == 0) sawZeroNode = true;
            if (re.nodeI == totalNodes || re.nodeJ == totalNodes) sawMaxNode = true;
        } else {
            errorMsg = "Unknown event type '" + evCode + "' at event #" + std::to_string(e + 1) + ".";
            return false;
        }

        rawEvents.push_back(std::move(re));
    }

    // Auto-detect 0-based vs 1-based node and item conventions
    int minWID = std::numeric_limits<int>::max();
    for (const auto& rw : rawWarehouses) {
        minWID = std::min(minWID, rw.wid);
    }
    oneBasedNodes = (!sawZeroNode) && (sawMaxNode || (minWID == 1 && minDestNode != std::numeric_limits<int>::max() && minDestNode >= W + 1));
    zeroBasedItems = (sawItemZero && !sawItemN);

    // Populate Simulator state
    numWarehouses = W;
    numItemTypes = N;
    numVehicles = V;
    numNodes = totalNodes;
    numDestinations = totalNodes - W;
    travelTimeMatrix = std::move(matrix);

    initDefaultItemCatalog(N);
    for (const auto& dir : customItems) {
        auto it = itemMap.find(dir.id);
        if (it != itemMap.end()) {
            InventoryItem* old = it->second;
            *old = InventoryItem(dir.id, dir.name, 0, dir.perishable, dir.ttl, dir.weight, dir.weight, dir.price);
        }
    }

    // Instantiate Warehouses
    int itemStartID = zeroBasedItems ? 0 : 1;
    for (int idx = 0; idx < W; ++idx) {
        const auto& rw = rawWarehouses[static_cast<size_t>(idx)];
        int locNode = idx;
        if (!oneBasedNodes && rw.wid >= 0 && rw.wid < W) {
            locNode = rw.wid;
        } else if (oneBasedNodes && rw.wid >= 1 && rw.wid <= W) {
            locNode = rw.wid - 1;
        }
        Warehouse* wh = new Warehouse(rw.wid, locNode);
        for (int k = 0; k < N; ++k) {
            wh->setStock(itemStartID + k, rw.quantities[static_cast<size_t>(k)]);
        }
        warehouses.push_back(wh);
        warehouseMap[rw.wid] = wh;
    }

    // Instantiate Vehicles
    for (const auto& rv : rawVehicles) {
        Vehicle* v = new Vehicle(rv.vid, rv.type, rv.speed, rv.capacity, rv.refrigerated, rv.homeWID);
        int homeNode = 0;
        auto wit = warehouseMap.find(rv.homeWID);
        if (wit != warehouseMap.end()) {
            homeNode = wit->second->getLocationNode();
        }
        v->completeReturnToBase(homeNode);
        allVehicles.push_back(v);
        vehicleMap[rv.vid] = v;
        availableVehicles.push_back(v);
    }

    // Instantiate polymorphic Event objects and sort chronologically (stable)
    std::vector<Event*> parsedEvents;
    parsedEvents.reserve(rawEvents.size());
    for (const auto& re : rawEvents) {
        if (re.type == 'R') {
            int destIdx = oneBasedNodes ? (re.destNode - 1) : re.destNode;
            if (destIdx < 0 || destIdx >= numNodes) {
                destIdx = std::max(0, std::min(numNodes - 1, destIdx));
            }
            parsedEvents.push_back(new ArrivalEvent(re.ts, re.orderID, destIdx, re.dueBy, re.pClass, re.items));
        } else if (re.type == 'S') {
            parsedEvents.push_back(new RestockEvent(re.ts, re.wid, re.items));
        } else if (re.type == 'C') {
            parsedEvents.push_back(new CancelEvent(re.ts, re.orderID));
        } else if (re.type == 'M') {
            parsedEvents.push_back(new MaintenanceEvent(re.ts, re.vid, re.duration));
        } else if (re.type == 'U') {
            int iIdx = oneBasedNodes ? (re.nodeI - 1) : re.nodeI;
            int jIdx = oneBasedNodes ? (re.nodeJ - 1) : re.nodeJ;
            parsedEvents.push_back(new RerouteEvent(re.ts, iIdx, jIdx, re.newTime));
        }
    }

    std::stable_sort(parsedEvents.begin(), parsedEvents.end(),
                     [](const Event* a, const Event* b) {
                         return a->getTimestamp() < b->getTimestamp();
                     });
    for (Event* ev : parsedEvents) {
        eventQueue.push(ev);
    }

    rawInputCache = content;
    scenarioName = name;
    loaded = true;
    finished = (eventQueue.empty());

    logAction("Loaded scenario '" + scenarioName + "' (" +
              std::to_string(W) + " warehouses, " +
              std::to_string(numDestinations) + " destinations, " +
              std::to_string(N) + " item types, " +
              std::to_string(V) + " vehicles, " +
              std::to_string(M) + " events).");
    return true;
}

bool Simulator::reset(std::string& errorMsg) {
    if (rawInputCache.empty()) {
        errorMsg = "No scenario loaded to reset.";
        return false;
    }
    std::string cachedContent = rawInputCache;
    std::string cachedName = scenarioName;
    return loadFromString(cachedContent, cachedName, errorMsg);
}

int Simulator::computeTransitTime(int fromNode, int toNode, double vehicleSpeed) const {
    if (fromNode < 0 || fromNode >= numNodes || toNode < 0 || toNode >= numNodes) {
        return -1;
    }
    int baseTime = travelTimeMatrix[static_cast<size_t>(fromNode)][static_cast<size_t>(toNode)];
    if (baseTime < 0) {
        return -1; // Road unavailable
    }
    double effectiveSpeed = (vehicleSpeed > 1.0) ? vehicleSpeed : 1.0;
    int scaled = static_cast<int>(std::ceil(static_cast<double>(baseTime) / effectiveSpeed));
    return std::max(1, scaled);
}

double Simulator::computeVIPPriority(const Order* order, int ts) const {
    if (!order) return 0.0;
    int effectiveTS = std::max(ts, order->getRT());
    double waitDenom = BETA * static_cast<double>(effectiveTS - order->getRT() + 1);
    double valueTerm = (ALPHA * order->getOrderValue()) / waitDenom;

    int timeRemaining = std::max(1, order->getDueBy() - effectiveTS + 1);
    double deadlineUrgency = std::max(0.0, 1.0 / static_cast<double>(timeRemaining));

    double sizePenalty = order->getTotalLoad();
    return valueTerm + (GAMMA * deadlineUrgency) - (DELTA * sizePenalty);
}

void Simulator::moveVehicleStatus(Vehicle* v,
                                  std::list<Vehicle*>& fromList,
                                  std::list<Vehicle*>& toList) {
    fromList.remove(v);
    toList.push_back(v);
}

// =========================================================================
// Discrete-Event Timestep Loop (Rules 1 - 5)
// =========================================================================

bool Simulator::step() {
    if (!loaded || finished) {
        return false;
    }

    currentStepLogs.clear();
    ++currentTime; // Clock begins execution at TS = 1

    // 1. Update Active Vehicles & Maintenance
    updateActiveVehiclesAndMaintenance();

    // 2. Execute Scheduled Events at TS
    executeEventsAtCurrentTime();

    // 3. Decoupled Order Prioritization & Resource Assignment
    prioritizeAndAssignOrders();

    // 4. Metrics Tracking (busyTimesteps for Outbound & Returning vehicles)
    trackVehicleMetrics();

    // 5. Clean Termination & Deadlock Guard
    checkTerminationAndDeadlock();

    return true;
}

void Simulator::runToEnd() {
    if (!loaded) return;
    while (!finished && currentTime < MAX_TIMESTEPS) {
        step();
    }
}

void Simulator::updateActiveVehiclesAndMaintenance() {
    // 1a. Outbound vehicles arriving at destination (eta == currentTime)
    std::vector<Vehicle*> completedOutbound;
    for (Vehicle* v : outboundVehicles) {
        if (v->getETA() == currentTime) {
            completedOutbound.push_back(v);
        }
    }
    for (Vehicle* v : completedOutbound) {
        Order* ord = v->getCurrentOrder();
        int destNode = v->getToNode();
        if (ord) {
            ord->markDelivered(currentTime);
            deliveredOrders.push_back(ord);
            destNode = ord->getDestNode();
        }

        int homeNode = 0;
        auto wit = warehouseMap.find(v->getHomeWID());
        if (wit != warehouseMap.end()) {
            homeNode = wit->second->getLocationNode();
        }

        int returnTransit = computeTransitTime(destNode, homeNode, v->getSpeed());
        if (returnTransit < 1) returnTransit = 1;

        v->startReturnTrip(currentTime, returnTransit, destNode, homeNode);
        moveVehicleStatus(v, outboundVehicles, returningVehicles);

        if (ord) {
            std::ostringstream oss;
            oss << "DELIVERED Order #" << ord->getOrderID()
                << " (" << ord->getPriorityString() << ")"
                << " by V" << v->getVID()
                << " at N" << destNode
                << " [FT=" << currentTime << ", Due=" << ord->getDueBy()
                << (ord->isOnTime() ? ", ON-TIME" : ", LATE") << "]. "
                << "V" << v->getVID() << " returning to W" << v->getHomeWID()
                << " (ETA=" << v->getETA() << ").";
            logAction(oss.str());
        }
    }

    // 1b. Returning vehicles arriving back at Home Warehouse (eta == currentTime)
    std::vector<Vehicle*> completedReturning;
    for (Vehicle* v : returningVehicles) {
        if (v->getETA() == currentTime) {
            completedReturning.push_back(v);
        }
    }
    for (Vehicle* v : completedReturning) {
        int homeNode = 0;
        auto wit = warehouseMap.find(v->getHomeWID());
        if (wit != warehouseMap.end()) {
            homeNode = wit->second->getLocationNode();
        }

        int pendingMaint = v->consumePendingMaintenance();
        if (pendingMaint > 0) {
            v->startMaintenance(currentTime, pendingMaint, homeNode);
            moveVehicleStatus(v, returningVehicles, maintenanceVehicles);
            logAction("V" + std::to_string(v->getVID()) + " returned to W" +
                      std::to_string(v->getHomeWID()) + " and entered queued Maintenance until TS=" +
                      std::to_string(v->getETA()) + ".");
        } else {
            v->completeReturnToBase(homeNode);
            moveVehicleStatus(v, returningVehicles, availableVehicles);
            logAction("V" + std::to_string(v->getVID()) + " returned to W" +
                      std::to_string(v->getHomeWID()) + " -> Available.");
        }
    }

    // 1c. Maintenance vehicles finishing service (eta == currentTime)
    std::vector<Vehicle*> completedMaintenance;
    for (Vehicle* v : maintenanceVehicles) {
        if (v->getETA() == currentTime) {
            completedMaintenance.push_back(v);
        }
    }
    for (Vehicle* v : completedMaintenance) {
        int homeNode = 0;
        auto wit = warehouseMap.find(v->getHomeWID());
        if (wit != warehouseMap.end()) {
            homeNode = wit->second->getLocationNode();
        }
        v->completeMaintenance(homeNode);
        moveVehicleStatus(v, maintenanceVehicles, availableVehicles);
        logAction("V" + std::to_string(v->getVID()) + " finished Maintenance -> Available at W" +
                  std::to_string(v->getHomeWID()) + ".");
    }
}

void Simulator::executeEventsAtCurrentTime() {
    while (!eventQueue.empty() && eventQueue.front()->getTimestamp() <= currentTime) {
        Event* ev = eventQueue.front();
        eventQueue.pop();
        ev->execute(*this);
        delete ev;
    }
}

void Simulator::prioritizeAndAssignOrders() {
    // 3a. Recompute dynamic VIP priority scores using currentTime & rebuild Max-Heap
    std::vector<Order*> vipOrdersList;
    while (!vipQueue.empty()) {
        Order* ord = vipQueue.top().order;
        vipQueue.pop();
        if (ord && ord->getStatus() == OrderStatus::Waiting) {
            vipOrdersList.push_back(ord);
        }
    }
    for (Order* ord : vipOrdersList) {
        double score = computeVIPPriority(ord, currentTime);
        vipQueue.push({ord, score});
    }

    // Serve VIP orders in strict descending priority score order
    std::vector<VIPQueueEntry> stillWaitingVIP;
    while (!vipQueue.empty()) {
        VIPQueueEntry entry = vipQueue.top();
        vipQueue.pop();
        if (!tryAssignOrder(entry.order)) {
            stillWaitingVIP.push_back(entry);
        }
    }
    for (const auto& entry : stillWaitingVIP) {
        vipQueue.push(entry);
    }

    // 3b. Serve Standard orders in strict FCFS order
    size_t stdCount = stdQueue.size();
    for (size_t i = 0; i < stdCount; ++i) {
        Order* ord = stdQueue.front();
        stdQueue.pop();
        if (!ord || ord->getStatus() != OrderStatus::Waiting) {
            continue;
        }
        if (!tryAssignOrder(ord)) {
            stdQueue.push(ord);
        }
    }
}

bool Simulator::tryAssignOrder(Order* order) {
    if (!order) return false;

    Warehouse* bestWarehouse = nullptr;
    Vehicle* bestVehicle = nullptr;
    int bestBaseDistance = std::numeric_limits<int>::max();
    int bestTransitTime = std::numeric_limits<int>::max();
    int bestRefPenalty = std::numeric_limits<int>::max();

    for (Warehouse* w : warehouses) {
        // Check O(1)-per-item stock availability
        if (!w->hasStock(order->getDemand())) {
            continue;
        }

        int wNode = w->getLocationNode();
        int destNode = order->getDestNode();
        if (wNode < 0 || wNode >= numNodes || destNode < 0 || destNode >= numNodes) {
            continue;
        }
        int baseDist = travelTimeMatrix[static_cast<size_t>(wNode)][static_cast<size_t>(destNode)];
        if (baseDist < 0) {
            continue; // No valid route
        }

        // Find the best compatible Available vehicle stationed at this warehouse
        for (Vehicle* v : availableVehicles) {
            if (v->getHomeWID() != w->getWID()) {
                continue;
            }
            if (!v->canCarryOrder(order)) {
                continue;
            }

            int transit = computeTransitTime(wNode, destNode, v->getSpeed());
            if (transit < 1) {
                continue;
            }

            // Respect perishable TTL constraint
            if (order->getRequiresRefrigeration() &&
                order->getMinPerishableTTL() > 0 &&
                transit > order->getMinPerishableTTL()) {
                continue;
            }

            // Tie-breaker: preserve REF trucks for perishables when STD trucks are available
            int refPenalty = (!order->getRequiresRefrigeration() && v->getIsRefrigerated()) ? 1 : 0;

            bool better = false;
            if (!bestWarehouse) {
                better = true;
            } else if (baseDist < bestBaseDistance) {
                better = true;
            } else if (baseDist == bestBaseDistance) {
                if (refPenalty < bestRefPenalty) {
                    better = true;
                } else if (refPenalty == bestRefPenalty) {
                    if (transit < bestTransitTime) {
                        better = true;
                    } else if (transit == bestTransitTime) {
                        if (w->getWID() < bestWarehouse->getWID()) {
                            better = true;
                        } else if (w->getWID() == bestWarehouse->getWID() && v->getVID() < bestVehicle->getVID()) {
                            better = true;
                        }
                    }
                }
            }

            if (better) {
                bestWarehouse = w;
                bestVehicle = v;
                bestBaseDistance = baseDist;
                bestTransitTime = transit;
                bestRefPenalty = refPenalty;
            }
        }
    }

    if (!bestWarehouse || !bestVehicle) {
        return false; // Keep order Waiting until stock or compatible vehicle is freed
    }

    // Reserve inventory & dispatch
    bestWarehouse->reserveStock(order->getDemand());
    bestWarehouse->enqueueDispatch(order);

    order->markAssignedAndDispatched(currentTime, bestWarehouse->getWID(), bestVehicle->getVID(), bestTransitTime);
    bestVehicle->dispatchOrder(order, currentTime, bestTransitTime, bestWarehouse->getLocationNode(), order->getDestNode());
    moveVehicleStatus(bestVehicle, availableVehicles, outboundVehicles);

    std::ostringstream oss;
    oss << "DISPATCHED Order #" << order->getOrderID()
        << " (" << order->getPriorityString()
        << (order->getRequiresRefrigeration() ? ", PERISHABLE" : "")
        << ") from W" << bestWarehouse->getWID()
        << " via V" << bestVehicle->getVID()
        << " (" << bestVehicle->getTypeString() << ")"
        << " -> N" << order->getDestNode()
        << " [WT=" << order->getWT()
        << ", Transit=" << bestTransitTime
        << ", ETA=" << bestVehicle->getETA() << "].";
    logAction(oss.str());
    return true;
}

void Simulator::trackVehicleMetrics() {
    for (Vehicle* v : outboundVehicles) {
        v->incrementBusyTimesteps();
    }
    for (Vehicle* v : returningVehicles) {
        v->incrementBusyTimesteps();
    }
}

std::string Simulator::diagnoseUnfilledReason(const Order* order) const {
    if (!order) return "Unknown";

    bool anyWarehouseHasStock = false;
    bool anyCompatibleVehicle = false;
    bool anyValidTTL = false;

    for (Warehouse* w : warehouses) {
        if (!w->hasStock(order->getDemand())) continue;
        anyWarehouseHasStock = true;

        for (Vehicle* v : allVehicles) {
            if (v->getHomeWID() != w->getWID()) continue;
            if (!v->canCarryOrder(order)) continue;
            anyCompatibleVehicle = true;

            int transit = computeTransitTime(w->getLocationNode(), order->getDestNode(), v->getSpeed());
            if (transit >= 1 &&
                (!order->getRequiresRefrigeration() ||
                 order->getMinPerishableTTL() <= 0 ||
                 transit <= order->getMinPerishableTTL())) {
                anyValidTTL = true;
            }
        }
    }

    if (!anyWarehouseHasStock) {
        return "Insufficient warehouse inventory";
    }
    if (!anyCompatibleVehicle) {
        if (order->getRequiresRefrigeration()) {
            return "No compatible REF vehicle with sufficient capacity at stocked warehouse";
        }
        return "Order load exceeds vehicle capacity at stocked warehouse";
    }
    if (!anyValidTTL) {
        return "Perishable TTL exceeded by shortest route transit time";
    }
    return "Resources permanently unavailable";
}

void Simulator::checkTerminationAndDeadlock() {
    bool noActiveVehicles = outboundVehicles.empty() &&
                            returningVehicles.empty() &&
                            maintenanceVehicles.empty();

    if (eventQueue.empty() && noActiveVehicles) {
        if (vipQueue.empty() && stdQueue.empty()) {
            finished = true;
            std::sort(deliveredOrders.begin(), deliveredOrders.end(),
                      [](const Order* a, const Order* b) {
                          if (a->getFT() != b->getFT()) return a->getFT() < b->getFT();
                          return a->getOrderID() < b->getOrderID();
                      });
            logAction("Simulation completed cleanly at TS=" + std::to_string(currentTime) + ".");
            return;
        }

        // Deadlock Safeguard: no more future events and all vehicles are Available,
        // yet waiting orders could not be fulfilled during Step 3.
        deadlockTriggered = true;
        logAction("DEADLOCK GUARD triggered: Event Queue empty & all vehicles Available, marking impossible waiting orders Unfilled.");

        while (!vipQueue.empty()) {
            Order* ord = vipQueue.top().order;
            vipQueue.pop();
            if (ord && ord->getStatus() == OrderStatus::Waiting) {
                std::string reason = diagnoseUnfilledReason(ord);
                ord->markUnfilled(reason);
                unfilledOrders.push_back(ord);
                logAction("UNFILLED VIP Order #" + std::to_string(ord->getOrderID()) + " (" + reason + ").");
            }
        }

        while (!stdQueue.empty()) {
            Order* ord = stdQueue.front();
            stdQueue.pop();
            if (ord && ord->getStatus() == OrderStatus::Waiting) {
                std::string reason = diagnoseUnfilledReason(ord);
                ord->markUnfilled(reason);
                unfilledOrders.push_back(ord);
                logAction("UNFILLED STD Order #" + std::to_string(ord->getOrderID()) + " (" + reason + ").");
            }
        }

        std::sort(deliveredOrders.begin(), deliveredOrders.end(),
                  [](const Order* a, const Order* b) {
                      if (a->getFT() != b->getFT()) return a->getFT() < b->getFT();
                      return a->getOrderID() < b->getOrderID();
                  });
        finished = true;
        return;
    }

    if (currentTime >= MAX_TIMESTEPS) {
        finished = true;
        logAction("Safety timestep limit (" + std::to_string(MAX_TIMESTEPS) + ") reached.");
    }
}

// =========================================================================
// Event Handlers (called by polymorphic Event::execute)
// =========================================================================

void Simulator::handleArrival(int orderID,
                              int destNode,
                              int dueBy,
                              PriorityClass pClass,
                              const std::vector<std::pair<int, int>>& demand) {
    Order* ord = new Order(orderID, currentTime, dueBy, pClass, destNode, demand, nextOrderSeq++);

    // Compute value, load, quantity, and refrigeration/TTL metadata from item catalog
    double totalValue = 0.0;
    double totalLoad = 0.0;
    int totalQty = 0;
    bool needsRef = false;
    int minTTL = -1;

    for (const auto& line : demand) {
        int itemID = line.first;
        int qty = line.second;
        if (qty <= 0) continue;
        totalQty += qty;

        const InventoryItem* meta = getItemByID(itemID);
        if (meta) {
            totalValue += static_cast<double>(qty) * meta->getUnitPrice();
            totalLoad += static_cast<double>(qty) * meta->getUnitWeight();
            if (meta->getIsPerishable()) {
                needsRef = true;
                if (minTTL < 0 || meta->getTTL() < minTTL) {
                    minTTL = meta->getTTL();
                }
            }
        } else {
            totalValue += static_cast<double>(qty) * 25.0;
            totalLoad += static_cast<double>(qty) * 1.0;
        }
    }

    ord->setCatalogMetrics(totalValue, totalLoad, totalQty, needsRef, minTTL);
    allOrders.push_back(ord);
    orderMap[orderID] = ord;

    if (pClass == PriorityClass::VIP) {
        double score = computeVIPPriority(ord, currentTime);
        vipQueue.push({ord, score});
    } else {
        stdQueue.push(ord);
    }

    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2);
    oss << "ARRIVAL Order #" << orderID
        << " (" << ord->getPriorityString() << ")"
        << " -> Dest N" << destNode
        << ", Due=" << dueBy
        << ", Load=" << totalLoad
        << ", Value=$" << totalValue
        << (needsRef ? (" [REF required, TTL=" + std::to_string(minTTL) + "]") : "")
        << ".";
    logAction(oss.str());
}

void Simulator::handleRestock(int wid, const std::vector<std::pair<int, int>>& items) {
    auto it = warehouseMap.find(wid);
    if (it == warehouseMap.end()) {
        logAction("RESTOCK ignored: unknown Warehouse W" + std::to_string(wid) + ".");
        return;
    }

    Warehouse* wh = it->second;
    std::ostringstream oss;
    oss << "RESTOCK W" << wid << ": ";
    for (size_t i = 0; i < items.size(); ++i) {
        int itemID = items[i].first;
        int delta = items[i].second;
        wh->restock(itemID, delta);
        if (i > 0) oss << ", ";
        oss << "Item#" << itemID << " (+" << delta << " -> " << wh->getStock(itemID) << ")";
    }
    oss << ".";
    logAction(oss.str());
}

void Simulator::handleCancel(int orderID) {
    auto it = orderMap.find(orderID);
    if (it == orderMap.end()) {
        logAction("CANCEL ignored: Order #" + std::to_string(orderID) + " not found.");
        return;
    }

    Order* ord = it->second;
    if (ord->getStatus() != OrderStatus::Waiting) {
        logAction("CANCEL ignored: Order #" + std::to_string(orderID) +
                  " is already " + ord->getStatusString() + ".");
        return;
    }

    ord->markCanceled();
    canceledOrders.push_back(ord);

    // Remove from VIP Priority Queue or STD FIFO Queue
    if (ord->getPriorityClass() == PriorityClass::VIP) {
        std::vector<VIPQueueEntry> keep;
        while (!vipQueue.empty()) {
            VIPQueueEntry e = vipQueue.top();
            vipQueue.pop();
            if (e.order->getOrderID() != orderID) {
                keep.push_back(e);
            }
        }
        for (const auto& e : keep) {
            vipQueue.push(e);
        }
    } else {
        std::queue<Order*> keep;
        while (!stdQueue.empty()) {
            Order* o = stdQueue.front();
            stdQueue.pop();
            if (o->getOrderID() != orderID) {
                keep.push(o);
            }
        }
        stdQueue = std::move(keep);
    }

    logAction("CANCELED waiting Order #" + std::to_string(orderID) +
              " (" + ord->getPriorityString() + ").");
}

void Simulator::handleMaintenance(int vid, int duration) {
    auto it = vehicleMap.find(vid);
    if (it == vehicleMap.end()) {
        logAction("MAINTENANCE ignored: Vehicle V" + std::to_string(vid) + " not found.");
        return;
    }

    Vehicle* v = it->second;
    int homeNode = 0;
    auto wit = warehouseMap.find(v->getHomeWID());
    if (wit != warehouseMap.end()) {
        homeNode = wit->second->getLocationNode();
    }

    if (v->getStatus() == VehicleStatus::Available) {
        v->startMaintenance(currentTime, duration, homeNode);
        moveVehicleStatus(v, availableVehicles, maintenanceVehicles);
        logAction("MAINTENANCE V" + std::to_string(vid) + " for " + std::to_string(duration) +
                  " TS (until TS=" + std::to_string(v->getETA()) + ").");
    } else if (v->getStatus() == VehicleStatus::Maintenance) {
        int remaining = std::max(0, v->getETA() - currentTime);
        v->startMaintenance(currentTime, remaining + duration, homeNode);
        logAction("MAINTENANCE extended for V" + std::to_string(vid) +
                  " (until TS=" + std::to_string(v->getETA()) + ").");
    } else {
        // Vehicle is currently Outbound or Returning; apply maintenance immediately upon return
        v->queueMaintenance(duration);
        logAction("MAINTENANCE queued for busy V" + std::to_string(vid) +
                  " (" + std::to_string(duration) + " TS upon return to W" +
                  std::to_string(v->getHomeWID()) + ").");
    }
}

void Simulator::handleReroute(int nodeI, int nodeJ, int newTime) {
    if (nodeI < 0 || nodeI >= numNodes || nodeJ < 0 || nodeJ >= numNodes) {
        logAction("REROUTE ignored: node index out of range.");
        return;
    }

    int oldTime = travelTimeMatrix[static_cast<size_t>(nodeI)][static_cast<size_t>(nodeJ)];
    bool wasSymmetric = (travelTimeMatrix[static_cast<size_t>(nodeI)][static_cast<size_t>(nodeJ)] ==
                         travelTimeMatrix[static_cast<size_t>(nodeJ)][static_cast<size_t>(nodeI)]);

    travelTimeMatrix[static_cast<size_t>(nodeI)][static_cast<size_t>(nodeJ)] = newTime;
    if (wasSymmetric && nodeI != nodeJ) {
        travelTimeMatrix[static_cast<size_t>(nodeJ)][static_cast<size_t>(nodeI)] = newTime;
    }

    rerouteHistory.push_back({currentTime, nodeI, nodeJ, oldTime, newTime});

    std::ostringstream oss;
    oss << "REROUTE Road N" << nodeI << (wasSymmetric ? " <-> N" : " -> N") << nodeJ
        << " travel time updated: " << oldTime << " -> " << newTime << " TS.";
    logAction(oss.str());
}

// =========================================================================
// KPI Calculation & Output Generation
// =========================================================================

KPIStats Simulator::computeKPIs() const {
    KPIStats stats;
    stats.totalOrders = static_cast<int>(allOrders.size());
    stats.totalSimulationTime = currentTime;

    double sumWT = 0.0;
    double sumTransit = 0.0;
    int completedCount = 0;

    for (const Order* o : allOrders) {
        if (o->getPriorityClass() == PriorityClass::VIP) {
            ++stats.vipOrders;
        } else {
            ++stats.stdOrders;
        }

        switch (o->getStatus()) {
            case OrderStatus::Delivered:
                ++stats.fullCount;
                ++completedCount;
                sumWT += static_cast<double>(o->getWT());
                sumTransit += static_cast<double>(o->getTransitTime());
                stats.totalRevenue += o->getOrderValue();
                if (o->isOnTime()) ++stats.onTimeCount;
                break;
            case OrderStatus::PartiallyFulfilled:
                ++stats.partialCount;
                ++completedCount;
                sumWT += static_cast<double>(o->getWT());
                sumTransit += static_cast<double>(o->getTransitTime());
                stats.totalRevenue += o->getOrderValue();
                if (o->isOnTime()) ++stats.onTimeCount;
                break;
            case OrderStatus::Unfilled:
                ++stats.unfilledCount;
                break;
            case OrderStatus::Canceled:
                ++stats.canceledCount;
                break;
            case OrderStatus::InTransit:
            case OrderStatus::Assigned:
                ++stats.inTransitCount;
                break;
            case OrderStatus::Waiting:
                ++stats.waitingCount;
                break;
        }
    }

    if (completedCount > 0) {
        stats.avgWaitingTime = sumWT / static_cast<double>(completedCount);
        stats.avgTransitTime = sumTransit / static_cast<double>(completedCount);
        stats.onTimeRate = (static_cast<double>(stats.onTimeCount) / static_cast<double>(completedCount)) * 100.0;
    }

    for (const Vehicle* v : allVehicles) {
        stats.totalBusyTimesteps += v->getBusyTimesteps();
    }

    if (!allVehicles.empty() && currentTime > 0) {
        double capacitySteps = static_cast<double>(allVehicles.size()) * static_cast<double>(currentTime);
        stats.vehicleUtilization = (static_cast<double>(stats.totalBusyTimesteps) / capacitySteps) * 100.0;
    }

    return stats;
}

std::string Simulator::generateOutputText() const {
    std::vector<Order*> sortedDelivered = deliveredOrders;
    std::sort(sortedDelivered.begin(), sortedDelivered.end(),
              [](const Order* a, const Order* b) {
                  if (a->getFT() != b->getFT()) return a->getFT() < b->getFT();
                  return a->getOrderID() < b->getOrderID();
              });

    std::ostringstream oss;
    oss << std::left
        << std::setw(6)  << "FT"
        << std::setw(10) << "OrderID"
        << std::setw(6)  << "RT"
        << std::setw(6)  << "WT"
        << std::setw(13) << "TransitTime"
        << std::setw(13) << "AssignedWID"
        << std::setw(13) << "AssignedVID"
        << std::setw(10) << "Filled"
        << "Value" << "\n";
    oss << std::string(86, '-') << "\n";

    oss << std::fixed << std::setprecision(2);
    for (const Order* o : sortedDelivered) {
        oss << std::left
            << std::setw(6)  << o->getFT()
            << std::setw(10) << o->getOrderID()
            << std::setw(6)  << o->getRT()
            << std::setw(6)  << o->getWT()
            << std::setw(13) << o->getTransitTime()
            << std::setw(13) << o->getAssignedWID()
            << std::setw(13) << o->getAssignedVID()
            << std::setw(10) << o->getFilledLabel()
            << "$" << o->getOrderValue() << "\n";
    }

    KPIStats kpi = computeKPIs();
    int deliveredTotal = kpi.fullCount + kpi.partialCount;
    int denomSteps = static_cast<int>(allVehicles.size()) * std::max(1, kpi.totalSimulationTime);

    oss << "\n";
    oss << "==================== SUMMARY STATISTICS ====================\n";
    oss << "Scenario: " << scenarioName << "\n";
    oss << "Total Orders: " << kpi.totalOrders
        << "  (VIP: " << kpi.vipOrders << ", STD: " << kpi.stdOrders << ")\n";
    oss << "Fulfillment Breakdown:\n";
    oss << "  Full:     " << kpi.fullCount << "\n";
    oss << "  Partial:  " << kpi.partialCount << "\n";
    oss << "  Unfilled: " << kpi.unfilledCount << "\n";
    oss << "  Canceled: " << kpi.canceledCount << "\n";
    oss << "Average Waiting Time (WT):   " << kpi.avgWaitingTime << " timesteps\n";
    oss << "Average Transit Time:        " << kpi.avgTransitTime << " timesteps\n";
    oss << "Total Delivered Revenue:     $" << kpi.totalRevenue << "\n";
    oss << "On-Time Delivery Rate:       " << kpi.onTimeRate << "% ("
        << kpi.onTimeCount << " / " << deliveredTotal << " with FT <= DueBy)\n";
    oss << "Vehicle Utilization:         " << kpi.vehicleUtilization << "% ("
        << kpi.totalBusyTimesteps << " / " << denomSteps << " vehicle-timesteps)\n";
    oss << "Total Simulation Time:       " << kpi.totalSimulationTime << " timesteps\n";
    if (deadlockTriggered) {
        oss << "Note: Deadlock safeguard terminated simulation cleanly for impossible waiting orders.\n";
    }
    oss << "============================================================\n";

    return oss.str();
}

bool Simulator::writeOutputFile(const std::string& filePath, std::string& errorMsg) const {
    std::ofstream out(filePath);
    if (!out.is_open()) {
        errorMsg = "Could not open output file for writing: " + filePath;
        return false;
    }
    out << generateOutputText();
    return true;
}

// =========================================================================
// Read-Only Snapshots for UI & Web Dashboard
// =========================================================================

std::vector<VIPQueueEntry> Simulator::getVIPQueueSnapshot() const {
    std::priority_queue<VIPQueueEntry> copy = vipQueue;
    std::vector<VIPQueueEntry> result;
    int evalTS = std::max(1, currentTime);

    // Re-evaluate live scores cleanly for display
    std::priority_queue<VIPQueueEntry> liveHeap;
    while (!copy.empty()) {
        Order* ord = copy.top().order;
        copy.pop();
        if (ord && ord->getStatus() == OrderStatus::Waiting) {
            liveHeap.push({ord, computeVIPPriority(ord, evalTS)});
        }
    }
    while (!liveHeap.empty()) {
        result.push_back(liveHeap.top());
        liveHeap.pop();
    }
    return result;
}

std::vector<Order*> Simulator::getSTDQueueSnapshot() const {
    std::queue<Order*> copy = stdQueue;
    std::vector<Order*> result;
    while (!copy.empty()) {
        Order* ord = copy.front();
        copy.pop();
        if (ord && ord->getStatus() == OrderStatus::Waiting) {
            result.push_back(ord);
        }
    }
    return result;
}

std::vector<const Event*> Simulator::getUpcomingEventsSnapshot(size_t maxCount) const {
    std::queue<Event*> copy = eventQueue;
    std::vector<const Event*> result;
    while (!copy.empty() && result.size() < maxCount) {
        result.push_back(copy.front());
        copy.pop();
    }
    return result;
}

const InventoryItem* Simulator::getItemByID(int itemID) const {
    auto it = itemMap.find(itemID);
    return (it != itemMap.end()) ? it->second : nullptr;
}

const Warehouse* Simulator::getWarehouseByWID(int wid) const {
    auto it = warehouseMap.find(wid);
    return (it != warehouseMap.end()) ? it->second : nullptr;
}
