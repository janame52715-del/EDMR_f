# Common Library Makefile

CC = gcc
CXX = g++
CFLAGS = -Wall -Wextra -O2 -std=c++17 -fPIC
INCLUDES = -I. -I/opt/intel/sgxsdk/include
LIBS = -lopencv_core -lopencv_imgproc -lssl -lcrypto -lpthread

# Source files
SOURCES = RBTreeNode.cpp RBTreeSearch.cpp
OBJECTS = $(SOURCES:.cpp=.o)

# Target library
TARGET = libcommon.a

# Default target
all: $(TARGET)

# Build the static library
$(TARGET): $(OBJECTS)
	ar rcs $(TARGET) $(OBJECTS)

# Compile source files
%.o: %.cpp
	$(CXX) $(CFLAGS) $(INCLUDES) -c $< -o $@

# Clean build files
clean:
	rm -f $(OBJECTS) $(TARGET)

# Install
install: $(TARGET)
	cp $(TARGET) /usr/local/lib/
	cp *.h /usr/local/include/

.PHONY: all clean install
