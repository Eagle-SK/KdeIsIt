# KdeIsIt

**Lightning-fast file search by name for KDE Plasma.**
Type a few letters and every matching file and folder on your disk appears instantly —
in the spirit of [Everything](https://www.voidtools.com/) on Windows, but native to KDE.

![KdeIsIt searching for “invoice”](docs/screenshots/search.png)

*[Slovenská verzia nižšie](#po-slovensky)*

## Why “KdeIsIt”?

In Slovak, *„kde je to?“* means *“where is it?”* — exactly the question this program
answers. Written as **KdeIsIt** it also reads as *“KDE is it”*: a file finder that feels
like part of the KDE desktop.

## Features

- **Instant results while you type** — hundreds of thousands of files are searched in a
  few milliseconds (≈ 5 ms for 477 000 files on an ordinary laptop).
- **Always up to date** — the index follows changes on disk live (fanotify/inotify),
  without administrator rights. On start it loads the saved index in a fraction of a
  second and refreshes it in the background.
- **Native KDE application** — Qt 6 and KDE Frameworks 6: file-type icons, *Open*,
  *Open With…*, *Show in Folder*, *Copy*, *Move to Trash*, *Properties*, drag and drop
  to other applications, configurable keyboard shortcuts.
- **Dolphin integration**
  - right-click a folder → **Search in This Folder (KdeIsIt)**;
  - type `kdeisit:/invoice` (or `kdeisit:/invoice?folder=/home/you/Documents`) into
    Dolphin's location bar and the results appear as a normal folder — with previews,
    copying, renaming and everything else Dolphin can do. The same address works in the
    Open/Save dialogs of all KDE applications.
- **Search syntax** — several words (all must match), whole-path search, case-sensitive
  search and regular expressions; filters like `ext:pdf`, `size:>10mb`, `dm:today`,
  `infolder:"/home/you/Pictures"`.
- **Sort by name, folder, size or date** — sorting is done by the engine, so it stays
  instant even with a million results.
- **Remote disks are left alone** — network mounts (sshfs, SMB, autofs) are not crossed
  by default and are never woken up.
- **Translations** — English, Slovak, Czech, German, Polish, Hungarian and Ukrainian;
  common texts come from KDE's own translations in 90+ languages.

![Searching only in one folder](docs/screenshots/folder.png)

## Installation

### Ubuntu / Kubuntu (26.04 and newer)

Download the `.deb` package from the [latest release](https://github.com/Eagle-SK/KdeIsIt/releases/latest)
and install it:

```sh
sudo apt install ./kdeisit_*_amd64.deb
```

Then start **KdeIsIt** from the application menu. Tip: in *System Settings → Keyboard →
Shortcuts* add KdeIsIt and give it a global shortcut such as <kbd>Meta</kbd>+<kbd>F</kbd>.

### Building from source

Requirements: CMake, Extra CMake Modules, Qt 6, KDE Frameworks 6 (CoreAddons, Config,
I18n, XmlGui, DBusAddons, KIO, WidgetsAddons), GLib/GIO, Pango, PCRE2 and ICU.
On Ubuntu/Kubuntu:

```sh
sudo apt install build-essential cmake ninja-build extra-cmake-modules gettext \
    qt6-base-dev libglib2.0-dev libpango1.0-dev libpcre2-dev libicu-dev \
    libkf6coreaddons-dev libkf6config-dev libkf6i18n-dev libkf6xmlgui-dev \
    libkf6dbusaddons-dev libkf6kio-dev libkf6widgetsaddons-dev

cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release
cmake --build build
sudo cmake --install build
```

To build a `.deb` package instead of installing: `cd build && cpack`.

## How it works

KdeIsIt keeps the names of all files and folders in a compact in-memory index and
searches it on all CPU cores. The index is saved to `~/.local/share/kdeisit/` so the
next start is immediate, and a file-system monitor keeps it current while KdeIsIt runs.
Only one instance runs at a time; Dolphin's `kdeisit:/` address and other tools ask that
instance over D-Bus, so the index exists in memory only once. If KdeIsIt is not running,
it is started in the background automatically.

Settings live in `~/.config/kdeisitrc` (group `[Index]`: `Includes`, `ExcludePatterns`,
`ExcludeHidden`, `OneFileSystem`, `Monitor`); a settings window is planned.

## Credits

The search engine of KdeIsIt started as a fork of the core of
**[FSearch](https://github.com/cboxdoerfer/fsearch)** by Christian Boxdörfer and
contributors. FSearch inspired this project and gave it an excellent foundation; since
then KdeIsIt has been developed independently — the KDE application, the Dolphin
integration and changes to the engine are our own. See [NOTICE](NOTICE).

## License

GNU General Public License version 2 or (at your option) any later version — see
[LICENSE](LICENSE).

© 2026 Jozef Martinský

---

## Po slovensky

**KdeIsIt** je bleskové vyhľadávanie súborov podľa názvu pre KDE Plasma. Stačí napísať
pár písmen a okamžite sa zobrazia všetky súbory a priečinky, ktoré im zodpovedajú — v
duchu programu Everything vo Windows, ale ako natívna aplikácia KDE.

![KdeIsIt po slovensky](docs/screenshots/slovak.png)

**Prečo KdeIsIt?** Názov je slovné „kde je to?“ — presne otázka, na ktorú program
odpovedá. Zároveň sa dá čítať po anglicky ako „KDE is it“.

**Čo vie:**

- výsledky už počas písania, aj pri stovkách tisíc súborov (okolo 5 ms);
- index sa priebežne aktualizuje bez práv správcu;
- otvorenie, „Otvoriť pomocou…“, zobrazenie v priečinku, kopírovanie, kôš, vlastnosti,
  ťahanie súborov do iných aplikácií;
- v Dolphine pravý klik na priečinok → **Hľadať v tomto priečinku (KdeIsIt)**, alebo do
  adresného riadka `kdeisit:/faktúra` — výsledky sa zobrazia ako bežný priečinok, aj
  v oknách Otvoriť/Uložiť všetkých aplikácií KDE;
- sieťové disky (sshfs, SMB) sa predvolene neprechádzajú ani neprebúdzajú;
- slovenčina, čeština, angličtina, nemčina, poľština, maďarčina a ukrajinčina.

**Inštalácia:** balík `.deb` pre Ubuntu/Kubuntu 26.04 a novšie je v časti
[Releases](https://github.com/Eagle-SK/KdeIsIt/releases/latest)
(`sudo apt install ./kdeisit_*_amd64.deb`). Zostavenie zo zdrojových kódov je opísané
vyššie v časti *Building from source*.

Vyhľadávací engine vychádza z jadra programu FSearch (Christian Boxdörfer), za čo
autorovi ďakujeme. Licencia GPL-2.0-or-later.
