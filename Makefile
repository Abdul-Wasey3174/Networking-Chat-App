# ============================================================
# Makefile — PA4: Unix Talk Application (mytalk)
# ============================================================
#
# Targets:
#   all     Build the mytalk executable (default)
#   debug   Build with AddressSanitizer + debug symbols
#   clean   Remove compiled output
#   help    Show usage instructions
#
# Usage:
#   make           # compile normally
#   make debug     # compile with sanitisers
#   make clean     # remove binaries
# ============================================================

CC      = gcc
TARGET  = mytalk
SRC     = mytalk.c

# --- Production flags ---
CFLAGS  = -Wall -Wextra -Wpedantic -std=c99 -pthread

# --- Debug flags ---
DEBUG_CFLAGS = $(CFLAGS) -g -O0 \
               -fsanitize=address,undefined \
               -fno-omit-frame-pointer

# Default target
.PHONY: all
all: $(TARGET)

$(TARGET): $(SRC)
	$(CC) $(CFLAGS) -o $@ $^
	@echo "Build successful: ./$(TARGET)"

# Debug build
.PHONY: debug
debug: $(SRC)
	$(CC) $(DEBUG_CFLAGS) -o $(TARGET)_debug $^
	@echo "Debug build successful: ./$(TARGET)_debug"

# Remove compiled output
.PHONY: clean
clean:
	rm -f $(TARGET) $(TARGET)_debug *.o
	@echo "Cleaned."

# Help / usage
.PHONY: help
help:
	@echo "-----------------------------------------------"
	@echo "  mytalk — Unix Talk Application"
	@echo "-----------------------------------------------"
	@echo "  make          Build mytalk"
	@echo "  make debug    Build with AddressSanitizer"
	@echo "  make clean    Remove binaries"
	@echo ""
	@echo "  Run as receiver  : ./mytalk <port>"
	@echo "  Run as initiator : ./mytalk <ip> <port>"
	@echo "-----------------------------------------------"
