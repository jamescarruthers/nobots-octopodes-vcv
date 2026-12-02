# Path to the Rack SDK. Override on the command line: make RACK_DIR=/path/to/Rack-SDK
RACK_DIR ?= ../Rack-SDK

FLAGS +=
CFLAGS +=
CXXFLAGS +=
LDFLAGS +=

SOURCES += $(wildcard src/*.cpp)

DISTRIBUTABLES += res
DISTRIBUTABLES += $(wildcard LICENSE*)

include $(RACK_DIR)/plugin.mk

# Logic tests: links against the SDK's libRack and runs each module's process().
tests/logic_test: tests/logic_test.cpp $(wildcard src/*.cpp src/*.hpp)
	$(CXX) -std=c++11 -I$(RACK_DIR)/include -I$(RACK_DIR)/dep/include $< -o $@ -L$(RACK_DIR) -lRack -Wl,-rpath,$(RACK_DIR)

.PHONY: test
test: tests/logic_test
	./tests/logic_test
