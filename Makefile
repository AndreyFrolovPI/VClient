CXX = g++
CPPFLAGS = -Iinclude -MMD -MP
CXXFLAGS = -std=c++17 -Wall -Wextra -Wpedantic -O2
LDLIBS = -lcrypto

TARGET = client
SOURCES = $(wildcard src/*.cpp)
OBJECTS = $(patsubst src/%.cpp,build/%.o,$(SOURCES))
TEST_OBJECTS = build/unit_tests.o build/UserInterface.o build/ConfigReader.o \
               build/DataReader.o build/DataWriter.o build/Authenticator.o

.PHONY: all clean help test functional docs

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

build/%.o: src/%.cpp | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

build:
	mkdir -p build

build/unit_tests.o: tests/unit_tests.cpp | build
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -UNDEBUG -c $< -o $@

build/unit_tests: $(TEST_OBJECTS)
	$(CXX) $(LDFLAGS) $^ $(LDLIBS) -o $@

test: build/unit_tests
	./build/unit_tests

build/functional_tests: tests/functional/main.cpp tests/functional/stand.h | build
	$(CXX) $(CXXFLAGS) $(LDFLAGS) $< -o $@

functional: $(TARGET) build/functional_tests
	./build/functional_tests

docs: export VCLIENT_SYSTEM_HEADERS = -isystem$(shell $(CXX) -print-file-name=include)
docs:
	doxygen Doxyfile
	@echo "Документация готова. Откройте docs/html/index.html"

help: $(TARGET)
	./$(TARGET) -h

clean:
	rm -rf build $(TARGET)

-include $(OBJECTS:.o=.d) build/unit_tests.d
