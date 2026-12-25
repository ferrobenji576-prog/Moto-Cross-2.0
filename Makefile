EE_BIN  = moto_ps2.elf
EE_OBJS = main.o
EE_LIBS = -lgskit -ldmakit -lpng -lz -lpad -lm

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal

clean:
	rm -f *.elf *.o
