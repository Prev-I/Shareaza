# Shareaza as a protocol oracle

How to run two Shareaza clients under Wine on Linux or WSL2: the official 2.7.10.2 that most of the
G2 network runs, and this fork's build (2.8.1.0 in `previ.17`, 2.8.0.0 in `previ.16`, 2.7.11.10 in `previ.15`, 2.7.11.9 in `previ.14`, 2.7.11.8 in `previ.13`, 2.7.11.7 in `previ.12`, 2.7.11.6 in `previ.11`, 2.7.11.5 in `previ.10`, 2.7.11.4 in `previ.9`, 2.7.11.3 in `previ.8`, 2.7.11.2 in `previ.7`, 2.7.11.1 in `previ.6`, 2.7.11.0 in `previ.5`, 2.7.10.6 before). With both installed, a GWebCache such as
[`gwc-edge`](https://github.com/gnutella2-community/gwc-edge) can be exercised against real clients.

`.github/workflows/oracle-wine.yml` checks these steps on `ubuntu-24.04` ([its runs](https://github.com/gnutella2-community/Shareaza/actions/workflows/oracle-wine.yml)). The results below come from runs on 2026-10-24 and 2026-10-25 with Wine 9.0 (`9.0~repack-4build3`) and winetricks 20240105. [Run 40138506381](https://github.com/gnutella2-community/Shareaza/actions/runs/40138506381) is the first that ran `docs/oracle-prepare.sh` itself.

| | Status |
|---|---|
| Silent install of both x64 clients, Wine 9.0 with `vcrun2022` | **tested** |
| [Preparing a prefix](#preparing-a-prefix-isolated-and-unattended) with `docs/oracle-prepare.sh`, then starting the client | **tested**, against a stub cache on `127.0.0.1`. Covered: no dialogs at start, the client starts connecting, the stub is the only discovery service it queries, it makes no update check, and it exits by itself on `WM_CLOSE` after saving. Not covered: other traffic (UPnP, DHT, direct connects) is off by configuration only, and nothing watches the network for it. |
| `client=` and user agent per client | **tested** ([table](#which-client-is-which-in-the-caches-logs)) |
| Data file locations | **tested** |
| Downloading the fork's x64 installer from its latest release and checking it against `SHA256SUMS.txt` | **tested** since 2026-10-25, with the same URLs and check as below; earlier runs used the tag build's artifact |
| Interactive installs, the GUI steps (Discovery window, Add Service dialog), `gwc:` links | untested: they come from the source (`Res/Default.xml`, `Shareaza.rc`, `DlgURLAction.cpp`) |
| Win32 builds, WSL2, Wine versions other than 9.0 | untested |

> **Do not leave these clients unattended on the live G2 network.** A [static audit](SECURITY-AUDIT.md)
> of the code added since the original project found three problems. All three are in code that
> came after 2.7.10.2, so they affect this fork's build; going by the source, not the official one:
> - HTTPS that never verifies certificates (fixed from `previ.4` on, which uses Schannel, see
>   [below](#https-in-the-fork));
> - a probable remote crash from a single packet, sent over UDP by any IPv4 peer or over TCP by a
>   connected neighbour (fixed from `previ.2` on);
> - IPv6 paths that bypass the ban list (fixed from `previ.2` on, and IPv6 is opt-in from `previ.5`).
>
> The 2.7.10.2 code itself, from 2017, was not reviewed.
>
> A client is exposed as soon as it listens on a public interface, before it has discovered
> anything. What [preparing a prefix](#preparing-a-prefix-isolated-and-unattended) does and does
> not isolate is spelled out there.

## The two clients

| Prefix | Installer | Where it comes from | SHA-256 |
|---|---|---|---|
| `~/.wine-shareaza-sf` | `Shareaza_2.7.10.2_x64.exe` | [SourceForge, Shareaza-2.7.10.2](https://sourceforge.net/projects/shareaza/files/Shareaza/Shareaza-2.7.10.2/) | `d6ff141d69a3af53f8f7547b40e308a4e2aa4818eeb28da827d7545165ef3051`, as SourceForge publishes it |
| `~/.wine-shareaza-previ` | `iShareaza_<version>_x64_Release_<build date>.exe` | this fork's [releases](https://github.com/gnutella2-community/Shareaza/releases), tagged `v<version>-previ.N`, currently [`v2.8.1.0-previ.17`](https://github.com/gnutella2-community/Shareaza/releases/tag/v2.8.1.0-previ.17), numbered 2.8.1.0, the first whose *Add Service…* dialog accepts web caches at `https://` addresses and the first that checks for new versions by default; `previ.16`, numbered 2.8.0.0, was the first of the 2.8 Gnutella line and the first with the vendor code `RAZC`; `previ.15` was numbered 2.7.11.10; `previ.14`, numbered 2.7.11.9, was the first built with SQLite 3.55.0 and Boost 1.87.0; `previ.13`, numbered 2.7.11.8, was the first whose installer names Prev-I as its publisher and links to this repository; `previ.12`, numbered 2.7.11.7, was a security release that bounded how GGEP items are read and how much each one-shot zlib inflate may produce; `previ.11`, numbered 2.7.11.6, was the first whose own update download is not blocked by IP lists or security rules; `previ.10`, numbered 2.7.11.5, was the first with subscribable IP lists; `previ.9`, numbered 2.7.11.4, was the first to publish debug symbols (PDB) beside each installer and the first with local crash and hang diagnostics, off by default (see [Local diagnostics](DIAGNOSTICS.md)); `previ.8` was numbered 2.7.11.3 and was the first with a build provenance attestation and the first published as an immutable release (see [Download and verify](../README.md#download-and-verify) in the README); `previ.7` was the first real release build (earlier ones are alpha builds that warn at every start), and the first whose installer keeps the update-check setting and makes one Windows Firewall rule for Private and Domain networks (with its default *firewall* task); `previ.6` was numbered 2.7.11.1; `previ.5` was the only one numbered 2.7.11.0 (earlier ones are 2.7.10.6), and the first without BugSplat and with IPv6 off by default (see [IPv6 in the fork](#ipv6-in-the-fork)); `previ.4` was the first whose HTTPS downloads go over Schannel and check the server certificate (see [HTTPS in the fork](#https-in-the-fork)), and the first to build miniupnpc 2.3.3; `previ.3` the first to need Windows 10 and to fetch a current VC++ runtime when the installed one is missing or older than 14.44; `previ.2` the first with the fixes for audit findings 3 to 5. A new tag first makes a draft, which only the repository owner can download until it is published. | in the release's `SHA256SUMS.txt` |

Each client gets its own prefix, for three reasons:
- **Same registry key.** Both clients keep their settings under `HKCU\Software\Shareaza\Shareaza`,
  so in one prefix they would overwrite each other.
- **Same data folder.** Both use the same `%APPDATA%\Shareaza` folder.
- **The installer deletes files.** In the folder it installs into, it deletes every top-level
  `*.exe`, `*.dll`, `*.dat` and `*.xml` (`setup/scripts/main.iss`, `[InstallDelete]`).

## Installing

Install **silently**:
- **An interactive install starts Shareaza at the end.** The *Launch Shareaza* box is ticked by
  default, so the client starts with the stock list of about twenty public discovery services.
- **The QuickStart wizard then connects.** Its last page is set to connect by default
  (`WizardFinishedPage.cpp`), so the client is on the live network before you have prepared the
  prefix.
- **A silent install never launches it** (`skipifsilent`).

```bash
# Wine with 32-bit support: the Inno Setup installers are 32-bit even for x64 builds.
sudo dpkg --add-architecture i386
sudo apt-get update
sudo apt-get install --no-install-recommends wine wine64 wine32:i386 winetricks cabextract

# Official 2.7.10.2
mkdir -p ~/Downloads
curl -fLo ~/Downloads/Shareaza_2.7.10.2_x64.exe \
  https://downloads.sourceforge.net/project/shareaza/Shareaza/Shareaza-2.7.10.2/Shareaza_2.7.10.2_x64.exe
echo 'd6ff141d69a3af53f8f7547b40e308a4e2aa4818eeb28da827d7545165ef3051  Shareaza_2.7.10.2_x64.exe' \
  | (cd ~/Downloads && sha256sum -c)
export WINEPREFIX=~/.wine-shareaza-sf WINEARCH=win64
wineboot --init && wineserver --wait
winetricks -q isolate_home     # no links to your home folders: see below
winetricks -q vcrun2022
wine ~/Downloads/Shareaza_2.7.10.2_x64.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-
wineserver --wait

# This fork's build, from release v2.8.1.0-previ.17
base=https://github.com/gnutella2-community/Shareaza/releases/download/v2.8.1.0-previ.17
curl -fLo ~/Downloads/iShareaza_2.8.1.0_x64_Release_2027-01-02.exe "$base/iShareaza_2.8.1.0_x64_Release_2027-01-02.exe"
curl -fLo ~/Downloads/SHA256SUMS.txt "$base/SHA256SUMS.txt"
(cd ~/Downloads && sha256sum -c --ignore-missing SHA256SUMS.txt)   # must print the installer's name and OK
export WINEPREFIX=~/.wine-shareaza-previ WINEARCH=win64
wineboot --init && wineserver --wait
winetricks -q isolate_home     # no links to your home folders: see below
winetricks -q vcrun2022
wine ~/Downloads/iShareaza_2.8.1.0_x64_Release_2027-01-02.exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP-
wineserver --wait
```

- **Use the exact installer file name** from the release; it carries the build date, so a release
  built on another day changes both download lines and the install line.
- **Run `isolate_home` before the client ever starts.**
  - **The danger:** Wine links the prefix's Downloads, Documents and similar folders to your own.
    On its first start Shareaza **shares its download folder**, and the official 2.7.10.2 uses
    the whole Downloads folder.
  - **Where the link points:** Wine links each of these folders only when the target exists.
    Usually that's `~/Downloads`, so your real downloads would be shared. If
    `~/.config/user-dirs.dirs` sets `XDG_DOWNLOAD_DIR="$HOME/"`, the target is your whole home
    folder. With neither, Wine makes a real folder inside the prefix.
    (`dlls/shell32/shellpath.c`, `dlls/mountmgr.sys/unixlib.c`)
  - **The recipe above makes the link certain.** It creates `~/Downloads` before `wineboot`, so
    the prefix's Downloads would link straight to the folder holding both installers.
  - **What it does:** `winetricks isolate_home` turns the links into `$HOME` into real, empty
    folders inside the prefix.
    - It also turns off Wine's automatic update of the prefix after a Wine upgrade
      (`.update-timestamp`).
    - It leaves alone XDG folders outside `$HOME`, such as `XDG_DOWNLOAD_DIR="/data/Downloads"`.
      `oracle-prepare.sh` reports those too: replace each with an empty folder (`rm <link> &&
      mkdir <link>`).
  - **Why settings can't fix it:** a different download folder can't be set instead, because Wine
    never lets Shareaza read string settings (see [Settings and Wine](#settings-and-wine)).
  - **Checked both ways:**
    - `oracle-prepare.sh` refuses a prefix with any link out of it.
    - CI reproduces the whole-home case, with a canary file in `$HOME`. It then checks that the
      client hashes exactly one file: one planted in its shared folder on purpose.
  - **A prefix whose client already started without `isolate_home`** has indexed your files, and
    may have offered them to peers while online.
    - The best fix is to delete the prefix and follow the steps again.
    - At the very least, with the client closed: run `isolate_home`, then delete
      `drive_c/users/$USER/AppData/Roaming/Shareaza/Data/Library*.dat` and `TigerTree.dat` in
      the prefix. They hold the index of what it saw.
- **Install `vcrun2022` first.** Without it the fork's installer fetches the VC++ runtime itself
  (`vc143/vcredist/vcredist.iss`).
  - Up to `previ.2` it fetches a 2017 runtime, older than its own v143 build needs.
  - Later releases fetch Microsoft's latest runtime from `aka.ms/vc14` whenever `vcruntime140.dll`,
    `msvcp140.dll` or `mfc140u.dll` is missing or older than 14.44.
  - winetricks 20240105 pins a stale hash for `vcrun2022`. Under `-q` it reports `SHA256 mismatch!`
    and installs whatever `aka.ms/vs/17` serves. The x86 file the 2026-10-25 run downloaded
    (sha256 `0c09f261…`) is 14.44.35211, new enough that no download happens. The Wine workflow
    logs the versions it finds in the prefix.
  - The 2.7.10.2 installer most likely downloads too: it carries the same download helper
    (`idp.dll`), but no run has shown it downloading.
- **No DLL override was needed.** With only `vcrun2022` added to a fresh 64-bit prefix, both
  clients installed, started, connected and closed under Wine 9.0 (`9.0~repack-4build3`).
- **One harmless installer error:** Inno Setup's log shows `Internal error: Helper: Response message
  has wrong size.` under Wine. It comes from its 64-bit helper, and the installation completes.
- **WSL2 is untested.** It needs WSLg, or another X server, for the client's window.

## Preparing a prefix: isolated and unattended

[`docs/oracle-prepare.sh`](oracle-prepare.sh) does it, run from a checkout of this repository; CI runs the same script.
- **Run it after every install or upgrade**, before the client's first start, **with the client
  closed**. A running client would overwrite the settings when it exits, and the script refuses to
  run while one is up.
- **It also refuses a prefix with no Shareaza installed**, so it doesn't create an empty one, and
  a prefix whose folders still link out of it, naming the links and the `isolate_home` command.

```bash
CACHE=http://127.0.0.1:8787/          # your gwc-edge; see "Adding a GWebCache" for URL rules
for p in sf previ; do
  docs/oracle-prepare.sh ~/.wine-shareaza-$p "$CACHE"
done
```

**What the script does, step by step:**

0. Creates every settings section key (see [Settings and Wine](#settings-and-wine)).
1. Replaces `DefaultServices.dat` with the single line `2 <cache>`, and sets `Settings\Upgrade` to
   0. After an install Shareaza would otherwise copy its installer into the shared download
   folder. Under Wine that copy can't happen anyway, because it needs a string setting, but the
   setting costs nothing.
2. Sets `VersionCheck\UpdateCheck`, `BitTorrent\EnableAlways`, `BitTorrent\EnableDHT` and
   `Connection\EnableUPnP` to 0, and `VersionCheck\UpdateCheckAnswered` to 1.
3. Sets `Settings\FirstRun` to 0 and `Windows\RunWizard`, `RunWarnings` and `RunPromote` to 1, plus
   `Settings\CloseMode` to 1.
4. Turns on `DebugLog` with `LogLevel` 4.

Then start a client with `WINEPREFIX=~/.wine-shareaza-sf wine "C:\\Program Files\\Shareaza\\Shareaza.exe"`,
or the `previ` prefix for the fork. Stop it with `wine taskkill /IM Shareaza.exe`, without `/F`. That
closes it cleanly, so it saves `Discovery.dat` and `HostCache.dat`.

### Why each step

1. **Discovery.** Replacing `DefaultServices.dat` is the only way to keep the client on one cache.
   - **The file is reloaded constantly.** The client reloads it whenever its service list falls below
     a minimum of 1 webcache, 5 G2, 3 G1, 2 server.met and 1 DC hub list
     (`DiscoveryServices.cpp`, `EnoughServices`). That happens at every start, after every removal,
     and after a cache is dropped for failing.
   - **So deleting services in the Discovery window doesn't help.** The stock defaults come back.
   - **The installer restores the stock file** on every install (`main.iss` copies `Data\*.*`).
2. **Nothing else goes online by itself.**
   - Gnutella1, eD2k and DC are off by default in both versions. BitTorrent, its DHT and UPnP are on.
   - **2.7.10.2 checks for updates at startup until a reply sets `VersionCheck\NextCheck`**
     (`VersionChecker.cpp`, `NeedToCheck`). On a fresh prefix that means at the first start. Its
     log showed a request to
     `http://shareaza.sourceforge.net/version/?Version=2.7.10.2&…`
     ([run 40132278270](https://github.com/gnutella2-community/Shareaza/actions/runs/40132278270)). A reply can
     also add discovery services (`VersionChecker.cpp`).
   - **The fork's update check is on by default from 2.8.1 on**, and off before. From 2.8.1 on,
     a client that finds it off asks the user once, unless `UpdateCheckAnswered` is 1: an
     unattended start needs both values. When enabled, it queries
     `api.github.com/repos/gnutella2-community/Shareaza`, this fork's latest release (up to `previ.15` at
     its former address, `Prev-I/Shareaza`, which redirects; ansani's up to `previ.4`).
   - **Each install undoes part of this.** It rewrites `EnableUPnP` from its *UPnP* task. 2.7.10.2
     and fork installers up to `previ.6` also delete `VersionCheck`; from `previ.7` on, an install
     clears only a stale upgrade offer and keeps the update-check setting. That is why the script
     runs after every install.
3. **Unattended start.** Both are needed:
   - **`Windows\RunWizard`, not `FirstRun`, decides whether the QuickStart wizard opens**
     (`WndMain.cpp`).
   - **While `Settings\FirstRun` is set, the client connects only from inside the wizard.**
   - `RunWarnings` and `RunPromote` skip the two dialogs that follow the wizard. `CloseMode=1` exits
     instead of asking when you click the window's X.
4. **Listening can't be restricted from inside the client under Wine.**
   - Both clients listen on `0.0.0.0:6346`, TCP and UDP. The fork also listens on `[::]:6346`.
   - Shareaza's own option for this, `Connection\InBind` plus `InHost`, needs the `InHost` string,
     and string settings are not read under Wine (see below). In
     [run 40137297045](https://github.com/gnutella2-community/Shareaza/actions/runs/40137297045) it changed
     nothing.
   - **Close the port on the host instead.** This is untested; adjust it for your firewall. It
     drops inbound TCP and UDP to port 6346 from anywhere but loopback. That blocks unsolicited
     packets from strangers. A hub the client connects to itself can still reach the same code over
     that connection.
   - **It also changes how the client behaves.** It drops the UDP replies to the client's own G2
     datagrams, so the client runs as a UDP-firewalled leaf. Outbound TCP to the hosts a cache hands
     out still works. Keep this in mind when reading the client's behaviour.

     ```bash
     for proto in tcp udp; do
       sudo iptables  -I INPUT -p $proto --dport 6346 ! -i lo -j DROP
       sudo ip6tables -I INPUT -p $proto --dport 6346 ! -i lo -j DROP
     done
     ```

   - **WSL2:** with the default NAT networking, the port is not reachable from the LAN unless
     forwarded. With mirrored networking it is exposed on the host's interfaces. Both are inference,
     untested.

**What this does not isolate.**
- **The cache's hosts.** Once the cache under test returns hosts, the client connects to them. A
  live `gwc-edge` returns real G2 hosts, so the client joins the live network. To stay off it,
  the cache must hand out only hosts you control, behind a host firewall.
- **Crash reports.** 2.7.10.2 ships BugTrap, which after a crash can offer to upload a report;
  whether it asks first was not checked. The fork ships none from `previ.5` on; up to `previ.4` it
  shipped BugSplat, which reported to upstream's account.

### Settings and Wine

Wine 9.0's registry helpers differ from Windows in two ways that matter for Shareaza. Both were
seen in CI, and both are visible in Wine's `dlls/kernelbase/registry.c`:

- **A setting is saved only if its section key already exists.**
  - `SHRegSetUSValueW` opens the subkey instead of creating it, so Shareaza's writes to a missing
    section fail silently.
  - In [run 40137297045](https://github.com/gnutella2-community/Shareaza/actions/runs/40137297045), every section
    created beforehand came back full of values. So did the few that MFC's own profile writes create
    at run time (`Interface`, `Search`, `ListStates`, `Delete`). Every other section (`Gnutella2`,
    `Downloads`, `Library`, …) was missing.
  - In [run 40137712433](https://github.com/gnutella2-community/Shareaza/actions/runs/40137712433), with every
    section created first, they were all saved.
  - **Effect:** a setting changed in the GUI is lost at the next start.
  - **Fix:** step 0 above, which creates every section.
- **Shareaza's string settings are never read.**
  - `SHRegGetUSValueW` returns an error when called without a buffer.
  - `CRegistry::GetString` makes exactly that call to learn the size first. So every
    `Settings.cpp` item read through it falls back to its default: strings (`InHost`, the download
    folders, the nickname, …), and also floats and string sets, which are stored as strings.
  - Values that MFC reads itself (`GetProfileString`, for window and list layouts) are not
    affected.
  - Only number (`REG_DWORD`) settings can be preset or changed. Seen in [run 40137297045](https://github.com/gnutella2-community/Shareaza/actions/runs/40137297045):
    `InHost`, set to `127.0.0.1` beforehand, was read as empty and saved back as `""`, and the
    listeners stayed on `0.0.0.0`.
  - Strings are still *written*: the export shows `Downloads\CompletePath`, for example. They just
    aren't read back.

## HTTPS in the fork

From `previ.4` on, HTTPS downloads use Windows' Schannel and the Windows trust store; OpenSSL is
gone. Whether HTTPS downloads work under Wine has not been tested.
- **Setting:** `Connection.TlsCertPolicy` (the Certificates page in Settings), a number setting.
  - **0, the default:** valid certificates only.
  - **1:** ask; an accepted certificate is remembered per host and certificate.
  - **2:** don't check.
- **Preparing a prefix** leaves it at the default. The upgrade download always requires a valid
  certificate.
- `previ.4` is the first release that has it. `previ.3` and earlier still use OpenSSL and verify
  nothing.

## IPv6 in the fork

From `previ.5` on, `Connection.EnableIPv6` (Advanced settings) is off by default: the client opens
no IPv6 listener, makes no peer-to-peer connection over IPv6 and sends no IPv6 address of its own.
HTTP requests through Windows' WinINet, including web-cache queries, follow the system's choice of
IPv4 or IPv6 either way. Preparing a prefix leaves the setting at its default. `previ.4` and
earlier always listen on IPv6.

## Where Shareaza keeps its data

`<prefix>` is `~/.wine-shareaza-sf` or `~/.wine-shareaza-previ`.

| What | Where |
|---|---|
| Settings | the registry, under `HKCU\Software\Shareaza\Shareaza`, one subkey per section (for example `Connection`, `Settings`, `VersionCheck`, `Windows`), as `REG_DWORD` and `REG_SZ` values. Under Wine, see [Settings and Wine](#settings-and-wine). There is no `Settings.xml`. Inspect with `wine regedit`, or `wine reg export 'HKCU\Software\Shareaza' shareaza.reg`, which writes UTF-16. |
| Discovery services (GWebCaches, UHCs) | `<prefix>/drive_c/users/$USER/AppData/Roaming/Shareaza/Data/Discovery.dat` (binary; not `DiscoveryServices.dat`) |
| Host cache | `HostCache.dat` in the same `Data/` folder. With no hosts learnt it is written only at exit. |
| Debug log | `Shareaza.log` in the same folder, in UTF-16 (`iconv -f UTF-16 -t UTF-8`), once `DebugLog` is on |
| Discovery defaults | `<prefix>/drive_c/Program Files/Shareaza/Data/DefaultServices.dat`, reloaded as described [above](#why-each-step) |

**Measured in CI:** after one start and a clean close, both clients' `Data/` folders held
`Discovery.dat` (156 bytes), `HostCache.dat` (48 bytes) and `Shareaza.log`, at the path above with
`$USER` = `runner`.

## Adding a GWebCache and watching it

For a prepared prefix, the cache is already in place through `DefaultServices.dat`. By hand, in a
client that isn't isolated:

1. Open the Discovery window with F9. It is under **View → Advanced → Discovery** in the default
   tabbed interface, and **View → Discovery** in the windowed one. Right-click in it and choose
   **Add Service…**.
2. Set **Type** to **G2 GWebCache**.
   - The dialog starts on *G1 GWebCache*, which a G2-only cache won't serve.
   - The other choices are Gnutella Bootstrap, G1/G2 GWebCache, Server.met URL, DC++ Hub List URL
     and Blocked.
3. Enter the URL, at `http://` or, from 2.8.1 on, at `https://`. Before 2.8.1 the dialog refuses
   `https://`.
   - Caches at `https://` were tried on 2026-12-30: hosts came for G1 and for G2. (Cache requests go
     through WinINet, not through the setting described under
     [HTTPS in the fork](#https-in-the-fork).)
   - The URL must be at least 12 characters, with a `.` after the scheme and a `/` somewhere after
     that dot.
   - **`http://localhost:8787/` is rejected** for having no dot. Use `http://127.0.0.1:8787/` for a
     local `wrangler dev`.
4. **`gwc:` links add a G1/G2 cache, not a G2 one.** Opening
   `wine "C:\\Program Files\\Shareaza\\Shareaza.exe" "gwc:http://cache.example.org/"` shows a
   confirmation dialog. Accepting it adds the cache for both G1 and G2, because the link's protocol
   is dropped (`DlgURLAction.cpp` → `DiscoveryServices.cpp`). Prefer the dialog.
5. **Force a query:** right-click the cache and choose **Query Now**. Or just connect: with an empty
   host cache, the client queries a GWebCache on connect.
6. **Watch it:** the **System** window shows discovery activity, and with `DebugLog` on so does
   `Data/Shareaza.log`.

## Which client is which in the cache's logs

A G2 GWebCache request carries `client=` with the four-letter vendor code followed by the version
(`DiscoveryServices.cpp`, spec 2 requests):

| Client | Vendor code | `client=` | User agent | Seen by the stub cache in CI |
|---|---|---|---|---|
| official 2.7.10.2 (SourceForge) | `RAZA` | `RAZA2.7.10.2` | `Shareaza 2.7.10.2` | yes: `client=RAZA2.7.10.2`, `Shareaza 2.7.10.2` ([run](https://github.com/gnutella2-community/Shareaza/actions/runs/40137712433)) |
| this fork, 2.8.1.0 (`previ.17`) | `RAZC` | `RAZC2.8.1.0` | `iShareaza 2.8.1.0` | yes: `client=RAZC2.8.1.0`, `iShareaza 2.8.1.0` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/53280932518)) |
| this fork, 2.8.0.0 (`previ.16`) | `RAZC` | `RAZC2.8.0.0` | `iShareaza 2.8.0.0` | yes: `client=RAZC2.8.0.0`, `iShareaza 2.8.0.0` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/52544440878)) |
| this fork, 2.7.11.10 (`previ.15`) | `RAZI` | `RAZI2.7.11.10` | `iShareaza 2.7.11.10` | yes: `client=RAZI2.7.11.10`, `iShareaza 2.7.11.10` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/50020331637)) |
| this fork, 2.7.11.9 (`previ.14`) | `RAZI` | `RAZI2.7.11.9` | `iShareaza 2.7.11.9` | yes: `client=RAZI2.7.11.9`, `iShareaza 2.7.11.9` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/48877234008)) |
| this fork, 2.7.11.8 (`previ.13`) | `RAZI` | `RAZI2.7.11.8` | `iShareaza 2.7.11.8` | yes: `client=RAZI2.7.11.8`, `iShareaza 2.7.11.8` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/48411882496)) |
| this fork, 2.7.11.7 (`previ.12`) | `RAZI` | `RAZI2.7.11.7` | `iShareaza 2.7.11.7` | yes: `client=RAZI2.7.11.7`, `iShareaza 2.7.11.7` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/47933310685)) |
| this fork, 2.7.11.6 (`previ.11`) | `RAZI` | `RAZI2.7.11.6` | `iShareaza 2.7.11.6` | yes: `client=RAZI2.7.11.6`, `iShareaza 2.7.11.6` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/45560052435)) |
| this fork, 2.7.11.5 (`previ.10`) | `RAZI` | `RAZI2.7.11.5` | `iShareaza 2.7.11.5` | yes: `client=RAZI2.7.11.5`, `iShareaza 2.7.11.5` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/44162237675)) |
| this fork, 2.7.11.4 (`previ.9`) | `RAZI` | `RAZI2.7.11.4` | `iShareaza 2.7.11.4` | yes: `client=RAZI2.7.11.4`, `iShareaza 2.7.11.4` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/43734834522)) |
| this fork, 2.7.11.3 (`previ.8`) | `RAZI` | `RAZI2.7.11.3` | `iShareaza 2.7.11.3` | yes: `client=RAZI2.7.11.3`, `iShareaza 2.7.11.3` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/43370794743)) |
| this fork, 2.7.11.2 (`previ.7`) | `RAZI` | `RAZI2.7.11.2` | `iShareaza 2.7.11.2` | yes: `client=RAZI2.7.11.2`, `iShareaza 2.7.11.2` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/42657505859)) |
| this fork, 2.7.11.1 (`previ.6`) | `RAZI` | `RAZI2.7.11.1` | `iShareaza 2.7.11.1` | yes: `client=RAZI2.7.11.1`, `iShareaza 2.7.11.1` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/42529478344)) |
| this fork, 2.7.11.0 (`previ.5`) | `RAZI` | `RAZI2.7.11.0` | `iShareaza 2.7.11.0` | yes: `client=RAZI2.7.11.0`, `iShareaza 2.7.11.0` ([Windows run](https://github.com/gnutella2-community/Shareaza/actions/runs/42503811065)) |
| this fork, 2.7.10.6 (up to `previ.4`) | `RAZI` | `RAZI2.7.10.6` | `iShareaza 2.7.10.6` | yes: `client=RAZI2.7.10.6`, `iShareaza 2.7.10.6` ([run](https://github.com/gnutella2-community/Shareaza/actions/runs/40137712433)) |

**The fork is `RAZC` from 2.8.0.0, and `RAZI` before it, never `RAZA`.** ivan386's 2017 "Soft
name change", which ansani/Shareaza inherited, renamed the vendor code to `RAZI`, so ansani's own
2.7.10.6 builds send `RAZI` as well. From 2.8.0.0 the fork sends its own code, `RAZC`; the user
agent stays `iShareaza`. Unpublished builds from `main` send `RAZC` too, whatever their version
number, and the Windows oracle expects it from a build given as `build_run`. When correlating
with `gwc-edge`'s `/stats`, count `RAZC` and `RAZI` as Shareaza too.

A full request from either client looks like this, with only `client=` differing:

```
GET /gwc/?get=1&hostfile=1&net=gnutella2&ping=1&pv=4&client=RAZC2.8.1.0&getleaves=1&getnetworks=1&getclusters=0&getvendors=1&getuptime=1
```

**A reply with no hosts counts as a failure.**
- **Observed:** both clients logged `Discovery service "…" failed, fail count 1` after the stub
  answered with only `I|pong|oracle-stub 0.1|gnutella2`.
- **In a client that isn't isolated:** with the default `Discovery\FailureLimit` of 2, the same in
  both versions, a second such reply removes the cache from its list (`DiscoveryServices.cpp`,
  `OnFailure`). A new cache with no hosts to give out loses these clients quickly.
- **In a prepared prefix:** the cache comes straight back from `DefaultServices.dat`, with its count
  reset.

**Listening differs.** Up to `previ.4` the fork also listens on IPv6 (`[::]:6346`); from `previ.5` on only with `Connection.EnableIPv6` on (see [IPv6 in the fork](#ipv6-in-the-fork)). 2.7.10.2 listens only on IPv4.

**The About box** of a fork build shows the commit it was built from, for example
`Release 64-bit (commit 0dbc19d of 2026-10-25)` for `v2.7.10.6-previ.1`. That string was read
from the built `Shareaza.exe`, not from a screenshot.

## Evidence from the Windows run

`.github/workflows/oracle-windows.yml` uploads these with each run, besides the cache requests and
the kit's evidence zip:
- **Network profile:** `network-profile.txt`, the output of `Get-NetConnectionProfile`, with
  `firewall-profiles.txt`, the firewall profiles at the end of the job. A Public
  network blocks what a Private one allows, so it tells which case the firewall checks ran in.
- **Blocked-case notice:** the step *Run with incoming traffic blocked* turns off the kit's
  `Shareaza oracle *` rules and the installer's `Shareaza` rule, starts the client, and waits up to
  three minutes for its log to show the network starting. It then requires a line containing
  `Windows Firewall blocks incoming` in `Shareaza.log`. The rules come back in a `finally`, and the
  matching lines are kept in `blocked-notice.txt`. Only builds with the installer's rule run it.
  The runner's firewall state does not fail the step: it records `Enabled`,
  `DefaultInboundAction` and `NotifyOnListen` of the active profile, sets `Enabled` True,
  `DefaultInboundAction` Block and `NotifyOnListen` False for the run, and puts the recorded
  values back in the `finally` with the rules. Each restore is isolated, so one failing does not
  skip the others; a failed restore fails the step only if the run itself passed. The profile
  tables before, during and after are in `firewall-profiles-blocked.txt`.
- **Monitor bar screenshots:** `screen-rtl.png` is a run with `Settings\LanguageRTL` = 1 (the
  section the client reads it from; the run checks that the main window has `WS_EX_LAYOUTRTL`)
  and no saved bar layout (the `Toolbars\CoolBar-*` keys removed first), so the default placement
  runs; `screen-resize.png` is taken after the main window is shrunk and then widened with
  `SetWindowPos`, with the sizes read back and logged; `screen-rtl-resize.png` is both at once,
  the right-to-left layout on a fresh bar layout with the window shrunk and widened. The other
  runs leave `screen-leaf.png`, `screen-hub.png` and `screen-ipv6.png`.
- **Rules under any name:** after uninstalling, the run fails on any inbound rule whose program is
  the installed `Shareaza.exe`, whatever its name, except names starting `Shareaza oracle`.
  The blocked run is the only time Shareaza listens with no allow rule; with `NotifyOnListen`
  False no Windows Security Alert comes up then to create a rule under another name, so a rule
  the any-name check finds came from elsewhere, and failing on it is intended.
