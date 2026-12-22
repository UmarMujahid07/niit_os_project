CXX := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -pthread
TARGET := niit_os
SOURCE := niit_os.cpp

.PHONY: all clean
all: $(TARGET)

$(TARGET): $(SOURCE)
	$(CXX) $(CXXFLAGS) $(SOURCE) -o $(TARGET)

clean:
	rm -f $(TARGET)
