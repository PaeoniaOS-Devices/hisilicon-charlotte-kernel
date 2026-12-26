# SPDX-License-Identifier: GPL-2.0-only
#
# Build the optional ION compatibility module against the target kernel tree.
# Set KDIR to the prepared build tree for the UOS 5.10.97 kernel.

KDIR ?= /lib/modules/$(shell uname -r)/build

.PHONY: all clean
all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
