CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -Werror -std=c11 -D_GNU_SOURCE
PREFIX ?= /usr/local

CORE_SRCS = src/mso_unlock_core.c
CORE_HDRS = src/mso_unlock_core.h

CLI_TARGET = mso-unlock
CLI_SRCS = src/mso_unlock_cli.c $(CORE_SRCS)

PAM_TARGET = pam_mso_unlock.so
PAM_SRCS = src/pam_mso_unlock.c $(CORE_SRCS)

all: $(CLI_TARGET) $(PAM_TARGET)

$(CLI_TARGET): $(CLI_SRCS) $(CORE_HDRS)
	$(CC) $(CFLAGS) -o $@ $(CLI_SRCS) -lusb-1.0

$(PAM_TARGET): $(PAM_SRCS) $(CORE_HDRS)
	$(CC) $(CFLAGS) -fPIC -shared -o $@ $(PAM_SRCS) -lpam -lusb-1.0

install: all
	install -Dm0755 $(CLI_TARGET) $(DESTDIR)$(PREFIX)/bin/$(CLI_TARGET)
	install -Dm0755 $(PAM_TARGET) $(DESTDIR)/lib/security/$(PAM_TARGET)
	install -Dm0644 /dev/null $(DESTDIR)/etc/mso_unlock.conf

clean:
	rm -f $(CLI_TARGET) $(PAM_TARGET)

.PHONY: all install clean
