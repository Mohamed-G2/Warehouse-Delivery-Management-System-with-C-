#ifndef ORDER_H
#define ORDER_H

#include <string>
#include <utility>
#include <vector>

enum class PriorityClass {
    VIP,
    STD
};

enum class OrderStatus {
    Waiting,
    Assigned,
    InTransit,
    Delivered,
    Canceled,
    PartiallyFulfilled,
    Unfilled
};

/**
 * Order
 * -----
 * Represents a customer delivery request (VIP or Standard).
 * Tracks item demand list, financial value, perishability/load metadata,
 * lifecycle status, and simulation performance timestamps (RT, AT, DT, FT, WT).
 */
class Order {
private:
    int orderID;
    int rt;                                     // Request Time
    int dueBy;                                  // Target delivery deadline
    PriorityClass priorityClass;                // VIP or STD
    int destNode;                               // Destination node index in Travel-Time Matrix
    std::vector<std::pair<int, int>> demand;    // List of (ItemID, Qty)
    double orderValue;                          // Total monetary value ($)
    OrderStatus status;

    // Simulation metrics
    int at;                 // Assignment Time
    int dt;                 // Dispatch Time
    int ft;                 // Finish (Delivery) Time
    int wt;                 // Waiting Time (AT - RT)
    int transitTime;        // Outbound delivery travel time
    int assignedWID;        // Warehouse ID fulfilling this order
    int assignedVID;        // Vehicle ID delivering this order

    // Derived constraint metadata (computed from item catalog on arrival)
    double totalLoad;           // Total weight/volume used for vehicle capacity & SizePenalty
    int totalQuantity;          // Sum of all requested item units
    bool requiresRefrigeration; // True if any demanded item is perishable
    int minPerishableTTL;       // Strictest TTL among perishable items (-1 if none)
    int sequenceNum;            // Arrival sequence tie-breaker
    std::string unfilledReason; // Diagnostic reason if marked Unfilled

public:
    Order(int id,
          int requestTime,
          int deadline,
          PriorityClass pClass,
          int destination,
          const std::vector<std::pair<int, int>>& demandList,
          int seqNum = 0);

    // Getters
    int getOrderID() const;
    int getRT() const;
    int getDueBy() const;
    PriorityClass getPriorityClass() const;
    int getDestNode() const;
    const std::vector<std::pair<int, int>>& getDemand() const;
    double getOrderValue() const;
    OrderStatus getStatus() const;

    int getAT() const;
    int getDT() const;
    int getFT() const;
    int getWT() const;
    int getTransitTime() const;
    int getAssignedWID() const;
    int getAssignedVID() const;

    double getTotalLoad() const;
    int getTotalQuantity() const;
    bool getRequiresRefrigeration() const;
    int getMinPerishableTTL() const;
    int getSequenceNum() const;
    const std::string& getUnfilledReason() const;

    // Setters / State transitions
    void setCatalogMetrics(double value,
                           double load,
                           int totalQty,
                           bool needsRef,
                           int minTTL);
    void setStatus(OrderStatus newStatus);
    void setUnfilledReason(const std::string& reason);

    void markAssignedAndDispatched(int currentTime, int wid, int vid, int transit);
    void markDelivered(int finishTime);
    void markCanceled();
    void markUnfilled(const std::string& reason);

    // String helpers for console, output.txt, and JSON serialization
    std::string getPriorityString() const;
    std::string getStatusString() const;
    std::string getFilledLabel() const;
    bool isOnTime() const;
};

#endif // ORDER_H
