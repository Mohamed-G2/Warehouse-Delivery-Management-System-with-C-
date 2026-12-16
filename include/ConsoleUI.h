#ifndef CONSOLE_UI_H
#define CONSOLE_UI_H

#include "Simulator.h"
#include <string>

/**
 * ConsoleUI
 * ---------
 * Handles formatted terminal visualization for:
 *  - Interactive Mode (press Enter to advance one timestep at a time)
 *  - Silent Mode (executes simulation immediately and writes output.txt)
 *  - Startup mode selection menu
 */
class ConsoleUI {
public:
    void printBanner() const;
    int promptStartupMenu() const;
    std::string promptInputFilePath() const;

    void printTimestepSnapshot(const Simulator& sim) const;
    void printFinalSummary(const Simulator& sim, const std::string& outputFile) const;

    void runInteractiveMode(Simulator& sim,
                            const std::string& inputFile,
                            const std::string& outputFile) const;
    void runSilentMode(Simulator& sim,
                       const std::string& inputFile,
                       const std::string& outputFile) const;
};

#endif // CONSOLE_UI_H
