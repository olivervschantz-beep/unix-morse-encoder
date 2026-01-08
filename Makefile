CC      := gcc
CFLAGS  := -std=c99 -Wall -Wextra -pedantic -O2
OBJ     := as1.o morse.o
PROGRAM := as1

all: $(PROGRAM)

$(PROGRAM): $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

as1.o: as1.c morse.h
morse.o: morse.c morse.h

clean:
	rm -f $(OBJ) $(PROGRAM)
