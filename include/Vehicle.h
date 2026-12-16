#ifndef VEHICLE_H
#define VEHICLE_H

#include <string>

class Order;

enum class VehicleType {
    STD,
    REF
};

enum class VehicleStatus {
    Available,
    Outbound,
    Returning,
    Maintenance
};

/**
 * Vehicle
 * -------
 * Represents a delivery truck stationed at a home warehouse.
 * Tracks type (STD vs REF), speed, capacity, current mission,
 * ETA for state transition, and total busy timesteps for utilization KPIs.
 */
class Vehicle {
private:
    int vid;
    VehicleType type;
    double speed;
    double capacity;
    bool isRefrigerated;
    int homeWID;
    VehicleStatus status;
    Order* currentOrder;
    int eta;
    int busyTimesteps;

    // Additional tracking for queued maintenance & GUI route animation
    int pendingMaintenanceDuration;
    int legStartTime;
    int fromNode;
    int toNode;

public:
    Vehicle(int id,
            VehicleType vType,
            double vSpeed,
            double vCapacity,
            bool refrigerated,
            int homeWarehouseID);

    // Getters
    int getVID() const;
    VehicleType getType() const;
    double getSpeed() const;
    double getCapacity() const;
    bool getIsRefrigerated() const;
    int getHomeWID() const;
    VehicleStatus getStatus() const;
    Order* getCurrentOrder() const;
    int getETA() const;
    int getBusyTimesteps() const;
    int getPendingMaintenanceDuration() const;
    int getLegStartTime() const;
    int getFromNode() const;
    int getToNode() const;

    // State transition methods
    void dispatchOrder(Order* order, int currentTime, int transitTime, int startNode, int destNode);
    void startReturnTrip(int currentTime, int returnTransitTime, int startNode, int homeNode);
    void completeReturnToBase(int homeNode);
    void startMaintenance(int currentTime, int duration, int homeNode);
    void completeMaintenance(int homeNode);
    void queueMaintenance(int duration);
    int consumePendingMaintenance();
    void incrementBusyTimesteps();

    // Compatibility check
    bool canCarryOrder(const Order* order) const;

    // String helpers
    std::string getTypeString() const;
    std::string getStatusString() const;
};

#endif // VEHICLE_H
