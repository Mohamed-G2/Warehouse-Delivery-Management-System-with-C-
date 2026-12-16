#include "WebServer.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;

WebServer::WebServer(Simulator& simulator,
                     const std::string& webDirectory,
                     const std::string& samplesDirectory,
                     const std::string& outputFile)
    : sim(simulator),
      webDir(webDirectory),
      samplesDir(samplesDirectory),
      defaultOutputFile(outputFile) {
    registerRoutes();
}

std::string WebServer::escapeJSON(const std::string& s) {
    std::ostringstream oss;
    for (unsigned char c : s) {
        switch (c) {
            case '\"': oss << "\\\""; break;
            case '\\': oss << "\\\\"; break;
            case '\b': oss << "\\b";  break;
            case '\f': oss << "\\f";  break;
            case '\n': oss << "\\n";  break;
            case '\r': oss << "\\r";  break;
            case '\t': oss << "\\t";  break;
            default:
                if (c < 0x20) {
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0')
                        << static_cast<int>(c) << std::dec;
                } else {
                    oss << static_cast<char>(c);
                }
        }
    }
    return oss.str();
}

std::string WebServer::readFileContent(const std::string& path, bool& ok) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        ok = false;
        return "";
    }
    std::ostringstream oss;
    oss << in.rdbuf();
    ok = true;
    return oss.str();
}

bool WebServer::isSafeFilename(const std::string& name) {
    if (name.empty()) return false;
    if (name.find("..") != std::string::npos) return false;
    if (name.find('/') != std::string::npos) return false;
    if (name.find('\\') != std::string::npos) return false;
    return true;
}

std::string WebServer::extractJsonStringField(const std::string& json, const std::string& key) {
    std::string pattern = "\"" + key + "\"";
    size_t keyPos = json.find(pattern);
    if (keyPos == std::string::npos) return "";
    size_t colonPos = json.find(':', keyPos + pattern.size());
    if (colonPos == std::string::npos) return "";
    size_t firstQuote = json.find('\"', colonPos + 1);
    if (firstQuote == std::string::npos) return "";

    std::string result;
    for (size_t i = firstQuote + 1; i < json.size(); ++i) {
        if (json[i] == '\\' && i + 1 < json.size()) {
            char next = json[++i];
            if (next == 'n') result.push_back('\n');
            else if (next == 'r') result.push_back('\r');
            else if (next == 't') result.push_back('\t');
            else result.push_back(next);
        } else if (json[i] == '\"') {
            break;
        } else {
            result.push_back(json[i]);
        }
    }
    return result;
}

std::vector<std::string> WebServer::listSampleFiles() const {
    std::vector<std::string> files;
    std::error_code ec;
    if (fs::exists(samplesDir, ec) && fs::is_directory(samplesDir, ec)) {
        for (const auto& entry : fs::directory_iterator(samplesDir, ec)) {
            if (entry.is_regular_file(ec)) {
                auto ext = entry.path().extension().string();
                if (ext == ".txt" || ext == ".TXT") {
                    files.push_back(entry.path().filename().string());
                }
            }
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

std::string WebServer::buildStateJSON() const {
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2);

    KPIStats kpi = sim.computeKPIs();
    auto vipSnap = sim.getVIPQueueSnapshot();
    auto stdSnap = sim.getSTDQueueSnapshot();
    auto upcoming = sim.getUpcomingEventsSnapshot(30);

    oss << "{";
    oss << "\"loaded\":" << (sim.isLoaded() ? "true" : "false") << ",";
    oss << "\"finished\":" << (sim.isFinished() ? "true" : "false") << ",";
    oss << "\"deadlockTriggered\":" << (sim.wasDeadlockTriggered() ? "true" : "false") << ",";
    oss << "\"currentTime\":" << sim.getCurrentTime() << ",";
    oss << "\"scenarioName\":\"" << escapeJSON(sim.getScenarioName()) << "\",";

    // Priority formula weights
    oss << "\"formulaWeights\":{"
        << "\"alpha\":" << Simulator::ALPHA << ","
        << "\"beta\":" << Simulator::BETA << ","
        << "\"gamma\":" << Simulator::GAMMA << ","
        << "\"delta\":" << Simulator::DELTA << "},";

    // Network & Travel-Time Matrix
    oss << "\"network\":{"
        << "\"W\":" << sim.getNumWarehouses() << ","
        << "\"D\":" << sim.getNumDestinations() << ","
        << "\"numNodes\":" << sim.getNumNodes() << ","
        << "\"matrix\":[";
    const auto& mat = sim.getTravelTimeMatrix();
    for (size_t r = 0; r < mat.size(); ++r) {
        if (r > 0) oss << ",";
        oss << "[";
        for (size_t c = 0; c < mat[r].size(); ++c) {
            if (c > 0) oss << ",";
            oss << mat[r][c];
        }
        oss << "]";
    }
    oss << "],\"reroutes\":[";
    const auto& reroutes = sim.getRerouteHistory();
    for (size_t i = 0; i < reroutes.size(); ++i) {
        if (i > 0) oss << ",";
        const auto& rr = reroutes[i];
        oss << "{\"ts\":" << rr.timestamp
            << ",\"i\":" << rr.nodeI
            << ",\"j\":" << rr.nodeJ
            << ",\"oldTime\":" << rr.oldTime
            << ",\"newTime\":" << rr.newTime << "}";
    }
    oss << "]},";

    // Item Catalog
    oss << "\"catalog\":[";
    const auto& catalog = sim.getItemCatalog();
    for (size_t i = 0; i < catalog.size(); ++i) {
        if (i > 0) oss << ",";
        const InventoryItem* item = catalog[i];
        oss << "{\"id\":" << item->getItemID()
            << ",\"name\":\"" << escapeJSON(item->getName()) << "\""
            << ",\"isPerishable\":" << (item->getIsPerishable() ? "true" : "false")
            << ",\"ttl\":" << item->getTTL()
            << ",\"unitWeight\":" << item->getUnitWeight()
            << ",\"unitPrice\":" << item->getUnitPrice() << "}";
    }
    oss << "],";

    // Warehouses
    oss << "\"warehouses\":[";
    const auto& whList = sim.getWarehouses();
    for (size_t i = 0; i < whList.size(); ++i) {
        if (i > 0) oss << ",";
        const Warehouse* w = whList[i];
        oss << "{\"wid\":" << w->getWID()
            << ",\"locationNode\":" << w->getLocationNode()
            << ",\"dispatchCount\":" << w->getDispatchCount()
            << ",\"inventory\":[";
        for (size_t k = 0; k < catalog.size(); ++k) {
            if (k > 0) oss << ",";
            const InventoryItem* item = catalog[k];
            oss << "{\"itemID\":" << item->getItemID()
                << ",\"name\":\"" << escapeJSON(item->getName()) << "\""
                << ",\"qty\":" << w->getStock(item->getItemID())
                << ",\"isPerishable\":" << (item->getIsPerishable() ? "true" : "false")
                << ",\"ttl\":" << item->getTTL() << "}";
        }
        oss << "]}";
    }
    oss << "],";

    // Vehicles
    oss << "\"vehicles\":[";
    const auto& vehicles = sim.getAllVehicles();
    for (size_t i = 0; i < vehicles.size(); ++i) {
        if (i > 0) oss << ",";
        const Vehicle* v = vehicles[i];
        int currentOrderID = v->getCurrentOrder() ? v->getCurrentOrder()->getOrderID() : -1;
        oss << "{\"vid\":" << v->getVID()
            << ",\"type\":\"" << v->getTypeString() << "\""
            << ",\"speed\":" << v->getSpeed()
            << ",\"capacity\":" << v->getCapacity()
            << ",\"isRefrigerated\":" << (v->getIsRefrigerated() ? "true" : "false")
            << ",\"homeWID\":" << v->getHomeWID()
            << ",\"status\":\"" << v->getStatusString() << "\""
            << ",\"eta\":" << v->getETA()
            << ",\"legStartTime\":" << v->getLegStartTime()
            << ",\"fromNode\":" << v->getFromNode()
            << ",\"toNode\":" << v->getToNode()
            << ",\"busyTimesteps\":" << v->getBusyTimesteps()
            << ",\"pendingMaintenance\":" << v->getPendingMaintenanceDuration()
            << ",\"currentOrderID\":" << currentOrderID << "}";
    }
    oss << "],";

    // Helper lambda to serialize an Order*
    auto writeOrder = [&](const Order* o, bool includeScore, double score) {
        oss << "{\"orderID\":" << o->getOrderID()
            << ",\"rt\":" << o->getRT()
            << ",\"dueBy\":" << o->getDueBy()
            << ",\"priorityClass\":\"" << o->getPriorityString() << "\""
            << ",\"destNode\":" << o->getDestNode()
            << ",\"orderValue\":" << o->getOrderValue()
            << ",\"totalLoad\":" << o->getTotalLoad()
            << ",\"totalQty\":" << o->getTotalQuantity()
            << ",\"requiresRef\":" << (o->getRequiresRefrigeration() ? "true" : "false")
            << ",\"minTTL\":" << o->getMinPerishableTTL()
            << ",\"status\":\"" << o->getStatusString() << "\""
            << ",\"filled\":\"" << o->getFilledLabel() << "\""
            << ",\"at\":" << o->getAT()
            << ",\"dt\":" << o->getDT()
            << ",\"ft\":" << o->getFT()
            << ",\"wt\":" << o->getWT()
            << ",\"transitTime\":" << o->getTransitTime()
            << ",\"assignedWID\":" << o->getAssignedWID()
            << ",\"assignedVID\":" << o->getAssignedVID()
            << ",\"onTime\":" << (o->isOnTime() ? "true" : "false")
            << ",\"unfilledReason\":\"" << escapeJSON(o->getUnfilledReason()) << "\"";
        if (includeScore) {
            oss << ",\"priorityScore\":" << score;
        }
        oss << ",\"demand\":[";
        const auto& dem = o->getDemand();
        for (size_t d = 0; d < dem.size(); ++d) {
            if (d > 0) oss << ",";
            oss << "{\"itemID\":" << dem[d].first << ",\"qty\":" << dem[d].second << "}";
        }
        oss << "]}";
    };

    // VIP Priority Queue
    oss << "\"vipQueue\":[";
    for (size_t i = 0; i < vipSnap.size(); ++i) {
        if (i > 0) oss << ",";
        writeOrder(vipSnap[i].order, true, vipSnap[i].priorityScore);
    }
    oss << "],";

    // STD FIFO Queue
    oss << "\"stdQueue\":[";
    for (size_t i = 0; i < stdSnap.size(); ++i) {
        if (i > 0) oss << ",";
        writeOrder(stdSnap[i], false, 0.0);
    }
    oss << "],";

    // Upcoming Events
    oss << "\"upcomingEvents\":[";
    for (size_t i = 0; i < upcoming.size(); ++i) {
        if (i > 0) oss << ",";
        const Event* ev = upcoming[i];
        oss << "{\"ts\":" << ev->getTimestamp()
            << ",\"type\":\"" << ev->getEventType() << "\""
            << ",\"description\":\"" << escapeJSON(ev->describe()) << "\"}";
    }
    oss << "],";

    // Delivered Orders (sorted by FT asc)
    std::vector<Order*> delivered = sim.getDeliveredOrders();
    std::sort(delivered.begin(), delivered.end(),
              [](const Order* a, const Order* b) {
                  if (a->getFT() != b->getFT()) return a->getFT() < b->getFT();
                  return a->getOrderID() < b->getOrderID();
              });
    oss << "\"deliveredOrders\":[";
    for (size_t i = 0; i < delivered.size(); ++i) {
        if (i > 0) oss << ",";
        writeOrder(delivered[i], false, 0.0);
    }
    oss << "],";

    // Canceled Orders
    oss << "\"canceledOrders\":[";
    const auto& canceled = sim.getCanceledOrders();
    for (size_t i = 0; i < canceled.size(); ++i) {
        if (i > 0) oss << ",";
        writeOrder(canceled[i], false, 0.0);
    }
    oss << "],";

    // Unfilled Orders
    oss << "\"unfilledOrders\":[";
    const auto& unfilled = sim.getUnfilledOrders();
    for (size_t i = 0; i < unfilled.size(); ++i) {
        if (i > 0) oss << ",";
        writeOrder(unfilled[i], false, 0.0);
    }
    oss << "],";

    // KPIs
    oss << "\"kpis\":{"
        << "\"totalOrders\":" << kpi.totalOrders << ","
        << "\"vipOrders\":" << kpi.vipOrders << ","
        << "\"stdOrders\":" << kpi.stdOrders << ","
        << "\"fullCount\":" << kpi.fullCount << ","
        << "\"partialCount\":" << kpi.partialCount << ","
        << "\"unfilledCount\":" << kpi.unfilledCount << ","
        << "\"canceledCount\":" << kpi.canceledCount << ","
        << "\"inTransitCount\":" << kpi.inTransitCount << ","
        << "\"waitingCount\":" << kpi.waitingCount << ","
        << "\"avgWaitingTime\":" << kpi.avgWaitingTime << ","
        << "\"avgTransitTime\":" << kpi.avgTransitTime << ","
        << "\"totalRevenue\":" << kpi.totalRevenue << ","
        << "\"onTimeCount\":" << kpi.onTimeCount << ","
        << "\"onTimeRate\":" << kpi.onTimeRate << ","
        << "\"totalBusyTimesteps\":" << kpi.totalBusyTimesteps << ","
        << "\"vehicleUtilization\":" << kpi.vehicleUtilization << ","
        << "\"totalSimulationTime\":" << kpi.totalSimulationTime
        << "},";

    // Activity Logs
    oss << "\"stepLogs\":[";
    const auto& sLogs = sim.getCurrentStepLogs();
    for (size_t i = 0; i < sLogs.size(); ++i) {
        if (i > 0) oss << ",";
        oss << "\"" << escapeJSON(sLogs[i]) << "\"";
    }
    oss << "],\"historyLogs\":[";
    const auto& hLogs = sim.getRecentHistoryLogs();
    for (size_t i = 0; i < hLogs.size(); ++i) {
        if (i > 0) oss << ",";
        oss << "\"" << escapeJSON(hLogs[i]) << "\"";
    }
    oss << "]}";

    return oss.str();
}

void WebServer::registerRoutes() {
    // Serve Dashboard Static Files
    server.Get("/", [this](const httplib::Request&, httplib::Response& res) {
        bool ok = false;
        std::string html = readFileContent(webDir + "/index.html", ok);
        if (!ok) {
            res.status = 404;
            res.set_content("Missing web/index.html. Run the binary from the project root directory.", "text/plain");
            return;
        }
        res.set_content(html, "text/html; charset=utf-8");
    });

    server.Get("/styles.css", [this](const httplib::Request&, httplib::Response& res) {
        bool ok = false;
        std::string css = readFileContent(webDir + "/styles.css", ok);
        if (!ok) {
            res.status = 404;
            res.set_content("/* Missing web/styles.css */", "text/css");
            return;
        }
        res.set_content(css, "text/css; charset=utf-8");
    });

    server.Get("/app.js", [this](const httplib::Request&, httplib::Response& res) {
        bool ok = false;
        std::string js = readFileContent(webDir + "/app.js", ok);
        if (!ok) {
            res.status = 404;
            res.set_content("// Missing web/app.js", "application/javascript");
            return;
        }
        res.set_content(js, "application/javascript; charset=utf-8");
    });

    // API: List sample scenarios
    server.Get("/api/samples", [this](const httplib::Request&, httplib::Response& res) {
        auto files = listSampleFiles();
        std::ostringstream oss;
        oss << "{\"samples\":[";
        for (size_t i = 0; i < files.size(); ++i) {
            if (i > 0) oss << ",";
            oss << "\"" << escapeJSON(files[i]) << "\"";
        }
        oss << "]}";
        res.set_content(oss.str(), "application/json; charset=utf-8");
    });

    // API: Get current simulation state
    server.Get("/api/state", [this](const httplib::Request&, httplib::Response& res) {
        res.set_content(buildStateJSON(), "application/json; charset=utf-8");
    });

    // API: Load sample file or uploaded raw .txt scenario
    server.Post("/api/load", [this](const httplib::Request& req, httplib::Response& res) {
        std::string err;
        std::string sampleName = req.get_param_value("sample");
        if (sampleName.empty() && !req.body.empty() && req.body[0] == '{') {
            sampleName = extractJsonStringField(req.body, "sample");
        }

        if (!sampleName.empty()) {
            if (!isSafeFilename(sampleName)) {
                res.status = 400;
                res.set_content("{\"error\":\"Invalid sample filename\"}", "application/json; charset=utf-8");
                return;
            }
            std::string path = samplesDir + "/" + sampleName;
            if (!sim.loadFromFile(path, err)) {
                res.status = 400;
                res.set_content("{\"error\":\"" + escapeJSON(err) + "\"}", "application/json; charset=utf-8");
                return;
            }
            res.set_content(buildStateJSON(), "application/json; charset=utf-8");
            return;
        }

        // Raw uploaded .txt content (or JSON {"content": "...", "filename": "..."})
        std::string content = req.body;
        std::string filename = req.get_param_value("filename");
        if (!req.body.empty() && req.body[0] == '{' &&
            req.get_header_value("content-type").find("application/json") != std::string::npos) {
            content = extractJsonStringField(req.body, "content");
            std::string jf = extractJsonStringField(req.body, "filename");
            if (!jf.empty()) filename = jf;
        }
        if (filename.empty()) filename = "uploaded_scenario.txt";

        if (content.empty()) {
            res.status = 400;
            res.set_content("{\"error\":\"Empty scenario input provided.\"}", "application/json; charset=utf-8");
            return;
        }

        if (!sim.loadFromString(content, filename, err)) {
            res.status = 400;
            res.set_content("{\"error\":\"" + escapeJSON(err) + "\"}", "application/json; charset=utf-8");
            return;
        }
        res.set_content(buildStateJSON(), "application/json; charset=utf-8");
    });

    // API: Advance simulation by 1 timestep in C++
    server.Post("/api/step", [this](const httplib::Request&, httplib::Response& res) {
        if (!sim.isLoaded()) {
            res.status = 400;
            res.set_content("{\"error\":\"No scenario loaded.\"}", "application/json; charset=utf-8");
            return;
        }
        sim.step();
        if (sim.isFinished()) {
            std::string err;
            sim.writeOutputFile(defaultOutputFile, err);
        }
        res.set_content(buildStateJSON(), "application/json; charset=utf-8");
    });

    // API: Run simulation to completion (Silent Mode instant finish)
    server.Post("/api/run", [this](const httplib::Request&, httplib::Response& res) {
        if (!sim.isLoaded()) {
            res.status = 400;
            res.set_content("{\"error\":\"No scenario loaded.\"}", "application/json; charset=utf-8");
            return;
        }
        sim.runToEnd();
        std::string err;
        sim.writeOutputFile(defaultOutputFile, err);
        res.set_content(buildStateJSON(), "application/json; charset=utf-8");
    });

    // API: Reset currently loaded scenario to TS = 0
    server.Post("/api/reset", [this](const httplib::Request&, httplib::Response& res) {
        std::string err;
        if (!sim.reset(err)) {
            res.status = 400;
            res.set_content("{\"error\":\"" + escapeJSON(err) + "\"}", "application/json; charset=utf-8");
            return;
        }
        res.set_content(buildStateJSON(), "application/json; charset=utf-8");
    });

    // API: Export and download output.txt
    server.Get("/api/export", [this](const httplib::Request&, httplib::Response& res) {
        if (!sim.isLoaded()) {
            res.status = 400;
            res.set_content("No scenario loaded.", "text/plain; charset=utf-8");
            return;
        }
        std::string err;
        sim.writeOutputFile(defaultOutputFile, err);
        res.set_header("Content-Disposition", "attachment; filename=\"output.txt\"");
        res.set_content(sim.generateOutputText(), "text/plain; charset=utf-8");
    });
}

void WebServer::start(int port) {
    std::cout << "\n====================================================================\n";
    std::cout << "  C++ Warehouse & Delivery Simulator - Web Dashboard Active!\n";
    std::cout << "  Open in your browser:  http://localhost:" << port << "\n";
    std::cout << "  Press Ctrl+C in this terminal to stop the server.\n";
    std::cout << "====================================================================\n\n";

    server.listen("127.0.0.1", port);
}
