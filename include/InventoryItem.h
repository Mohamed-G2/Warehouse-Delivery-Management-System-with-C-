#ifndef INVENTORY_ITEM_H
#define INVENTORY_ITEM_H

#include <string>

/**
 * InventoryItem
 * -------------
 * Represents a single item type in the warehouse catalog.
 * Stores pricing, physical load (weight/volume), perishability,
 * and Time-To-Live (TTL) constraints for refrigerated delivery.
 */
class InventoryItem {
private:
    int itemID;
    std::string name;
    int quantity;
    bool isPerishable;
    int ttl;            // Max allowed transit timesteps if perishable (0 = non-perishable)
    double unitWeight;
    double unitVolume;
    double unitPrice;

public:
    InventoryItem();
    InventoryItem(int id,
                  const std::string& itemName,
                  int qty,
                  bool perishable,
                  int timeToLive,
                  double weight,
                  double volume,
                  double price);

    // Getters
    int getItemID() const;
    const std::string& getName() const;
    int getQuantity() const;
    bool getIsPerishable() const;
    int getTTL() const;
    double getUnitWeight() const;
    double getUnitVolume() const;
    double getUnitPrice() const;

    // Setters
    void setQuantity(int qty);
    void adjustQuantity(int delta);
};

#endif // INVENTORY_ITEM_H
