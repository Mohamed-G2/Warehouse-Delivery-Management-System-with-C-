#ifndef EVENT_H
#define EVENT_H

#include "Order.h"
#include <string>
#include <utility>
#include <vector>

class Simulator;

/**
 * Event (Abstract Base Class)
 * ---------------------------
 * Polymorphic discrete event processed chronologically from the Event Queue.
 * Derived classes implement execute(Simulator& sim) for R, S, C, M, and U events.
 */
class Event {
protected:
    int timestamp;
    char eventType;

public:
    Event(int ts, char type);
    virtual ~Event() = default;

    int getTimestamp() const;
    char getEventType() const;

    virtual void execute(Simulator& sim) = 0;
    virtual std::string describe() const = 0;
};

/**
 * ArrivalEvent ('R')
 * Format: R TS OrderID DestNode DueBy Class K (+ K lines of ItemID Qty)
 */
class ArrivalEvent : public Event {
private:
    int orderID;
    int destNode;
    int dueBy;
    PriorityClass priorityClass;
    std::vector<std::pair<int, int>> demand;

public:
    ArrivalEvent(int ts,
                 int ordID,
                 int dest,
                 int deadline,
                 PriorityClass pClass,
                 const std::vector<std::pair<int, int>>& demandList);

    void execute(Simulator& sim) override;
    std::string describe() const override;
};

/**
 * RestockEvent ('S')
 * Format: S TS WID K (+ K lines of ItemID QtyDelta)
 */
class RestockEvent : public Event {
private:
    int wid;
    std::vector<std::pair<int, int>> items;

public:
    RestockEvent(int ts, int warehouseID, const std::vector<std::pair<int, int>>& restockItems);

    void execute(Simulator& sim) override;
    std::string describe() const override;
};

/**
 * CancelEvent ('C')
 * Format: C TS OrderID
 */
class CancelEvent : public Event {
private:
    int orderID;

public:
    CancelEvent(int ts, int ordID);

    void execute(Simulator& sim) override;
    std::string describe() const override;
};

/**
 * MaintenanceEvent ('M')
 * Format: M TS VID Duration
 */
class MaintenanceEvent : public Event {
private:
    int vid;
    int duration;

public:
    MaintenanceEvent(int ts, int vehicleID, int maintDuration);

    void execute(Simulator& sim) override;
    std::string describe() const override;
};

/**
 * RerouteEvent ('U')
 * Format: U TS i j NewTime
 */
class RerouteEvent : public Event {
private:
    int nodeI;
    int nodeJ;
    int newTime;

public:
    RerouteEvent(int ts, int i, int j, int travelTime);

    void execute(Simulator& sim) override;
    std::string describe() const override;
};

#endif // EVENT_H
