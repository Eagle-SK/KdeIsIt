# KdeIsIt

**Lightning-fast file search by name for KDE Plasma.**
Type a few letters and every matching file and folder on your disk appears instantly —
in the spirit of [Everything](https://www.voidtools.com/) on Windows, but native to KDE.

![KdeIsIt searching for “invoice”](docs/screenshots/search.png)

**[Download](https://github.com/Eagle-SK/KdeIsIt/releases/latest)** — `.deb` packages for
Ubuntu / Kubuntu **26.04 and newer** and for **Debian 13**, and a **Flatpak** for everything
else, including Ubuntu 24.04, Linux Mint 22 and Debian 12 —
[which file and how to install](#installation) · *[Slovenská verzia nižšie](#po-slovensky)*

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
- **Network drives too, without crawling them** — for sshfs drives a small
  `kdeisit-server` on the server keeps the index and KdeIsIt downloads it (rsync over SSH,
  same login as sshfs); other network drives (SMB, NFS) can be indexed periodically while
  they are mounted. Network mounts are never crawled over the network, watched or woken up.
- **Translations** — English, Slovak, Czech, German, Polish, Hungarian and Ukrainian;
  common texts come from KDE's own translations in 90+ languages.

![Searching only in one folder](docs/screenshots/folder.png)

## Installation

KdeIsIt needs Qt 6.5 or newer and KDE Frameworks 6 — the libraries of Plasma 6.

A `.deb` package only installs on the release it was built for (and newer ones of the same
family), so the release is part of the file name. Pick yours in the
[latest release](https://github.com/Eagle-SK/KdeIsIt/releases/latest):

| Your system | File |
| --- | --- |
| Ubuntu / Kubuntu 26.04 and newer, and systems based on them | `kdeisit_<version>_ubuntu26.04_amd64.deb` |
| Debian 13 (trixie), LMDE 7 | `kdeisit_<version>_debian13_amd64.deb` |
| anything else: Ubuntu 24.04, Linux Mint 22, Debian 12, Fedora … | `kdeisit_<version>_x86_64.flatpak` — [see below](#flatpak-ubuntu-2404-linux-mint-22-debian-12-and-others) |

Install it with `apt`, which also downloads the libraries it needs:

```sh
sudo apt install ./kdeisit_*_ubuntu26.04_amd64.deb     # or ./kdeisit_*_debian13_amd64.deb
```

`dpkg -i` does not download dependencies and stops with a dependency error; if that
happened, `sudo apt -f install` finishes the installation. The `kdeisit-server_…` files in
the release are something else — an optional part for [network drives](#network-drives).

Then start **KdeIsIt** from the application menu. Tip: in *System Settings → Keyboard →
Shortcuts* add KdeIsIt and give it a global shortcut such as <kbd>Meta</kbd>+<kbd>F</kbd>.

### Flatpak (Ubuntu 24.04, Linux Mint 22, Debian 12 and others)

Ubuntu 24.04, Linux Mint 22 and Debian 12 have no KDE Frameworks 6 (and only Qt 6.4), so
the `.deb` packages cannot be installed there. The Flatpak brings its own KDE libraries
and runs on any distribution with Flatpak:

```sh
flatpak install --user ./kdeisit_*_x86_64.flatpak
```

The first install downloads the KDE runtime from Flathub (several hundred MB, shared with
other KDE Flatpaks). Linux Mint has Flatpak and Flathub ready; on other systems set them up
first — [flathub.org/setup](https://flathub.org/setup).

The Flatpak searches your home folder and other disks just like the `.deb`, and *Move to
Trash* uses your normal trash. What it cannot do is add the **Dolphin integration** — the
right-click menu and the `kdeisit:/` address — because Dolphin cannot load plugins from a
Flatpak. Also, like every Flatpak app, it opens files through the desktop portal, which
asks which application to use the first few times you open a given file type and remembers
the choice after that. On Plasma 6 systems with a `.deb` available, prefer the `.deb`.

### Other distributions, building from source

Any distribution with Plasma 6 (Qt 6.5+, KDE Frameworks 6) can build KdeIsIt from source.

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

### Network drives

KdeIsIt never walks a network drive over the network. Instead:

- **sshfs drives** (found automatically in `/etc/fstab` and among mounted drives): install
  `kdeisit-server` on the server. It indexes the folders locally, follows changes live
  and saves the index. Every 5 minutes KdeIsIt downloads the changes with `rsync` over SSH,
  using the user, port and key options of the sshfs mount, and shows the files under the
  local mount point — even when the drive is not mounted. Only the SSH port is used, so
  no firewall change is needed; the sshfs login must work with a key, without a password.

  On the server (Ubuntu 24.04 or 26.04 — the `kdeisit-server_*.deb` from
  [Releases](https://github.com/Eagle-SK/KdeIsIt/releases), no Qt or KDE needed):

  ```sh
  sudo apt install ./kdeisit-server_*_amd64.deb
  sudoedit /etc/kdeisit/server.conf        # section [user] with Folders=…
  sudo systemctl enable --now kdeisit-server@user
  ```

  `user` is the account computers log in with over sshfs. The service runs as that user,
  so the index lists only the file names that user can see; it is stored in
  `/var/lib/kdeisit/user/index.db`, readable only by that user. People with different
  rights on one server get one service each. The folders must be the ones the computers
  mount. Building only the server from source: `cmake -B build -DKDEISIT_SERVER_ONLY=ON`.
- **Other network drives** (SMB, NFS…): list them in `~/.config/kdeisitrc`, group
  `[Remote]`, `CrawlPaths=/path/one,/path/two`. They are indexed once an hour
  (`CrawlInterval`, seconds), only while mounted.

Other `[Remote]` keys: `Enabled` (default `true`), `Interval` (download interval, default
300 s), `ServerIndex` (path of the index on the server, default `/var/lib/kdeisit/%u/index.db`,
`%u` = sshfs user).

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
- aj sieťové disky bez prechádzania cez sieť: pri sshfs si index vytvorí malý
  `kdeisit-server` priamo na serveri a KdeIsIt si ho sťahuje, ostatné sieťové disky (SMB)
  sa môžu indexovať pravidelne, keď sú pripojené; nikdy sa neprebúdzajú;
- slovenčina, čeština, angličtina, nemčina, poľština, maďarčina a ukrajinčina.

**Inštalácia:** v časti [Releases](https://github.com/Eagle-SK/KdeIsIt/releases/latest)
je balík `kdeisit_<verzia>_ubuntu26.04_amd64.deb` pre Ubuntu/Kubuntu 26.04 a novšie
a `kdeisit_<verzia>_debian13_amd64.deb` pre Debian 13 a LMDE 7. Inštaluje sa cez
`sudo apt install ./kdeisit_*_ubuntu26.04_amd64.deb` (apt si sám stiahne potrebné knižnice,
`dpkg -i` nie). Pre Ubuntu 24.04, Linux Mint 22, Debian 12 a ostatné distribúcie je
v tom istom vydaní Flatpak `kdeisit_<verzia>_x86_64.flatpak`: inštaluje sa cez
`flatpak install --user ./kdeisit_*_x86_64.flatpak` a pri prvej inštalácii si z Flathubu
stiahne knižnice KDE. Vyhľadáva rovnako, len bez integrácie s Dolphinom (pravý klik,
adresa `kdeisit:/`) a pri prvých otvoreniach daného typu súboru sa systém spýta, akou
aplikáciou ho otvoriť (tak to majú všetky aplikácie vo Flatpaku). Zostavenie zo zdrojových kódov je opísané vyššie v časti
*Other distributions, building from source*.

Vyhľadávací engine vychádza z jadra programu FSearch (Christian Boxdörfer), za čo
autorovi ďakujeme. Licencia GPL-2.0-or-later.
