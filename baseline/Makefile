obj-m := simplebuf.o

KDIR := /home/tinhthien/linux-5.15.163

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean
