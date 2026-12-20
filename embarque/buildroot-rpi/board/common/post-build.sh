#!/bin/sh
# Ajustements du systeme de fichiers cible pour CDPlat-in3D.
set -e
T="$1"

# 1. Pas de console de connexion : l'ecran appartient a l'application
sed -i '/getty/d' "$T/etc/inittab"

# 2. Retire les services inutiles ou geres par cdplat-network
for s in S01syslogd S02klogd S40network S41dhcpcd S45wpa_supplicant S80dhcp-relay S10mdev \
    S50dropbear S70vsftpd; do
    rm -f "$T/etc/init.d/$s"
done

# SSH et FTP sont lances par cdplat-network ; sudo refuse un fichier ouvert a l'ecriture
chmod 0440 "$T/etc/sudoers.d/pi"
chmod 0644 "$T/etc/vsftpd.conf" "$T/etc/vsftpd.userlist"

# 3. Systeme en lecture seule : donnees volatiles dans /run (tmpfs)
rm -rf "$T/var/lib/dhcpcd"
ln -sfn /run/dhcpcd "$T/var/lib/dhcpcd"

rm -rf "$T/var/db/dhcpcd"
mkdir -p "$T/var/db"
ln -sfn /run/dhcpcd-db "$T/var/db/dhcpcd"

# 4. Partition de demarrage visible en lecture seule (wpa_supplicant.conf)
mkdir -p "$T/boot"
grep -q '/boot' "$T/etc/fstab" || \
    echo '/dev/mmcblk0p1  /boot  vfat  ro,noatime  0  0' >> "$T/etc/fstab"

# 5. Point de montage de la partition de donnees (seule zone inscriptible)
mkdir -p "$T/data"
