#include "InventoryItem.h"
#include <algorithm>

InventoryItem::InventoryItem()
    : itemID(0),
      name("Unknown"),
      quantity(0),
      isPerishable(false),
      ttl(0),
      unitWeight(1.0),
      unitVolume(1.0),
      unitPrice(10.0) {}

InventoryItem::InventoryItem(int id,
                             const std::string& itemName,
                             int qty,
                             bool perishable,
                             int timeToLive,
                             double weight,
                             double volume,
                             double price)
    : itemID(id),
      name(itemName),
      quantity(std::max(0, qty)),
      isPerishable(perishable),
      ttl(perishable ? std::max(1, timeToLive) : 0),
      unitWeight(weight > 0.0 ? weight : 1.0),
      unitVolume(volume > 0.0 ? volume : 1.0),
      unitPrice(price >= 0.0 ? price : 0.0) {}

int InventoryItem::getItemID() const { return itemID; }
const std::string& InventoryItem::getName() const { return name; }
int InventoryItem::getQuantity() const { return quantity; }
bool InventoryItem::getIsPerishable() const { return isPerishable; }
int InventoryItem::getTTL() const { return ttl; }
double InventoryItem::getUnitWeight() const { return unitWeight; }
double InventoryItem::getUnitVolume() const { return unitVolume; }
double InventoryItem::getUnitPrice() const { return unitPrice; }

void InventoryItem::setQuantity(int qty) {
    quantity = std::max(0, qty);
}

void InventoryItem::adjustQuantity(int delta) {
    quantity = std::max(0, quantity + delta);
}
