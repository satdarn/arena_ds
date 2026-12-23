CC      = gcc
CFLAGS  = -Wall -Wextra -Wno-sign-compare -g -O0 -Iinclude -I.
LDFLAGS = 

TARGET  = bin/arena_ds

SRCS    = $(shell find src -name "*.c" -type f)

OBJS    = $(patsubst src/%.c, obj/%.o, $(SRCS))

DEPS    = $(OBJS:.o=.d)

all: $(TARGET)

debug: CFLAGS += -fsanitize=address -pg
debug: LDFLAGS += -fsanitize=address 
debug: $(TARGET)

$(TARGET): $(OBJS)
	@mkdir -p bin
	$(CC) $(CFLAGS) $(OBJS) $(LDFLAGS) -o $(TARGET)

obj/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c $< -o $@

run: $(TARGET)
	./$(TARGET) $(input)

clean:
	rm -f $(OBJS) $(DEPS) $(TARGET)

distclean:
	rm -rf obj/ bin/



-include $(DEPS)

.PHONY: all debug clean distclean run help
