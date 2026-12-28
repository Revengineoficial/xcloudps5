# xcloudps5 / GR33N-PS5 v3.0 (GPL-3.0) — Single-ELF Makefile
CC      ?= gcc
PYTHON  ?= python3
CFLAGS  ?= -O2 -Wall -Wextra -Werror -std=c11 -I../deps/cjson
SRCS    := xcloudps5_server.c embedded_assets.c ../deps/cjson/cJSON.c

.PHONY: all windows ps5 embed clean

embed:
	$(PYTHON) generate_embedded.py

embedded_assets.c embedded_assets.h: generate_embedded.py ../cloud_catalog.json ../web/index.html ../web/styles.css ../web/app.js ../assets/icon0.png ../assets/bg_hero.jpg
	$(PYTHON) generate_embedded.py

all: embedded_assets.c xcloudps5_server.c
	$(CC) $(CFLAGS) -pthread $(SRCS) -lm -o xcloudps5_server

windows: embedded_assets.c xcloudps5_server.c
	$(CC) $(CFLAGS) $(SRCS) -lws2_32 -o xcloudps5_server.exe

ps5: embedded_assets.c xcloudps5_server.c
ifndef PS5_PAYLOAD_SDK
	$(error Defina PS5_PAYLOAD_SDK (ex.: export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk))
endif
	$(PS5_PAYLOAD_SDK)/bin/prospero-clang -O2 -Wall -Wextra -std=c11 -I../deps/cjson -DPS5_PAYLOAD_SDK $(SRCS) -lm -o xcloudps5_server.elf

clean:
	rm -f xcloudps5_server xcloudps5_server.exe xcloudps5_server.elf
