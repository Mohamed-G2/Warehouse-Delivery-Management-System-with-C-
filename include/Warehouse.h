#ifndef WAREHOUSE_H
#define WAREHOUSE_H

#include <queue>
#include <unordered_map>
#include <utility>
#include <vector>

class Order;

/**
 * Warehouse
 * ---------
 * Represents a fulfillment warehouse located at a node in the road network.
 * Uses std::unordered_map<int, int> for O(1) inventory lookup/restock,
 * and std::queue<Order*> to record dispatched orders in FIFO order.
 */
class Warehouse {
private:
    int wid;
    int locationNode;
    std::unordered_map<int, int> inventory; // ItemID -> Quantity (O(1) lookup)
    std::queue<Order*> dispatchQueue;       // FIFO queue of dispatched orders

public:
    Warehouse(int warehouseID, int nodeIndex);

    // Getters
    int getWID() const;
    int getLocationNode() const;
    const std::unordered_map<int, int>& getInventory() const;
    const std::queue<Order*>& getDispatchQueue() const;
    int getStock(int itemID) const;

    // Inventory management
    void setStock(int itemID, int qty);
    bool hasStock(const std::vector<std::pair<int, int>>& demand) const;
    bool reserveStock(const std::vector<std::pair<int, int>>& demand);
    void restock(int itemID, int qtyDelta);

    // Dispatch queue tracking
    void enqueueDispatch(Order* order);
    Order* dequeueDispatch();
    size_t getDispatchCount() const;
};

#endif // WAREHOUSE_H
