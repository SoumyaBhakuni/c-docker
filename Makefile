# Makefile

CC = gcc
CFLAGS = -Wall -Wextra -std=c99

# All 3 source files
SRCS = main.c process.c cgroups.c
OBJS = $(SRCS:.c=.o)

# The target executable
c-docker: $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o c-docker

# Rule to compile .c files into .o files
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# Clean rule
clean:
	rm -f c-docker $(OBJS)