# Makefile for Test Suite: I2C RTC
# Links with rtc.c from nextp8-bsp

ifndef NEXTP8_BSP
$(error Set NEXTP8_BSP to the path to the nextp8 BSP)
endif

EXTRA_OBJS = rtc.o

TIMEOUT = 2000
export TIMEOUT

include ../Makefile.common

# Append after Makefile.common sets base values
CPPFLAGS += -I$(NEXTP8_BSP)/include -I$(NEXTP8_BSP)/src
CFLAGS += -DROM

rtc.o: $(NEXTP8_BSP)/src/rtc.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c $< -o $@
