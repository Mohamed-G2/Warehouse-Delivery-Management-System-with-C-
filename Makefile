CXX := g++
CXXFLAGS := -std=c++17 -O2 -Wall -Wextra -Iinclude

SRCS := src/InventoryItem.cpp \
        src/Order.cpp \
        src/Vehicle.cpp \
        src/Warehouse.cpp \
        src/Event.cpp \
        src/Simulator.cpp \
        src/ConsoleUI.cpp \
        src/WebServer.cpp \
        src/main.cpp

ifeq ($(OS),Windows_NT)
    TARGET := warehouse_sim.exe
    LDFLAGS := -lws2_32
else
    TARGET := warehouse_sim
    LDFLAGS :=
endif

.PHONY: all clean run web silent

all: $(TARGET)

$(TARGET): $(SRCS)
	$(CXX) $(CXXFLAGS) $(SRCS) -o $(TARGET) $(LDFLAGS)

run: $(TARGET)
	./$(TARGET)

web: $(TARGET)
	./$(TARGET) --web 8080

silent: $(TARGET)
	./$(TARGET) --silent samples/sample_full_scenario.txt output.txt

clean:
	rm -f $(TARGET) output.txt
