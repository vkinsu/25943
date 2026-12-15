CFLAGS ?= -std=c17 -Wall -Wextra -Wpedantic

PROGRAMS = server30 client30

.PHONY: all clean

all: $(PROGRAMS)

$(PROGRAMS): %: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)

clean:
	$(RM) $(PROGRAMS)

