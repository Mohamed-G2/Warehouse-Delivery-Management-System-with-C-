#include "ConsoleUI.h"

#include <iomanip>
#include <iostream>
#include <limits>

void ConsoleUI::printBanner() const {
    std::cout << "\n====================================================================\n";
    std::cout << "   WAREHOUSE & DELIVERY MANAGEMENT SYSTEM (Discrete-Event Sim)\n";
    std::cout << "====================================================================\n";
}

int ConsoleUI::promptStartupMenu() const {
    printBanner();
    std::cout << "  [1] Web Dashboard Mode     (Embedded C++ Server at http://localhost:8080)\n";
    std::cout << "  [2] Console Interactive    (Step-by-step on Enter)\n";
    std::cout << "  [3] Console Silent Mode    (Run to completion -> output.txt)\n";
    std::cout << "  [4] Exit\n";
    std::cout << "--------------------------------------------------------------------\n";
    std::cout << "Select mode (1-4): ";

    int choice = 0;
    if (!(std::cin >> choice)) {
        std::cin.clear();
        std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        return 0;
    }
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
    return choice;
}

std::string ConsoleUI::promptInputFilePath() const {
    std::cout << "\nAvailable sample scenarios:\n";
    std::cout << "  [1] samples/sample_basic.txt          (Basic spec walkthrough)\n";
    std::cout << "  [2] samples/sample_full_scenario.txt  (VIP, REF/TTL, Restock, Cancel, Maint, Reroute)\n";
    std::cout << "  [3] samples/sample_stress.txt         (Larger multi-warehouse stress test)\n";
    std::cout << "  [4] Enter custom file path\n";
    std::cout << "Choose input (1-4) [default 2]: ";

    std::string line;
    std::getline(std::cin, line);
    if (line.empty() || line == "2") return "samples/sample_full_scenario.txt";
    if (line == "1") return "samples/sample_basic.txt";
    if (line == "3") return "samples/sample_stress.txt";
    if (line == "4") {
        std::cout << "Enter path to input .txt file: ";
        std::string custom;
        std::getline(std::cin, custom);
        return custom;
    }
    return line;
}

void ConsoleUI::printTimestepSnapshot(const Simulator& sim) const {
    std::cout << "\n======================== TIMESTEP " << sim.getCurrentTime()
              << " ========================\n";

    // Step events / actions
    const auto& logs = sim.getCurrentStepLogs();
    std::cout << "[Activity Log]\n";
    if (logs.empty()) {
        std::cout << "  (No state transitions this timestep)\n";
    } else {
        for (const auto& entry : logs) {
            std::cout << "  * " << entry << "\n";
        }
    }

    // Waiting Queues
    auto vipSnap = sim.getVIPQueueSnapshot();
    auto stdSnap = sim.getSTDQueueSnapshot();

    std::cout << "\n[Waiting VIP Priority Queue (" << vipSnap.size() << ")]\n";
    if (vipSnap.empty()) {
        std::cout << "  (empty)\n";
    } else {
        std::cout << std::fixed << std::setprecision(2);
        for (const auto& e : vipSnap) {
            std::cout << "  - Order #" << e.order->getOrderID()
                      << " | Score=" << e.priorityScore
                      << " | Dest=N" << e.order->getDestNode()
                      << " | Due=" << e.order->getDueBy()
                      << " | Val=$" << e.order->getOrderValue()
                      << (e.order->getRequiresRefrigeration() ? " [REF]" : "") << "\n";
        }
    }

    std::cout << "[Waiting STD FIFO Queue (" << stdSnap.size() << ")]\n";
    if (stdSnap.empty()) {
        std::cout << "  (empty)\n";
    } else {
        for (const Order* o : stdSnap) {
            std::cout << "  - Order #" << o->getOrderID()
                      << " | RT=" << o->getRT()
                      << " | Dest=N" << o->getDestNode()
                      << " | Due=" << o->getDueBy()
                      << (o->getRequiresRefrigeration() ? " [REF]" : "") << "\n";
        }
    }

    // Fleet Status
    std::cout << "\n[Fleet Status] "
              << "Available=" << sim.getAvailableVehicles().size()
              << " | Outbound=" << sim.getOutboundVehicles().size()
              << " | Returning=" << sim.getReturningVehicles().size()
              << " | Maintenance=" << sim.getMaintenanceVehicles().size() << "\n";
    for (const Vehicle* v : sim.getAllVehicles()) {
        std::cout << "  - V" << v->getVID() << " (" << v->getTypeString()
                  << ", Cap=" << v->getCapacity()
                  << ", Spd=" << v->getSpeed()
                  << ", Home=W" << v->getHomeWID() << "): "
                  << std::setw(11) << std::left << v->getStatusString();
        if (v->getStatus() == VehicleStatus::Outbound && v->getCurrentOrder()) {
            std::cout << " | Order #" << v->getCurrentOrder()->getOrderID()
                      << " -> N" << v->getToNode() << " (ETA=" << v->getETA() << ")";
        } else if (v->getStatus() == VehicleStatus::Returning) {
            std::cout << " | -> W" << v->getHomeWID() << " (ETA=" << v->getETA() << ")";
        } else if (v->getStatus() == VehicleStatus::Maintenance) {
            std::cout << " | Ready at TS=" << v->getETA();
        }
        std::cout << "\n";
    }

    // Warehouse Inventory Snapshot
    std::cout << "\n[Warehouse Inventory]\n";
    for (const Warehouse* w : sim.getWarehouses()) {
        std::cout << "  - W" << w->getWID() << " (Node N" << w->getLocationNode() << "): ";
        bool first = true;
        for (const InventoryItem* item : sim.getItemCatalog()) {
            if (!first) std::cout << ", ";
            first = false;
            std::cout << "I" << item->getItemID() << "=" << w->getStock(item->getItemID());
        }
        std::cout << "\n";
    }

    KPIStats kpi = sim.computeKPIs();
    std::cout << "\n[Live KPIs] Delivered=" << kpi.fullCount
              << " | Revenue=$" << std::fixed << std::setprecision(2) << kpi.totalRevenue
              << " | On-Time=" << kpi.onTimeRate << "%"
              << " | Fleet Util=" << kpi.vehicleUtilization << "%\n";
}

void ConsoleUI::printFinalSummary(const Simulator& sim, const std::string& outputFile) const {
    std::cout << "\n" << sim.generateOutputText();
    std::cout << "Output written to: " << outputFile << "\n";
}

void ConsoleUI::runInteractiveMode(Simulator& sim,
                                   const std::string& inputFile,
                                   const std::string& outputFile) const {
    std::string err;
    if (!sim.loadFromFile(inputFile, err)) {
        std::cerr << "[ERROR] " << err << "\n";
        return;
    }

    std::cout << "\n[Interactive Mode] Loaded '" << inputFile << "'.\n";
    std::cout << "Press ENTER to advance one timestep, type 'r' + ENTER to finish instantly, or 'q' + ENTER to quit.\n";

    while (!sim.isFinished()) {
        std::cout << "\n> Press ENTER for TS=" << (sim.getCurrentTime() + 1) << " ('r'=run all, 'q'=quit): ";
        std::string cmd;
        if (!std::getline(std::cin, cmd)) {
            break;
        }
        if (cmd == "q" || cmd == "Q") {
            std::cout << "Stopped interactive session early.\n";
            break;
        }
        if (cmd == "r" || cmd == "R") {
            sim.runToEnd();
            printTimestepSnapshot(sim);
            break;
        }
        sim.step();
        printTimestepSnapshot(sim);
    }

    if (!sim.writeOutputFile(outputFile, err)) {
        std::cerr << "[ERROR] " << err << "\n";
        return;
    }
    printFinalSummary(sim, outputFile);
}

void ConsoleUI::runSilentMode(Simulator& sim,
                              const std::string& inputFile,
                              const std::string& outputFile) const {
    std::string err;
    if (!sim.loadFromFile(inputFile, err)) {
        std::cerr << "[ERROR] " << err << "\n";
        return;
    }

    std::cout << "Silent Mode\n";
    std::cout << "Simulation Starts...\n";
    sim.runToEnd();

    if (!sim.writeOutputFile(outputFile, err)) {
        std::cerr << "[ERROR] " << err << "\n";
        return;
    }

    std::cout << "Simulation ends, Output file created: " << outputFile << "\n\n";
    std::cout << sim.generateOutputText();
}
