#!/usr/bin/env bash
# Contrôle d'un paquet .deb : chaque bibliothèque liée (NEEDED) par ses binaires doit venir d'un
# paquet déclaré dans Depends, directement ou par les dépendances de celui-ci, ou être embarquée.
# À lancer sur une machine qui porte les bibliothèques de l'architecture du paquet (hôte de
# compilation pour amd64 et arm64 par multiarch, chroot Raspberry Pi OS pour armhf :
#   tools/pios_armhf.sh run /work/tools/verifier_dependances.sh /work/cdplat-in3d_X_armhf.deb).
# Ne voit pas les bibliothèques ouvertes à l'exécution (dlopen) : SDL charge EGL/GLES, par exemple.
# Usage : tools/verifier_dependances.sh <paquet.deb>
# Code de sortie : 0 tout est couvert, 1 sinon
set -euo pipefail

deb="${1:?Usage : $0 <paquet.deb>}"
[ -f "$deb" ] || { echo "Erreur : $deb introuvable" >&2; exit 2; }
arch="$(dpkg-deb -f "$deb" Architecture)"
case "$arch" in
    amd64) triplet=x86_64-linux-gnu ;;
    arm64) triplet=aarch64-linux-gnu ;;
    armhf) triplet=arm-linux-gnueabihf ;;
    *) echo "Erreur : architecture $arch non prise en charge" >&2; exit 2 ;;
esac

work="$(mktemp -d /tmp/cdplat-in3d-verif.XXXXXX)"
trap 'rm -rf "$work"' EXIT
dpkg-deb -x "$deb" "$work"

# Paquets nommés dans Depends, puis leur fermeture transitoire (Depends et Pre-Depends)
declare -A couvert
pile=()
noms() { tr ',|' '\n\n' | sed -E 's/\([^)]*\)//g; s/^ *//; s/ *$//; s/:any$//' | grep -v '^$' || true; }
while IFS= read -r p; do pile+=("$p"); done < <(dpkg-deb -f "$deb" Depends | noms)
declare -A direct
for p in "${pile[@]}"; do direct[$p]=1; done
while [ "${#pile[@]}" -gt 0 ]; do
    p="${pile[-1]}"; unset 'pile[-1]'
    [ -z "${couvert[$p]:-}" ] || continue
    couvert[$p]=1
    # Plusieurs architectures possibles : on prend celle du paquet, sinon n'importe laquelle
    for q in "$p:$arch" "$p"; do
        if dpkg-query -W -f='${Pre-Depends}, ${Depends}\n' "$q" >/dev/null 2>&1; then
            while IFS= read -r d; do pile+=("$d"); done \
                < <(dpkg-query -W -f='${Pre-Depends}, ${Depends}\n' "$q" | noms)
            break
        fi
    done
done

manque=0
total=0
declare -A vu
while IFS= read -r -d '' f; do
    [ "$(head -c4 "$f" | od -An -c | tr -d ' ')" = '177ELF' ] || continue
    for soname in $(readelf -d "$f" 2>/dev/null | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p'); do
        [ -z "${vu[$soname]:-}" ] || continue
        vu[$soname]=1
        total=$((total + 1))
        # Embarquée dans le paquet ?
        if [ -n "$(find "$work" -name "$soname" -print -quit)" ]; then
            printf '  %-28s embarquée\n' "$soname"; continue
        fi
        chemin=""
        for dir in "/usr/lib/$triplet" "/lib/$triplet" /usr/lib /lib; do
            [ -e "$dir/$soname" ] && { chemin="$dir/$soname"; break; }
        done
        if [ -z "$chemin" ]; then
            printf '  %-28s ABSENTE de cette machine (non vérifiable)\n' "$soname"; manque=1; continue
        fi
        propre="$(dpkg -S "$(readlink -f "$chemin")" 2>/dev/null | head -1 | sed 's/: .*//')"
        [ -n "$propre" ] || propre="$(dpkg -S "$chemin" 2>/dev/null | head -1 | sed 's/: .*//')"
        propre="${propre%%:*}"
        if [ -z "$propre" ]; then
            printf '  %-28s aucun paquet ne la fournit\n' "$soname"; manque=1
        elif [ -n "${direct[$propre]:-}" ]; then
            printf '  %-28s %s (Depends)\n' "$soname" "$propre"
        elif [ -n "${couvert[$propre]:-}" ]; then
            printf '  %-28s %s (indirect)\n' "$soname" "$propre"
        else
            printf '  %-28s %s NON DÉCLARÉ\n' "$soname" "$propre"; manque=1
        fi
    done
done < <(find "$work" -type f -print0)

echo "$total bibliothèques examinées pour $deb ($arch)"
[ "$manque" -eq 0 ] && echo "Dépendances : complètes" || echo "Dépendances : INCOMPLÈTES"
exit "$manque"
