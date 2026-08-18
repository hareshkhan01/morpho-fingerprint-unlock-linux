# morpho-fingerprint-unlock-linux

Standalone C application and PAM bridge for Morpho MSO 1300-E3 USB biometric sensors on 64-bit Linux.

## Features

- Multi-finger enrollment per user with automatic duplicate suffixing (for example: `hkhan`, `hkhan_2`, `hkhan_thumb`).
- Configurable matching engine with `strict`, `user`, and `any` verification modes.
- System-wide (`/etc/mso_unlock.conf`) and local configuration support (`./mso_unlock.conf` or `MSO_UNLOCK_CONF`).
- Full name & GECOS token parsing from `/etc/passwd` for Linux user validation.
- PAM bridge for lock screen/authentication workflows (including KDE lockscreen PAM stacks).
- Makefile-based build requiring only `libusb-1.0`, PAM headers, and standard C libraries.

## Build

```bash
make
```

Build outputs:

- `mso-unlock` (standalone CLI)
- `pam_mso_unlock.so` (PAM module)

## Configuration

Config keys (in `/etc/mso_unlock.conf` or local override):

```ini
verification_mode=user
enrollment_file=/var/lib/mso_unlock/enrollments.db
usb_vendor_id=0x079b
usb_product_id=0x0024
```

`verification_mode` values:

- `strict` → match only `<linux-user>` exactly.
- `user` → match `<linux-user>` and `<linux-user>_*` identities.
- `any` → match any enrolled identity.

## CLI usage

```bash
mso-unlock show-config
mso-unlock check-sensor
mso-unlock enroll <user-or-gecos-token> <fingerprint-token> [finger-suffix]
mso-unlock verify <linux-user> <fingerprint-token>
```

Environment variable `MSO_UNLOCK_SKIP_USB=1` can be used for non-hardware test runs.

## PAM usage example

Add to a PAM service file (example):

```pam
auth sufficient pam_mso_unlock.so config=/etc/mso_unlock.conf
```

The module prompts for a fingerprint token and validates it using the selected verification mode and enrollment database.
