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
    FAKE_DB="$work/db" DEBCONF_MODULE="$work/confmodule" CDP_CONF_DIR="$work/etc" CDP_ETAT_DIR="$work/etat" \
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
expect "pays=FR " "defauts"

# Pays tiré de la langue du système à la première installation
reset
LC_ALL= LANG=fr_BE.UTF-8 run config
run postinst
expect "pays=BE " "langue"

# Pays choisi et langue qui en découle
lang() { cat "$work/etc/langue"; }
check_country() {
    reset
    printf '%s' "$1" > "$work/db/cdplat-in3d_radio-pays"
    run postinst
    expect "pays=$1 " "pays $1"
    [ "$(lang)" = "$2" ] || { echo "ECHEC langue $1 : $(lang)" >&2; failures=$((failures + 1)); }
}
check_country BE fr
check_country US en
# Valeur invalide : France
reset
printf 'France' > "$work/db/cdplat-in3d_radio-pays"
run postinst
expect "pays=FR " "invalides"
[ "$(lang)" = "fr" ] || { echo "ECHEC langue par defaut" >&2; failures=$((failures + 1)); }

# Réinstallation : les réglages AAC ajoutés à la main sont conservés, les anciens réglages de
# façade sont abandonnés
reset
mkdir -p "$work/etc"
printf 'facade=2
finition=argent
pays=CA
decodeurs_aac=gstreamer
' > "$work/etc/webradio.conf"
LC_ALL= LANG=fr_BE.UTF-8 run config
run postinst
expect "pays=CA decodeurs_aac=gstreamer " "reinstallation"
[ "$(lang)" = "fr" ] || { echo "ECHEC langue du Canada" >&2; failures=$((failures + 1)); }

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

# Les modèles déclarent toutes les questions posées
for name in radio-pays usb-contact; do
    cat "$source_dir/installer/debian/templates" "$source_dir/installer/debian/templates.pays" |
        tr -d '\r' | grep -qx "Template: cdplat-in3d/$name" ||
        { echo "ECHEC modele absent : $name" >&2; failures=$((failures + 1)); }
done

[ "$failures" -eq 0 ] && echo "debconf : tout est conforme"
exit "$failures"
