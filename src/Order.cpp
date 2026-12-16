#include "Order.h"

Order::Order(int id,
             int requestTime,
             int deadline,
             PriorityClass pClass,
             int destination,
             const std::vector<std::pair<int, int>>& demandList,
             int seqNum)
    : orderID(id),
      rt(requestTime),
      dueBy(deadline),
      priorityClass(pClass),
      destNode(destination),
      demand(demandList),
      orderValue(0.0),
      status(OrderStatus::Waiting),
      at(-1),
      dt(-1),
      ft(-1),
      wt(0),
      transitTime(0),
      assignedWID(-1),
      assignedVID(-1),
      totalLoad(0.0),
      totalQuantity(0),
      requiresRefrigeration(false),
      minPerishableTTL(-1),
      sequenceNum(seqNum),
      unfilledReason("") {}

int Order::getOrderID() const { return orderID; }
int Order::getRT() const { return rt; }
int Order::getDueBy() const { return dueBy; }
PriorityClass Order::getPriorityClass() const { return priorityClass; }
int Order::getDestNode() const { return destNode; }
const std::vector<std::pair<int, int>>& Order::getDemand() const { return demand; }
double Order::getOrderValue() const { return orderValue; }
OrderStatus Order::getStatus() const { return status; }

int Order::getAT() const { return at; }
int Order::getDT() const { return dt; }
int Order::getFT() const { return ft; }
int Order::getWT() const { return wt; }
int Order::getTransitTime() const { return transitTime; }
int Order::getAssignedWID() const { return assignedWID; }
int Order::getAssignedVID() const { return assignedVID; }

double Order::getTotalLoad() const { return totalLoad; }
int Order::getTotalQuantity() const { return totalQuantity; }
bool Order::getRequiresRefrigeration() const { return requiresRefrigeration; }
int Order::getMinPerishableTTL() const { return minPerishableTTL; }
int Order::getSequenceNum() const { return sequenceNum; }
const std::string& Order::getUnfilledReason() const { return unfilledReason; }

void Order::setCatalogMetrics(double value,
                              double load,
                              int totalQty,
                              bool needsRef,
                              int minTTL) {
    orderValue = value;
    totalLoad = load;
    totalQuantity = totalQty;
    requiresRefrigeration = needsRef;
    minPerishableTTL = minTTL;
}

void Order::setStatus(OrderStatus newStatus) {
    status = newStatus;
}

void Order::setUnfilledReason(const std::string& reason) {
    unfilledReason = reason;
}

void Order::markAssignedAndDispatched(int currentTime, int wid, int vid, int transit) {
    at = currentTime;
    dt = currentTime;
    wt = at - rt;
    assignedWID = wid;
    assignedVID = vid;
    transitTime = transit;
    status = OrderStatus::InTransit;
}

void Order::markDelivered(int finishTime) {
    ft = finishTime;
    status = OrderStatus::Delivered;
}

void Order::markCanceled() {
    status = OrderStatus::Canceled;
}

void Order::markUnfilled(const std::string& reason) {
    status = OrderStatus::Unfilled;
    unfilledReason = reason;
}

std::string Order::getPriorityString() const {
    return (priorityClass == PriorityClass::VIP) ? "VIP" : "STD";
}

std::string Order::getStatusString() const {
    switch (status) {
        case OrderStatus::Waiting:            return "Waiting";
        case OrderStatus::Assigned:           return "Assigned";
        case OrderStatus::InTransit:          return "In-Transit";
        case OrderStatus::Delivered:          return "Delivered";
        case OrderStatus::Canceled:           return "Canceled";
        case OrderStatus::PartiallyFulfilled: return "Partially-Fulfilled";
        case OrderStatus::Unfilled:           return "Unfilled";
        default:                              return "Unknown";
    }
}

std::string Order::getFilledLabel() const {
    switch (status) {
        case OrderStatus::Delivered:          return "Full";
        case OrderStatus::PartiallyFulfilled: return "Partial";
        default:                              return "Unfilled";
    }
}

bool Order::isOnTime() const {
    return (status == OrderStatus::Delivered || status == OrderStatus::PartiallyFulfilled)
           && (ft >= 0) && (ft <= dueBy);
}
