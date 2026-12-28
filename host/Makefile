CFLAGS ?= -O2 -Wall
D := ../components/rovo_tts
rovo: rovo_cli.c $(D)/rovo_tts.c $(D)/rovo_params.h $(D)/include/rovo_tts.h
	$(CC) $(CFLAGS) -I$(D)/include -I$(D) -o $@ rovo_cli.c $(D)/rovo_tts.c -lm
clean:
	rm -f rovo
