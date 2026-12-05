#!/bin/sh
# Vygeneruje šablónu po/kdeisit.pot z textov v kóde a doplní nové texty do
# existujúcich prekladov po/<jazyk>/kdeisit.po.
# Texty i18nd("kio6", …) sa neextrahujú (-k vypne predvolené kľúčové slová) — preklad dodá KDE.
# Nový jazyk: mkdir po/de && msginit -i po/kdeisit.pot -o po/de/kdeisit.po -l de
set -e
cd "$(dirname "$0")/.."
xgettext --from-code=UTF-8 -C --kde -ci18n -k \
    -ki18n:1 -ki18nc:1c,2 -ki18np:1,2 -ki18ncp:1c,2,3 \
    --package-name=kdeisit --msgid-bugs-address=martinsky@speedex.sk \
    -o po/kdeisit.pot src/app/*.cpp src/kio/*.cpp
# text menu z XMLGUI súboru (<text context="…">…</text>)
sed -n 's/.*<text context="\([^"]*\)">\([^<]*\)<\/text>.*/\1\t\2/p' src/app/*.rc |
while IFS="$(printf '\t')" read -r ctx txt; do
    txt=$(printf '%s' "$txt" | sed 's/&amp;/\&/g')
    printf '\nmsgctxt "%s"\nmsgid "%s"\nmsgstr ""\n' "$ctx" "$txt" >> po/kdeisit.pot
done
msguniq -o po/kdeisit.pot po/kdeisit.pot
for po in po/*/kdeisit.po; do
    msgmerge -q --update --backup=none "$po" po/kdeisit.pot
    printf '%s: ' "$po"; msgfmt --statistics -o /dev/null "$po"
done
