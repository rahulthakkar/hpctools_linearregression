CC = gcc
CFLAGS = -std=c17 -Wall -Wextra -O2 -MMD -MP
LDLIBS = -lm
CPPFLAGS = -D_XOPEN_SOURCE=700

TARGET = linreg
SOURCES = linreg.c gaussian.c gemm.c gemv.c rng.c
OBJECTS = $(SOURCES:.c=.o)
DEPS = $(OBJECTS:.o=.d)

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJECTS)
	$(CC) $(LDFLAGS) -o $@ $(OBJECTS) $(LDLIBS)

%.o: %.c
	$(CC) $(CPPFLAGS) $(CFLAGS) -c $< -o $@

clean:
	$(RM) $(TARGET) $(OBJECTS) $(DEPS)

-include $(DEPS)