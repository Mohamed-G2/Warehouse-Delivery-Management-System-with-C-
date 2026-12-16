#include "ConsoleUI.h"
#include "Simulator.h"
#include "WebServer.h"

#include <iostream>
#include <string>

static void printUsage(const char* prog) {
    std::cout << "Usage:\n"
              << "  " << prog << "                                        (Interactive startup menu)\n"
              << "  " << prog << " --web [port] [--input <file>]          (Start local Web Dashboard, default port 8080)\n"
              << "  " << prog << " --interactive <input.txt> [output.txt] (Console step-by-step mode)\n"
              << "  " << prog << " --silent <input.txt> [output.txt]      (Console silent mode)\n"
              << "  " << prog << " --help                                 (Show this help)\n";
}

int main(int argc, char* argv[]) {
    Simulator sim;
    ConsoleUI ui;

    // CLI Mode Handling
    if (argc > 1) {
        std::string flag = argv[1];
        if (flag == "--help" || flag == "-h") {
            printUsage(argv[0]);
            return 0;
        }
        if (flag == "--silent" || flag == "-s") {
            std::string inputFile = (argc >= 3) ? argv[2] : "samples/sample_full_scenario.txt";
            std::string outputFile = (argc >= 4) ? argv[3] : "output.txt";
            ui.runSilentMode(sim, inputFile, outputFile);
            return 0;
        }
        if (flag == "--interactive" || flag == "-i") {
            std::string inputFile = (argc >= 3) ? argv[2] : "samples/sample_full_scenario.txt";
            std::string outputFile = (argc >= 4) ? argv[3] : "output.txt";
            ui.runInteractiveMode(sim, inputFile, outputFile);
            return 0;
        }
        if (flag == "--web" || flag == "-w") {
            int port = 8080;
            std::string initialInput = "samples/sample_full_scenario.txt";

            for (int i = 2; i < argc; ++i) {
                std::string arg = argv[i];
                if (arg == "--input" && i + 1 < argc) {
                    initialInput = argv[++i];
                } else {
                    try {
                        port = std::stoi(arg);
                    } catch (...) {
                        // Ignore non-numeric tokens
                    }
                }
            }

            std::string err;
            if (sim.loadFromFile(initialInput, err)) {
                std::cout << "[Web Mode] Preloaded default scenario: " << initialInput << "\n";
            } else {
                std::cout << "[Web Mode] Ready (select a sample or upload a .txt file in the browser).\n";
            }

            WebServer server(sim, "web", "samples", "output.txt");
            server.start(port);
            return 0;
        }

        std::cerr << "Unknown option: " << flag << "\n";
        printUsage(argv[0]);
        return 1;
    }

    // Default Startup Menu
    while (true) {
        int choice = ui.promptStartupMenu();
        if (choice == 1) {
            std::string err;
            if (sim.loadFromFile("samples/sample_full_scenario.txt", err)) {
                std::cout << "[Web Mode] Preloaded: samples/sample_full_scenario.txt\n";
            }
            WebServer server(sim, "web", "samples", "output.txt");
            server.start(8080);
            break;
        } else if (choice == 2) {
            std::string inputFile = ui.promptInputFilePath();
            ui.runInteractiveMode(sim, inputFile, "output.txt");
        } else if (choice == 3) {
            std::string inputFile = ui.promptInputFilePath();
            ui.runSilentMode(sim, inputFile, "output.txt");
        } else if (choice == 4) {
            std::cout << "Goodbye!\n";
            break;
        } else {
            std::cout << "Invalid choice. Please enter 1, 2, 3, or 4.\n";
        }
    }

    return 0;
}
