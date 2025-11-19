# STO Storage Component Makefile

CC = gcc
CXX = g++
CFLAGS = -Wall -Wextra -O2 -std=c++17
INCLUDES = -I../common -I/opt/intel/sgxsdk/include
LIBS = -lopencv_core -lopencv_imgproc -lssl -lcrypto -lpthread

# Source files from original project
COMMON_SOURCES = ../common/RBTreeNode.cpp ../common/RBTreeSearch.cpp
STO_SOURCES = App/App.cpp App/StorageService.cpp App/IndexManager.cpp App/EncryptionHandler.cpp App/HttpServer.cpp App/StorageApi.cpp
SOURCES = $(COMMON_SOURCES) $(STO_SOURCES)

# Object files
OBJECTS = $(SOURCES:.cpp=.o)

# Target executables
TARGET = app
TEST_TARGET = test_sto

# Default target: only build main app
all: $(TARGET)

# Build the main application
$(TARGET): $(OBJECTS)
	$(CXX) $(OBJECTS) -o $(TARGET) $(LIBS)

# Optional: build the test program manually with `make test`
test: $(TEST_TARGET)

$(TEST_TARGET): test_sto.o
	$(CXX) test_sto.o $(COMMON_SOURCES:.cpp=.o) App/StorageService.o App/IndexManager.o App/EncryptionHandler.o -o $(TEST_TARGET) $(LIBS)

# Compile source files
%.o: %.cpp
	$(CXX) $(CFLAGS) $(INCLUDES) -c $< -o $@

# Clean build files
clean:
	rm -f $(OBJECTS) $(TARGET) $(TEST_TARGET) test_sto.o

# Install
install: $(TARGET)
	cp $(TARGET) /usr/local/bin/sto-service

.PHONY: all clean install


