#include "Warehouse.h"
#include "Order.h"
#include <algorithm>

Warehouse::Warehouse(int warehouseID, int nodeIndex)
    : wid(warehouseID), locationNode(nodeIndex) {}

int Warehouse::getWID() const { return wid; }
int Warehouse::getLocationNode() const { return locationNode; }
const std::unordered_map<int, int>& Warehouse::getInventory() const { return inventory; }
const std::queue<Order*>& Warehouse::getDispatchQueue() const { return dispatchQueue; }

int Warehouse::getStock(int itemID) const {
    auto it = inventory.find(itemID);
    return (it != inventory.end()) ? it->second : 0;
}

void Warehouse::setStock(int itemID, int qty) {
    inventory[itemID] = std::max(0, qty);
}

bool Warehouse::hasStock(const std::vector<std::pair<int, int>>& demand) const {
    // Aggregate quantities in case an order lists the same ItemID multiple times
    std::unordered_map<int, int> required;
    for (const auto& entry : demand) {
        int itemID = entry.first;
        int qty = entry.second;
        if (qty <= 0) continue;
        required[itemID] += qty;
    }

    for (const auto& req : required) {
        if (getStock(req.first) < req.second) {
            return false;
        }
    }
    return true;
}

bool Warehouse::reserveStock(const std::vector<std::pair<int, int>>& demand) {
    if (!hasStock(demand)) {
        return false;
    }
    for (const auto& entry : demand) {
        int itemID = entry.first;
        int qty = entry.second;
        if (qty <= 0) continue;
        inventory[itemID] -= qty;
    }
    return true;
}

void Warehouse::restock(int itemID, int qtyDelta) {
    int current = getStock(itemID);
    inventory[itemID] = std::max(0, current + qtyDelta);
}

void Warehouse::enqueueDispatch(Order* order) {
    if (order) {
        dispatchQueue.push(order);
    }
}

Order* Warehouse::dequeueDispatch() {
    if (dispatchQueue.empty()) return nullptr;
    Order* front = dispatchQueue.front();
    dispatchQueue.pop();
    return front;
}

size_t Warehouse::getDispatchCount() const {
    return dispatchQueue.size();
}
