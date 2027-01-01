# Standalone server for the web interface: Python and zedit_web.c, without Max

PYTHON_CONFIG ?= python3-config
BUILD ?= .
SPORE = ../../../thirdparty/spore

CFLAGS = -Wall -Wextra -O2 -I.. -I$(SPORE)/include $(shell $(PYTHON_CONFIG) --includes)
LDFLAGS = $(shell $(PYTHON_CONFIG) --ldflags --embed)

TARGET = $(BUILD)/test-server
SOURCES = test-server.c ../zedit_web.c $(addprefix $(SPORE)/src/, buf.c http.c json.c server.c static.c)
HEADERS = ../zedit_web.h $(wildcard $(SPORE)/include/*.h $(SPORE)/src/*.h)

all: $(TARGET)

$(TARGET): $(SOURCES) $(HEADERS)
	$(CC) $(CFLAGS) $(SOURCES) $(LDFLAGS) -o $@

clean:
	rm -f $(TARGET)

run: $(TARGET)
	$(TARGET)

.PHONY: all clean run
