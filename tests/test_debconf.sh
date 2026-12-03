#!/bin/sh
# Scripts debconf du paquet avec un faux debconf : valeurs par défaut, choix,
# valeurs invalides, réinstallation et réglages ajoutés à la main
# Exigences couvertes : EF-INST-01 (question usb-contact, usb.conf, réinstallation, purge)
# Usage : sh tests/test_debconf.sh <dépôt>
set -eu

source_dir="$1"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
failures=0

# Faux module : les réponses sont des fichiers de $work/db
cat > "$work/confmodule" <<'EOF'
db_dir="$FAKE_DB"
key() { printf '%s' "$1" | tr '/' '_'; }
db_get() { RET=""; if [ -f "$db_dir/$(key "$1")" ]; then RET=$(cat "$db_dir/$(key "$1")"); else return 1; fi; }
db_set() { printf '%s' "$2" > "$db_dir/$(key "$1")"; }
db_fget() { RET=false; if [ -f "$db_dir/$(key "$1").seen" ]; then RET=true; fi; }
db_input() { :; }
db_go() { :; }
db_purge() { :; }
EOF

run() {
    FAKE_DB="$work/db" DEBCONF_MODULE="$work/confmodule" CDP_CONF_DIR="$work/etc" \
        sh "$source_dir/installer/debian/$1" configure
}

expect() {
    actual=$(cat "$work/etc/webradio.conf" | tr '\n' ' ')
    if [ "$actual" != "$1" ]; then
        echo "ECHEC $2 : '$actual' au lieu de '$1'" >&2
        failures=$((failures + 1))
    fi
}

reset() {
    rm -rf "$work/db" "$work/etc"
    mkdir -p "$work/db"
}

# Défauts, sans réponse ni langue connue
reset
LANG=C LC_ALL= run config
LANG=C LC_ALL= run postinst
expect "facade=1 finition=champagne pays=FR " "defauts"

# Pays tiré de la langue du système à la première installation
reset
LC_ALL= LANG=fr_BE.UTF-8 run config
run postinst
expect "facade=1 finition=champagne pays=BE " "langue"

# Chaque choix, puis valeurs invalides
reset
printf '3' > "$work/db/cdplat-in3d_radio-facade"
printf 'noir' > "$work/db/cdplat-in3d_radio-finition"
printf 'CH' > "$work/db/cdplat-in3d_radio-pays"
run postinst
expect "facade=3 finition=noir pays=CH " "choix"
printf '9' > "$work/db/cdplat-in3d_radio-facade"
printf 'or' > "$work/db/cdplat-in3d_radio-finition"
printf 'France' > "$work/db/cdplat-in3d_radio-pays"
run postinst
expect "facade=1 finition=champagne pays=FR " "invalides"

# Réinstallation : le fichier, même modifié à la main, est la proposition ; les
# réglages AAC sont conservés
reset
mkdir -p "$work/etc"
printf 'facade=2\nfinition=argent\npays=CA\ndecodeurs_aac=gstreamer\n' > "$work/etc/webradio.conf"
LC_ALL= LANG=fr_BE.UTF-8 run config
run postinst
expect "facade=2 finition=argent pays=CA decodeurs_aac=gstreamer " "reinstallation"
[ "$(cat "$work/etc/finition")" = "champagne" ] || { echo "ECHEC finition du lecteur" >&2; failures=$((failures + 1)); }

# Adresse de contact du lecteur USB (EF-INST-01, EF-COV-10) : écrite dans usb.conf
usb_contact() {
    sed -n 's/^contact=//p' "$work/etc/usb.conf" | tr -d '\r'
}
expect_contact() {
    actual=$(usb_contact)
    if [ "$actual" != "$1" ]; then
        echo "ECHEC contact $2 : '$actual' au lieu de '$1'" >&2
        failures=$((failures + 1))
    fi
}
# Sans réponse : le fichier existe, contact vide (l'adresse a été demandée)
reset
LANG=C LC_ALL= run config
run postinst
[ -f "$work/etc/usb.conf" ] || { echo "ECHEC usb.conf absent" >&2; failures=$((failures + 1)); }
expect_contact "" "defaut"
# Adresses valides
for address in moi@exemple.org a.b+c@sous.domaine.fr; do
    reset
    printf '%s' "$address" > "$work/db/cdplat-in3d_usb-contact"
    run postinst
    expect_contact "$address" "valide $address"
done
# Adresses refusées : espace, deux arobases, sans point, point en bordure
for address in "pas valide" "a@@d.fr" "a@b" "@d.fr" "a@.fr" "a@d." "nom@d.fr "; do
    reset
    printf '%s' "$address" > "$work/db/cdplat-in3d_usb-contact"
    run postinst
    expect_contact "" "invalide [$address]"
done
# Réinstallation : la valeur de usb.conf est la proposition, même modifiée à la main
reset
mkdir -p "$work/etc"
printf 'contact=manuel@exemple.org\n' > "$work/etc/usb.conf"
run config
run postinst
expect_contact "manuel@exemple.org" "reinstallation"
# Désinstallation complète : usb.conf supprimé
sed -e "s#/etc/cdplat-in3d#$work/etc#g" -e "s#/usr/share/debconf/confmodule#$work/absent#g" "$source_dir/installer/debian/postrm" > "$work/postrm"
sh "$work/postrm" purge
[ ! -e "$work/etc/usb.conf" ] || { echo "ECHEC usb.conf conserve apres purge" >&2; failures=$((failures + 1)); }

# Type d'écran et main (format compact, mode pile) : affichage.conf
reset
run config
run postinst
[ "$(grep -v '^#' "$work/etc/affichage.conf" | tr '\n' ' ')" = "ecran=4-3 main=droite " ] ||
    { echo "ECHEC affichage par defaut" >&2; failures=$((failures + 1)); }
for pair in "16-9 gauche" "16-10 droite" "4-3 gauche"; do
    set -- $pair
    reset
    printf '%s' "$1" > "$work/db/cdplat-in3d_ecran"
    printf '%s' "$2" > "$work/db/cdplat-in3d_main"
    run postinst
    [ "$(grep -v '^#' "$work/etc/affichage.conf" | tr '\n' ' ')" = "ecran=$1 main=$2 " ] ||
        { echo "ECHEC affichage $pair" >&2; failures=$((failures + 1)); }
done
# Valeurs invalides : retour aux défauts
reset
printf '21-9' > "$work/db/cdplat-in3d_ecran"
printf 'ambidextre' > "$work/db/cdplat-in3d_main"
run postinst
[ "$(grep -v '^#' "$work/etc/affichage.conf" | tr '\n' ' ')" = "ecran=4-3 main=droite " ] ||
    { echo "ECHEC affichage invalide" >&2; failures=$((failures + 1)); }
# Réinstallation : le fichier, même modifié à la main, est la proposition
reset
mkdir -p "$work/etc"
printf 'ecran=16-9
main=gauche
' > "$work/etc/affichage.conf"
run config
run postinst
[ "$(grep -v '^#' "$work/etc/affichage.conf" | tr '\n' ' ')" = "ecran=16-9 main=gauche " ] ||
    { echo "ECHEC affichage reinstallation" >&2; failures=$((failures + 1)); }
# Désinstallation complète : affichage.conf supprimé
sed -e "s#/etc/cdplat-in3d#$work/etc#g" -e "s#/usr/share/debconf/confmodule#$work/absent#g" "$source_dir/installer/debian/postrm" > "$work/postrm"
sh "$work/postrm" purge
[ ! -e "$work/etc/affichage.conf" ] || { echo "ECHEC affichage.conf conserve apres purge" >&2; failures=$((failures + 1)); }

# Les modèles déclarent toutes les questions posées
for name in finition ecran main radio-facade radio-finition radio-pays usb-contact; do
    cat "$source_dir/installer/debian/templates" "$source_dir/installer/debian/templates.pays" |
        tr -d '\r' | grep -qx "Template: cdplat-in3d/$name" ||
        { echo "ECHEC modele absent : $name" >&2; failures=$((failures + 1)); }
done

[ "$failures" -eq 0 ] && echo "debconf : tout est conforme"
exit "$failures"
