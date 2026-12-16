#include "Event.h"
#include "Simulator.h"
#include <sstream>

// ---------------- Event (Base) ----------------

Event::Event(int ts, char type)
    : timestamp(ts), eventType(type) {}

int Event::getTimestamp() const { return timestamp; }
char Event::getEventType() const { return eventType; }

// ---------------- ArrivalEvent ('R') ----------------

ArrivalEvent::ArrivalEvent(int ts,
                           int ordID,
                           int dest,
                           int deadline,
                           PriorityClass pClass,
                           const std::vector<std::pair<int, int>>& demandList)
    : Event(ts, 'R'),
      orderID(ordID),
      destNode(dest),
      dueBy(deadline),
      priorityClass(pClass),
      demand(demandList) {}

void ArrivalEvent::execute(Simulator& sim) {
    sim.handleArrival(orderID, destNode, dueBy, priorityClass, demand);
}

std::string ArrivalEvent::describe() const {
    std::ostringstream oss;
    oss << "[R] Order #" << orderID
        << " (" << (priorityClass == PriorityClass::VIP ? "VIP" : "STD") << ")"
        << " -> Dest N" << destNode
        << ", Due TS=" << dueBy
        << " (" << demand.size() << " item line" << (demand.size() == 1 ? "" : "s") << ")";
    return oss.str();
}

// ---------------- RestockEvent ('S') ----------------

RestockEvent::RestockEvent(int ts,
                           int warehouseID,
                           const std::vector<std::pair<int, int>>& restockItems)
    : Event(ts, 'S'),
      wid(warehouseID),
      items(restockItems) {}

void RestockEvent::execute(Simulator& sim) {
    sim.handleRestock(wid, items);
}

std::string RestockEvent::describe() const {
    std::ostringstream oss;
    oss << "[S] Restock W" << wid << ": ";
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) oss << ", ";
        oss << "Item#" << items[i].first << " (+" << items[i].second << ")";
    }
    return oss.str();
}

// ---------------- CancelEvent ('C') ----------------

CancelEvent::CancelEvent(int ts, int ordID)
    : Event(ts, 'C'), orderID(ordID) {}

void CancelEvent::execute(Simulator& sim) {
    sim.handleCancel(orderID);
}

std::string CancelEvent::describe() const {
    std::ostringstream oss;
    oss << "[C] Cancel Order #" << orderID;
    return oss.str();
}

// ---------------- MaintenanceEvent ('M') ----------------

MaintenanceEvent::MaintenanceEvent(int ts, int vehicleID, int maintDuration)
    : Event(ts, 'M'), vid(vehicleID), duration(maintDuration) {}

void MaintenanceEvent::execute(Simulator& sim) {
    sim.handleMaintenance(vid, duration);
}

std::string MaintenanceEvent::describe() const {
    std::ostringstream oss;
    oss << "[M] Vehicle V" << vid << " Maintenance (" << duration << " TS)";
    return oss.str();
}

// ---------------- RerouteEvent ('U') ----------------

RerouteEvent::RerouteEvent(int ts, int i, int j, int travelTime)
    : Event(ts, 'U'), nodeI(i), nodeJ(j), newTime(travelTime) {}

void RerouteEvent::execute(Simulator& sim) {
    sim.handleReroute(nodeI, nodeJ, newTime);
}

std::string RerouteEvent::describe() const {
    std::ostringstream oss;
    oss << "[U] Reroute N" << nodeI << " <-> N" << nodeJ << " = " << newTime << " TS";
    return oss.str();
}
