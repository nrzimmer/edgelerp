CFLAGS ?= -O2 -Wall -Wextra
LDLIBS = -lX11 -lXi -lXrandr
edgelerp: edgelerp.c
install: edgelerp
	install -Dm755 $< $(HOME)/.local/bin/$<
.PHONY: install
