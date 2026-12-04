#!/usr/bin/env python3
"""Matrice de traçabilité du lecteur USB : exigence -> tests automatiques et scénarios manuels.

Usage : python tools/gen_traceability.py          (écrit docs/traceability.md)
        python tools/gen_traceability.py --check  (échoue si le fichier n'est plus à jour)
        python tools/gen_traceability.py --profile ui [--check]
            (cahier « Interface définie en JSON et pack binaire » -> docs/traceability_ui_pack.md)

Sources :
- le cahier des charges : liste des exigences (EF-xxx-nn, ENF-nn) et leur intitulé ;
- les tests (tests/*) : la ligne « Exigences couvertes : … » de leur en-tête, et toute
  mention d'un identifiant complet dans le fichier ;
- le tableau des scénarios manuels du §12 du cahier.
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CAHIER = ROOT / "docs" / "Cahier des charges — Lecteur USB dématérialisé.md"
OUTPUT = ROOT / "docs" / "traceability.md"

ID = r"(?:ENF-\d+|EF-[A-Z]+-\d+)"
ID_RE = re.compile(ID)
TITLE = "Matrice de traçabilité du lecteur USB"
SCENARIOS = True


def configure(profile):
    """Profil « ui » : cahier du pack d'interface (identifiants ENF-XXXX-nn, sans scénarios manuels)."""
    global CAHIER, OUTPUT, ID, ID_RE, TITLE, SCENARIOS, NOTES
    if profile != "ui":
        return
    CAHIER = ROOT / "docs" / "Cahier des charges — Interface définie en JSON et pack binaire.md"
    OUTPUT = ROOT / "docs" / "traceability_ui_pack.md"
    ID = r"(?:ENF-[A-Z]+-\d+|EF-[A-Z]+-\d+)"
    ID_RE = re.compile(ID)
    TITLE = "Matrice de traçabilité du pack d'interface"
    SCENARIOS = False
    NOTES = UI_NOTES
TOKEN = re.compile(r"(ENF(?:-[A-Z]+)?|EF-[A-Z]+)-(\d+)(?:/(\d+))?|(?<![\w§.])(à)(?![\w])|(?<![\w.§-])(\d+)(?![\w.])")


def fmt(prefix, number):
    return f"{prefix}-{number:02d}"


def expand(text):
    """Identifiants cités dans un texte : listes, plages « 01 à 06 », « 01/02 »."""
    found = []
    last_end = None
    prefix = None
    last = None
    pending_range = False
    for match in TOKEN.finditer(text):
        gap = text[last_end:match.start()] if last_end is not None else ""
        chained = last_end is not None and re.fullmatch(r"[\s,]*(?:et[\s,]+)?", gap) is not None
        last_end = match.end()
        if match.group(1):
            prefix, number = match.group(1), int(match.group(2))
            if pending_range and chained and last is not None and prefix == prefix:
                found.extend(fmt(prefix, n) for n in range(last + 1, number + 1))
            else:
                found.append(fmt(prefix, number))
                if match.group(3):
                    found.append(fmt(prefix, int(match.group(3))))
                    number = int(match.group(3))
            last = number
            pending_range = False
        elif match.group(4):                       # « à »
            pending_range = prefix is not None and last is not None
            last_end = match.end()
        elif match.group(5) and prefix is not None and last is not None and (chained or pending_range):
            number = int(match.group(5))
            if pending_range:
                found.extend(fmt(prefix, n) for n in range(last + 1, number + 1))
            else:
                found.append(fmt(prefix, number))
            last = number
            pending_range = False
        else:
            prefix = None
            last = None
            pending_range = False
    return found


def requirements():
    titles = {}
    text = CAHIER.read_text(encoding="utf-8")
    for line in text.splitlines():
        match = re.search(r"\*\*(" + ID + r")[ .]\s*([^*]*)\*\*\s*(.*)", line)
        if match:
            title = (match.group(2).strip(" .") or match.group(3)).strip()
            titles.setdefault(match.group(1), title or "")
            continue
        match = re.match(r"\|\s*(ENF-\d+)\s*\|\s*([^|]+)\|", line)
        if match:
            titles.setdefault(match.group(1), match.group(2).strip())
    for identifier in sorted(set(ID_RE.findall(text))):
        titles.setdefault(identifier, "")
    # Un intitulé vide : le début de la phrase qui suit l'identifiant
    for identifier, title in list(titles.items()):
        if title:
            continue
        match = re.search(re.escape(identifier) + r"\.?\s*\**\s*(?:\*([^*]+)\*\s*)?([^.|\n]{8,90})", text)
        titles[identifier] = (match.group(2).strip() if match else "").strip("*: ")
    return titles


def scenarios():
    rows = {}
    text = CAHIER.read_text(encoding="utf-8")
    if not SCENARIOS:
        return rows
    start = text.index("**Scénarios manuels**")
    for line in text[start:].splitlines():
        match = re.match(r"\|\s*(\d+)\s*\|\s*([^|]+)\|\s*([^|]+)\|\s*([^|]+)\|", line)
        if match:
            rows[int(match.group(1))] = (match.group(2).strip(), expand(match.group(4)))
    return rows


def tests():
    """Identifiants couverts par chaque fichier de test."""
    covered = {}
    for path in sorted((ROOT / "tests").iterdir()):
        if path.suffix not in (".cpp", ".sh", ".cmake") or not path.name.startswith("test_"):
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        ids = set()
        # Les premières lignes de commentaires : l'en-tête du test, avec ses plages d'exigences
        head = []
        for line in text.splitlines():
            if re.match(r"\s*(?://|#)", line) or (not line.strip() and head):
                head.append(re.sub(r"^\s*(?://|#)", " ", line))
            elif head:
                break
        ids.update(expand(" ".join(head)))
        ids.update(ID_RE.findall(text))
        if ids:
            covered[path.name] = ids
    return covered


# Exigences vérifiées autrement que par un test automatique, ou pas encore
NOTES = {
    "EF-ANI-08": "par construction : la lecture ne dépend pas de l'animation",
    "EF-INST-02": "liste de contrôle de `publish_windows.ps1`, dépendances de `build_deb.sh`, `install_dependencies.sh`, `THIRD_PARTY.md`",
    "EF-INST-03": "outil `usb_probe`, essayé à chaque jalon ; pas de test automatique",
    "ENF-01": "non mesuré sur la machine de référence",
    "ENF-03": "mesuré au jalon J2 (`docs/REALISATION_USB.md`)",
    "ENF-04": "non vérifié : partage SMB réel",
    "ENF-06": "non vérifié : charge combinée sur une heure",
    "ENF-07": "mesuré au jalon J2 (`docs/REALISATION_USB.md`)",
    "ENF-15": "0 avertissement aux compilations ; AddressSanitizer, UBSan et TSan passés aux jalons J1 à J4",
}


UI_NOTES = {
    "ENF-PERF-01": "mesuré à J2 et J3 (démarrage), non remesuré depuis",
    "ENF-PERF-03": "taille du pack ~14 Mo : voir le compte rendu J8",
    "ENF-PORT-01": "Linux non compilé sur cette machine (WSL) ; chemins en `/` et `cdp::pathFromUtf8` partout",
    "EF-SIG-08": "chemin officiel de `publish_windows.ps1` à essayer avec la clé de l'auteur",
}


def short(title):
    """Début de l'intitulé : la première phrase, sans dépasser 110 caractères."""
    title = re.sub(r"\s+", " ", title).strip()
    sentence = re.split(r"(?<=[a-zé\)])\.\s", title, maxsplit=1)[0]
    return sentence if len(sentence) <= 110 else sentence[:107].rstrip() + "…"


def build():
    titles = requirements()
    manual = scenarios()
    covered = tests()
    by_requirement = {identifier: [] for identifier in titles}
    for name, ids in covered.items():
        for identifier in ids:
            if identifier in by_requirement:
                by_requirement[identifier].append(name)
    by_scenario = {identifier: [] for identifier in titles}
    for number, (_, ids) in manual.items():
        for identifier in ids:
            if identifier in by_scenario:
                by_scenario[identifier].append(number)

    def sort_key(identifier):
        prefix, _, number = identifier.rpartition("-")
        return (prefix.startswith("ENF"), prefix, int(number))

    lines = [
        f"# {TITLE}",
        "",
        "Exigence → tests automatiques (`ctest`) et scénarios manuels (§12 du cahier des charges).",
        "Fichier généré : `python tools/gen_traceability.py` (ne pas le modifier à la main ;",
        "`--check` vérifie qu'il est à jour). Les tests se déclarent par la ligne « Exigences",
        "couvertes » de leur en-tête et par les identifiants cités dans leur code.",
        "",
        "| Exigence | Intitulé | Tests automatiques | Scénarios manuels | Autre vérification |",
        "| --- | --- | --- | --- | --- |",
    ]
    uncovered = []
    for identifier in sorted(titles, key=sort_key):
        files = ", ".join(f"`{name}`" for name in sorted(by_requirement[identifier])) or "—"
        scenes = ", ".join(str(n) for n in sorted(by_scenario[identifier])) or "—"
        title = short(titles[identifier]).replace("|", "/")
        note = NOTES.get(identifier, "")
        lines.append(f"| {identifier} | {title} | {files} | {scenes} | {note} |")
        if not by_requirement[identifier] and not by_scenario[identifier]:
            uncovered.append(identifier)
    total = len(titles)
    with_tests = sum(1 for i in titles if by_requirement[i])
    with_scenes = sum(1 for i in titles if by_scenario[i])
    lines += [
        "",
        f"{total} exigences : {with_tests} avec au moins un test automatique, {with_scenes} avec au moins un scénario",
        f"manuel, {len(uncovered)} sans l'un ni l'autre.",
        "",
        "## Sans test automatique ni scénario manuel",
        "",
    ]
    lines += [f"- {identifier} : {short(titles[identifier])}" + (f" — {NOTES[identifier]}" if identifier in NOTES else "")
              for identifier in sorted(uncovered, key=sort_key)] or ["Aucune."]
    lines += ["", "## Scénarios manuels", ""] if SCENARIOS else [""]
    for number in sorted(manual):
        title, ids = manual[number]
        lines.append(f"{number}. {title} — {', '.join(ids)}")
    lines.append("")
    return "\n".join(lines), uncovered


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    parser.add_argument("--profile", choices=("usb", "ui"), default="usb")
    parser.add_argument("--list-uncovered", action="store_true")
    args = parser.parse_args()
    configure(args.profile)
    content, uncovered = build()
    if args.list_uncovered:
        print("\n".join(uncovered))
        return 0
    if args.check:
        current = OUTPUT.read_text(encoding="utf-8") if OUTPUT.exists() else ""
        if current.replace("\r\n", "\n") != content:
            print(f"{OUTPUT.relative_to(ROOT)} n'est plus à jour : python tools/gen_traceability.py --profile {args.profile}", file=sys.stderr)
            return 1
        return 0
    OUTPUT.write_text(content, encoding="utf-8", newline="\n")
    print(f"{OUTPUT.relative_to(ROOT)} : {len(uncovered)} exigences sans test ni scénario")
    return 0


if __name__ == "__main__":
    sys.exit(main())
