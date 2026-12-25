CXX      = g++
CXXFLAGS = -std=c++17 -O2 -Wall -Wextra -Isrc

ifeq ($(OS),Windows_NT)
    LDFLAGS = -lws2_32
    TARGET  = leaderboard.exe
    TEST_BIN = tests.exe
    RM      = del /Q
else
    LDFLAGS = -pthread
    TARGET  = leaderboard
    TEST_BIN = tests
    RM      = rm -f
endif

all: $(TARGET)

$(TARGET): src/main.cpp src/Server.h src/Storage.h src/Auth.h src/Models.h src/MaxHeap.h src/HashTable.h src/sha256.h
	$(CXX) $(CXXFLAGS) src/main.cpp -o $(TARGET) $(LDFLAGS)

test: tests.cpp src/HashTable.h src/MaxHeap.h src/Models.h src/Auth.h src/sha256.h
	$(CXX) $(CXXFLAGS) tests.cpp -o $(TEST_BIN)
	./$(TEST_BIN)

clean:
	$(RM) $(TARGET) $(TEST_BIN)

.PHONY: all test clean
