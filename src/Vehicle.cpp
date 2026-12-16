#include "Vehicle.h"
#include "Order.h"

Vehicle::Vehicle(int id,
                 VehicleType vType,
                 double vSpeed,
                 double vCapacity,
                 bool refrigerated,
                 int homeWarehouseID)
    : vid(id),
      type(vType),
      speed(vSpeed > 0.0 ? vSpeed : 1.0),
      capacity(vCapacity > 0.0 ? vCapacity : 1.0),
      isRefrigerated(refrigerated || vType == VehicleType::REF),
      homeWID(homeWarehouseID),
      status(VehicleStatus::Available),
      currentOrder(nullptr),
      eta(-1),
      busyTimesteps(0),
      pendingMaintenanceDuration(0),
      legStartTime(0),
      fromNode(-1),
      toNode(-1) {}

int Vehicle::getVID() const { return vid; }
VehicleType Vehicle::getType() const { return type; }
double Vehicle::getSpeed() const { return speed; }
double Vehicle::getCapacity() const { return capacity; }
bool Vehicle::getIsRefrigerated() const { return isRefrigerated; }
int Vehicle::getHomeWID() const { return homeWID; }
VehicleStatus Vehicle::getStatus() const { return status; }
Order* Vehicle::getCurrentOrder() const { return currentOrder; }
int Vehicle::getETA() const { return eta; }
int Vehicle::getBusyTimesteps() const { return busyTimesteps; }
int Vehicle::getPendingMaintenanceDuration() const { return pendingMaintenanceDuration; }
int Vehicle::getLegStartTime() const { return legStartTime; }
int Vehicle::getFromNode() const { return fromNode; }
int Vehicle::getToNode() const { return toNode; }

void Vehicle::dispatchOrder(Order* order, int currentTime, int transitTime, int startNode, int destNode) {
    currentOrder = order;
    status = VehicleStatus::Outbound;
    legStartTime = currentTime;
    eta = currentTime + transitTime;
    fromNode = startNode;
    toNode = destNode;
}

void Vehicle::startReturnTrip(int currentTime, int returnTransitTime, int startNode, int homeNode) {
    currentOrder = nullptr;
    status = VehicleStatus::Returning;
    legStartTime = currentTime;
    eta = currentTime + returnTransitTime;
    fromNode = startNode;
    toNode = homeNode;
}

void Vehicle::completeReturnToBase(int homeNode) {
    currentOrder = nullptr;
    status = VehicleStatus::Available;
    eta = -1;
    legStartTime = 0;
    fromNode = homeNode;
    toNode = homeNode;
}

void Vehicle::startMaintenance(int currentTime, int duration, int homeNode) {
    currentOrder = nullptr;
    status = VehicleStatus::Maintenance;
    legStartTime = currentTime;
    eta = currentTime + (duration > 0 ? duration : 1);
    fromNode = homeNode;
    toNode = homeNode;
}

void Vehicle::completeMaintenance(int homeNode) {
    currentOrder = nullptr;
    status = VehicleStatus::Available;
    eta = -1;
    legStartTime = 0;
    fromNode = homeNode;
    toNode = homeNode;
}

void Vehicle::queueMaintenance(int duration) {
    if (duration > 0) {
        pendingMaintenanceDuration += duration;
    }
}

int Vehicle::consumePendingMaintenance() {
    int d = pendingMaintenanceDuration;
    pendingMaintenanceDuration = 0;
    return d;
}

void Vehicle::incrementBusyTimesteps() {
    ++busyTimesteps;
}

bool Vehicle::canCarryOrder(const Order* order) const {
    if (!order) return false;
    if (order->getTotalLoad() > capacity + 1e-9) {
        return false;
    }
    if (order->getRequiresRefrigeration() && !isRefrigerated) {
        return false;
    }
    return true;
}

std::string Vehicle::getTypeString() const {
    return (type == VehicleType::REF) ? "REF" : "STD";
}

std::string Vehicle::getStatusString() const {
    switch (status) {
        case VehicleStatus::Available:   return "Available";
        case VehicleStatus::Outbound:    return "Outbound";
        case VehicleStatus::Returning:   return "Returning";
        case VehicleStatus::Maintenance: return "Maintenance";
        default:                         return "Unknown";
    }
}
