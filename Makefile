# Variables
PACKAGE_NAME = nmea-tcp-server
VERSION = 1.0
ARCH = arm64
BINARY = nmea_tcp_server
SOURCES = nmea_tcp_server.cpp
SYSTEMD_SERVICE = nmea_tcp_server.service
CXX = g++
CXXFLAGS = -std=c++17 -pthread -Wall -Wextra -O3

# Directories
BIN_DIR = $(PACKAGE_NAME)/usr/local/bin
SERVICE_DIR = $(PACKAGE_NAME)/lib/systemd/system
DEBIAN_DIR = $(PACKAGE_NAME)/DEBIAN

# Targets
all: build

build: $(BINARY) package

$(BINARY): $(SOURCES)
	$(CXX) $(CXXFLAGS) $(SOURCES) -o $(BINARY)

package: $(BINARY)
	mkdir -p $(BIN_DIR)
	mv $(BINARY) $(BIN_DIR)/
	mkdir -p $(SERVICE_DIR)
	cp $(SYSTEMD_SERVICE) $(SERVICE_DIR)/
	mkdir -p $(DEBIAN_DIR)
	echo "Package: $(PACKAGE_NAME)" > $(DEBIAN_DIR)/control
	echo "Version: $(VERSION)" >> $(DEBIAN_DIR)/control
	echo "Section: base" >> $(DEBIAN_DIR)/control
	echo "Priority: optional" >> $(DEBIAN_DIR)/control
	echo "Architecture: $(ARCH)" >> $(DEBIAN_DIR)/control
	echo "Depends: " >> $(DEBIAN_DIR)/control
	echo "Maintainer: Darrian <darrian@robco-industries.org>" >> $(DEBIAN_DIR)/control
	echo "Description: Connects to an PA1010D GPS reciever over i2c and serves the NMEA data over a TCP socket" >> $(DEBIAN_DIR)/control
	dpkg-deb --build $(PACKAGE_NAME)

clean:
	rm -rf $(PACKAGE_NAME)
	rm -f $(BINARY)
	rm -f $(OBJECTS)

.PHONY: all build package clean
