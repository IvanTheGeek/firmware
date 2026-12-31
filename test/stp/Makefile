CC      ?= cc
SRCROOT  = ../..
CFLAGS   = -std=c11 -g -O1 -Wall -Wextra -Werror -Wno-unused-parameter -Wno-unknown-pragmas \
           -Wno-pointer-sign \
           -fpack-struct=1 \
           -DRTLP_HOST_TEST \
           -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer \
           -include ../sdcc_shim.h -I../stub -I$(SRCROOT) -I$(SRCROOT)/om -I$(SRCROOT)/httpd -I$(SRCROOT)/uip -Ibuild/om
ifeq ($(findstring clang,$(shell $(CC) --version 2>/dev/null)),)
CFLAGS  += -Wno-builtin-declaration-mismatch
endif
LDFLAGS  = -fsanitize=address,undefined

FIRMWARE = $(SRCROOT)/rtl837x_stp.c $(SRCROOT)/timer.c
SRCS = stp_sim.c $(FIRMWARE)

all: build/stp_sim build/stp_net
	./build/stp_sim
	./build/stp_net

verbose: build/stp_sim
	./build/stp_sim -v

# the object model's tables (om_get_stp's state structs), state.sched's rows
# from test/'s scheduler build, as test_om has them
SCHED_OM = ../build/sched_core/om/state_sched.py
$(SCHED_OM):
	$(MAKE) -C .. build/sched_core/om/state_sched.py
build/om/om_gen.h: $(wildcard $(SRCROOT)/schema/*.py) $(SRCROOT)/schema/registry.txt $(SRCROOT)/tools/om_gen.py $(SCHED_OM)
	mkdir -p build/om
	python3 $(SRCROOT)/tools/om_gen.py -s $(SRCROOT)/schema -s ../build/sched_core/om -o build/om > /dev/null

build/stp_sim: $(SRCS) $(SRCROOT)/rtl837x_stp.h build/om/om_gen.h
	$(CC) $(CFLAGS) $(SRCS) -o $@ $(LDFLAGS)

# One switch of stp_net is the firmware as a library. Each switch has a file of its own, since a library that is loaded
# twice still has its variables once.
build/switch-a.so: net_switch.c stp_net.h $(SRCS) $(SRCROOT)/rtl837x_stp.h build/om/om_gen.h
	$(CC) $(CFLAGS) -fPIC -fvisibility=hidden -shared net_switch.c $(FIRMWARE) -o $@ $(LDFLAGS)
	for s in b c d e f g; do cp $@ build/switch-$$s.so; done

build/stp_net: stp_net.c stp_net.h build/switch-a.so
	$(CC) $(CFLAGS) stp_net.c -o $@ $(LDFLAGS) -ldl

clean:
	rm -rf build

.PHONY: all verbose clean
