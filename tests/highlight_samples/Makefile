# a comment
CC := gcc
FLAGS = -O2 $(shell pkg-config --cflags x) \
	-Wall
.PHONY: all clean
all: main.o
	@$(CC) $(FLAGS) -o $@ $<
%.o: %.c
	$(CC) -c $< # not a make comment
ifeq ($(OS),Linux)
include other.mk
endif
