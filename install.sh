#!/bin/bash
set -e

echo "=========================================================="
echo " Morpho MSO 1300-E3 Fingerprint Unlock Installer"
echo "=========================================================="

# 1. Build binary
echo "[1/3] Building mso_unlock binary..."
make clean
make

# 2. Install udev rules
echo "[2/3] Installing udev rules (/etc/udev/rules.d/70-morpho.rules)..."
sudo cp udev/70-morpho.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
sudo udevadm trigger

# 3. Install binary
echo "[3/4] Installing binary to /usr/local/bin/mso_unlock..."
sudo cp bin/mso_unlock /usr/local/bin/mso_unlock
sudo chmod +x /usr/local/bin/mso_unlock

# 4. Install default config file if missing
echo "[4/4] Installing configuration file (/etc/mso_unlock.conf)..."
if [ ! -f /etc/mso_unlock.conf ]; then
    sudo cp mso_unlock.conf /etc/mso_unlock.conf
    echo "      Created /etc/mso_unlock.conf"
else
    echo "      /etc/mso_unlock.conf already exists, keeping existing config."
fi

echo ""
echo "=========================================================="
echo " Installation Complete!"
echo "=========================================================="
echo ""
echo "Usage Instructions:"
echo "  1. Enroll your fingerprint:"
echo "     mso_unlock --enroll \$USER"
echo ""
echo "  2. Test identification:"
echo "     mso_unlock --identify"
echo ""
echo "  3. Configure KDE Lock Screen (PAM):"
echo "     Add the following line to /etc/pam.d/kde at the top of the auth section:"
echo "     auth sufficient pam_exec.so stdout /usr/local/bin/mso_unlock --identify"
echo ""
