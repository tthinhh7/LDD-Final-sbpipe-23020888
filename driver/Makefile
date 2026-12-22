obj-m := sbpipe.o
KDIR ?= /lib/modules/$(shell uname -r)/build
all:
	$(MAKE) CC=x86_64-linux-gnu-gcc -C $(KDIR) M=$(CURDIR) modules
clean:
	$(MAKE) CC=x86_64-linux-gnu-gcc -C $(KDIR) M=$(CURDIR) clean
