# Morpho MSO 1300-E3 Fingerprint Unlock for Linux

A modern, 64-bit (`x86_64`) standalone driver and PAM biometric unlock utility for legacy Morpho / Sagem MSO 1300-E3 fingerprint sensors on modern Linux environments (Fedora, Ubuntu, Debian, Arch, KDE Plasma, etc.).

---

## 📁 Project Structure

```text
mso-fingerprint-unlock/
├── Makefile            # Single-command build file
├── install.sh          # Automated installation script
├── README.md           # Documentation & PAM setup guide
├── udev/
│   └── 70-morpho.rules # USB udev rule (Vendor ID 225d)
├── include/            # C Header files
├── src/
│   ├── libMSO/         # Core Morpho biometric SDK logic (64-bit)
│   ├── libMSOComm/     # USB & Serial driver communications
│   └── main.c          # mso_unlock CLI application
└── bin/
    └── mso_unlock      # Compiled standalone executable
```

---

## ⚡ Prerequisites

Install required dependencies (`libusb-compat-0.1` and `gcc`):

### Fedora / RHEL:
```bash
sudo dnf install gcc libusb-compat-0.1-devel
```

### Ubuntu / Debian:
```bash
sudo apt update && sudo apt install build-essential libusb-dev
```

### Arch Linux:
```bash
sudo pacman -S gcc libusb-compat
```

---

## 🚀 Quick Setup & Installation

Run the installation script:
```bash
./install.sh
```

Or build and install manually:
```bash
make
sudo cp udev/70-morpho.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules && sudo udevadm trigger
sudo cp bin/mso_unlock /usr/local/bin/mso_unlock
sudo chmod +x /usr/local/bin/mso_unlock
```

---

## 📖 Usage Guide

### 1. Initialize Database on Device
*(Only needed once)*
```bash
mso_unlock --init-db
```

### 2. Enroll Your Fingerprint
Enroll a fingerprint under your Linux username:
```bash
mso_unlock --enroll $USER
```
*Follow the interactive instructions ("Place finger on sensor...", "Remove finger...", etc.)*.

### 3. Test Fingerprint Scanning
Test identifying your finger:
```bash
mso_unlock --identify
```
If your finger is recognized, it outputs `[MATCH] Fingerprint matched user: 'your_user'` and exits with status `0`.

### 4. List Enrolled Fingerprints Status
```bash
mso_unlock --list
```

### 5. Erase All Fingerprints
```bash
mso_unlock --erase
```

---

## 🔒 KDE Lock Screen / PAM Integration

To enable fingerprint unlock for KDE Plasma (or PAM login):

1. Open `/etc/pam.d/kde` (or `/etc/pam.d/kscreenlocker`):
```bash
sudo nano /etc/pam.d/kde
```

2. Add `auth sufficient` at the **top** of the `auth` section:
```pam
auth sufficient pam_exec.so stdout /usr/local/bin/mso_unlock --identify
auth        substack      password-auth
auth        include       postlogin
```

3. Save the file. Lock your screen with <kbd>Super</kbd> + <kbd>L</kbd> and touch your enrolled finger to unlock instantly!
