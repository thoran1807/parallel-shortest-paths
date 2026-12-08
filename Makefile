CC ?= cc
CFLAGS = -std=c17 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -Wshadow -Werror -O2 -g -pthread
LDFLAGS = -pthread

# make SANITIZE=address,undefined   or   make SANITIZE=thread
ifdef SANITIZE
CFLAGS += -fsanitize=$(SANITIZE) -fno-sanitize-recover=all -fno-omit-frame-pointer
LDFLAGS += -fsanitize=$(SANITIZE)
endif

BUILD = build
SOURCES = $(wildcard src/*.c)
OBJECTS = $(SOURCES:src/%.c=$(BUILD)/%.o)

.PHONY: all test bench clean

all: sssp

sssp: $(OBJECTS)
	$(CC) $(LDFLAGS) -o $@ $^

$(BUILD)/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -MMD -MP -c -o $@ $<

test: sssp
	python3 -m unittest discover -s tests -v

# Needs matplotlib. Rewrites docs/results.md and the plots.
bench: sssp
	python3 bench/run.py

clean:
	rm -rf $(BUILD) sssp

-include $(OBJECTS:.o=.d)
