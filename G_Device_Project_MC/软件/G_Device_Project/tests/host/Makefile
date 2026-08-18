CC ?= gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Werror -DHOST_TEST -I../../Core/Inc
SRC = test_measure.c ../../Core/Src/fft_engine.c ../../Core/Src/calibration.c ../../Core/Src/interference.c ../../Core/Src/measure.c
all: test_measure

test_measure: $(SRC)
	$(CC) $(CFLAGS) $(SRC) -lm -o $@

run: test_measure
	./test_measure

clean:
	rm -f test_measure
