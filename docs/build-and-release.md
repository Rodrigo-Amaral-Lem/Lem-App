# Build and release the client

This guide describes the current `0.22.0` source. Run all commands from the **App repository
root**, which contains `app/`, `shared/` and `docs/`. Build and staging examples use ignored
subdirectories of `build/`; no sibling working directory is required.

App **0.22.0** uses Android code **229** and checklist **11**. Upgrade the server first.
In both modes, Server 0.22.0 accepts clients from 0.20.1 through 0.22.0.
Older compatible clients see an update notice. Clients before 0.20.1 lack checklist v11.
Back up the database and follow the [server upgrade](../../Server/docs/deployment.md) before
distributing the app. Install over existing profiles to preserve reports. Verify that older
clients receive an upgrade explanation at login and on authenticated requests.

For an upgrade from a legacy data directory, test with a pending journal and a local photo.
Lem copies the profile and updates private file URLs. It keeps using the source if the copy,
URL update or removal of `.storage-migration.json` fails. Verify that edits made during that
session and the photo survive the next start. Leave both directories intact during recovery.

Prepare detailed messages and user-executed `git commit -S` commands under the
[version policy](../../Common/docs/maintenance.md#version-policy).

## Publish a GitHub Release

Rodrigo chooses the publication date. Preparing files is local and can be rehearsed offline once build dependencies are present. The App repository is public. Clients read its [Releases API](https://docs.github.com/en/rest/releases/releases#list-releases) anonymously and open an individual GitHub asset only when the user chooses **Descarregar**. No GitHub token belongs in the client or in a release asset.

1. Choose the supported platforms and authentication variants. Set the numeric project version and align the server deployment policy following the [version policy](../../Common/docs/maintenance.md#version-policy). For a development trial add a SemVer suffix such as `rc.2`. Use a new version for every published binary change. Every APK in one release has the same code. Each subsequent release, including a final after an RC, must exceed the highest Android code already distributed. Keep a record of the code with the release notes.
2. Build from the reviewed App revision in separate directories for each variant. Keep the successful receipts. For example, these produce the Windows legacy and Android Entra variants of a preview (set the two output paths and the next code first). For a stable build omit `-Prerelease` and `--prerelease`.

   ```powershell
   ./tools/build-standalone.ps1 -AuthMode legacy -Prerelease rc.2 -BuildDirectory $windowsBuild
   python tools/android.py build --auth-mode entra --abi arm64-v8a --build-type Release --prerelease rc.2 --version-code $nextCode --build-dir $androidBuild
   ```

   On Linux or macOS build in Release configuration using the native kit and the installation instructions below. Set `-DLEM_AUTH_MODE` and, for a preview, `-DLEM_PRERELEASE=rc.2` at configure time. Run `python tools/package_desktop.py <build> <new-package-directory>` on that host. Linux packages use a tar.gz containing the install tree and require the matching runtime libraries. On macOS sign the app using the organisation's distribution process before packaging and verify Gatekeeper on the intended machines. The helper emits `desktop-package.json`. Test each final deliverable on the intended OS and architecture before selecting it for publication.
3. Inspect the local plan, then prepare into a new directory. Supply the actual previous highest code. The tool checks versions, variants and build hashes, verifies the portable EXE receipt and signs each release APK with the TEC001 signer. It rejects receipts that omit `qt_network_version` or report a version below 6.12.1. Rebuild older artifacts to obtain a new receipt. The tool refuses to overwrite an existing output. Use PowerShell 7 on TEC001 for APK preparation.

   ```powershell
   $receipts = @("$windowsBuild/build-result.json", "$androidBuild/lem-apk.json")
   python tools/prepare_release.py --previous-android-code $previousCode @receipts
   python tools/prepare_release.py --previous-android-code $previousCode --signer $lemSigner --output $newAssets @receipts
   ```

   Attach the files exactly as named, including `SHA256SUMS.txt`. Examples for `v1.2.0-rc.2` are `LEM-1.2.0-rc.2-windows-x86_64-legacy.exe` and `LEM-1.2.0-rc.2-android-arm64-v8a-entra.apk`. Each asset must be the compiled auth variant and target ABI in its name. Linux and macOS use `linux-<arch>-<auth>.tar.gz` and `macos-<arch>-<auth>.dmg` after the version. An omitted variant will receive no link to another variant.
4. Verify the files and hashes, the APK certificate and install-over-existing behaviour. Write user-readable release notes in the GitHub release body, including compatibility, minimum server/client versions, the Android code and any legal revision. The bilingual Terms of Use and Privacy Notice dated **2026-12-09** describe TomTom travel estimates and optional Google Maps navigation. Their status is “For approval”. Both legal PDFs remain available offline.
5. When ready, Rodrigo creates the signed commits and tag `v<full-version>` on the verified revision and pushes them. In **GitHub → Releases → Draft a new release**, choose the existing tag, add the notes and verified assets, and select **Set as a pre-release** for development builds. On a stable version leave the box clear. Review the draft, then use **Publish release** when distribution should start. A tag or commit alone triggers no publication. Treat published tags and assets as immutable.
6. Verify anonymous access to the release list and downloads for the chosen platforms. The app scans all release pages by semantic precedence, checks at launch and every six hours while running, and ignores drafts. **Releases** is the default channel. In **Conta e ligação**, tapping **Usar servidor Lem** ten times reveals **Incluir pré-releases**. Select **Procurar atualizações** in the same menu to check the selected channel at any time. **Lembretes semanais de atualização** controls repeats. New versions still receive a first notice. **Ver atualização** reopens the current notice. The server independently enforces its compatibility window at login and on authenticated requests.

A rehearsal stops after step 4, using a local catalogue and local output files. Publication only requires variants Rodrigo actually intends to distribute.

## Authentication build

CMake defaults to `-DLEM_AUTH_MODE=entra`. Select `-DLEM_AUTH_MODE=legacy` in a separate build directory for password-based installations. The Android driver accepts `--auth-mode entra` and `--auth-mode legacy`. Both builds have the same package ID. Install over an existing app only with its established signing identity and a higher version code. The default server is `https://app.loadingelectricmobility.com:4443`; select the development hostname or legacy server explicitly. Synchronize pending local work on the previous installation before switching.

## Prerequisites and kit selection

The project requires CMake **3.25+**, C++17 and Qt **6.12.1+**, with Core, Gui, Qml, Quick,
QuickControls2, QuickDialogs2, Network, Concurrent and Svg. Windows also uses Qt Widgets
for the notification-area icon and its menu. The header and static startup screen
use Qt's SVG image plugin. Build Qt and the application with compatible compiler/runtime versions.

Qt 6.12.1 includes both HTTP response limits for
[CVE-2026-116337](https://www.qt.io/blog/security-issue-cve-2026-116337).
CMake checks the selected Qt Network module and records its version in `lem-release.json`.
Use a fresh build directory after switching kits. Replace old static Qt builds as well as shared
kits. For deployments that load shared libraries, check the installed runtime on the target machine.

Select the compiler supplied for your Qt kit. Check its `mkspecs/qconfig.pri` metadata rather
than choosing a compiler from an unrelated Qt installation. In the PowerShell examples, set
`QT_PREFIX` to the selected shared Qt installation and `QT_COMPILER_BIN` to its matching MinGW
compiler directory. Put CMake and Ninja on PATH. These are installed SDK/tool paths, not
additional source repositories.

Changing compiler, Qt prefix, generator or static/shared linkage requires a fresh build directory.
Moving a configured build does not update its cached absolute paths.

## Qt Creator and normal Windows builds

1. Open [CMakeLists.txt](../app/CMakeLists.txt).
2. Select the matching desktop Qt kit and compiler.
3. Set a fresh build directory, for example `build/desktop` under this repository root.
4. Set `LEM_WINDOWS_STANDALONE=OFF`. It is the default for a new cache; an old cache can retain
   `ON`.
5. Configure, build and run. For a shared build, Qt DLLs/plugins must be available at runtime.

Equivalent commands in PowerShell, from the App repository root:

```powershell
$qtPrefix = $env:QT_PREFIX
$compilerBin = $env:QT_COMPILER_BIN
if (-not $qtPrefix -or -not $compilerBin) { throw "Set QT_PREFIX and QT_COMPILER_BIN for your installed Qt kit." }
$env:PATH = "$compilerBin;$qtPrefix/bin;$env:PATH"
cmake -S app -B build/desktop -G Ninja `
  "-DCMAKE_PREFIX_PATH=$qtPrefix" `
  "-DCMAKE_CXX_COMPILER=$compilerBin/g++.exe" `
  -DCMAKE_BUILD_TYPE=Release -DLEM_WINDOWS_STANDALONE=OFF
cmake --build build/desktop --target Lem --parallel 4
```

Run through Qt Creator or a Qt-enabled shell. To prepare an installed shared build, use
`cmake --install build/desktop --prefix build/stage`; the project installs its Qt QML deployment script
on Windows/macOS. Verify that staging directory on the destination machine. A shared `Lem.exe` alone
is not a portable package.

## Single-file Windows packaging

[build-standalone.ps1](../tools/build-standalone.ps1) finds the installed tools, builds Lem,
audits PE imports and runs an isolated startup/TLS/JPEG test. It explicitly enables
`LEM_WINDOWS_STANDALONE`. Use PowerShell from the App repository root.

```powershell
& ./tools/build-standalone.ps1 -Plan   # inspect detected inputs and output paths
& ./tools/build-standalone.ps1         # build and verify
```

The default output is **`build/windows-static/portable/Lem.exe`**, relative to the App repository,
regardless of the terminal's current directory. All generated Qt libraries, Qt/app compilation
files, logs and reports are inside `build/windows-static`. Installed Qt directories are read-only.

To open a separate desktop profile, run the executable built from this source, for example
`.\Lem.exe --data-dir "D:\LEM Test\Field"` in PowerShell. A relative path is resolved from the
launcher's working directory. The folder holds the local reports, evidence, session data and
preferences for this profile. Choose a writable local folder outside the usual LEM data tree.
On Windows, launching the same profile again restores its window. Launching with no option
opens the usual profile. The published v0.18.0 executable predates this option.

The helper first reuses its local static Qt installation, then looks for an existing static x64
Qt 6.12.1+ installation. If none is suitable, it uses the installed Qt Sources component and builds
static Qt under the app build directory. The usual shared installer kit cannot be linked into a
single EXE, but its compiler metadata selects the matching installed MinGW. The first Qt source
build takes substantially longer; subsequent runs reuse it and rebuild changed app files.

Discovery checks `C:\Qt`, `QT_ROOT`, Qt locations on PATH and `QT_PREFIX`/`QT_STATIC_PREFIX`.
CMake and Ninja from Qt Tools are preferred, and Git for Windows can supply Perl. Python is found
from installed interpreters, `LEM_PYTHON` or the Python launcher; Windows Store aliases are skipped.
The tool does not download or install dependencies. Missing inputs produce an actionable error.

| Parameter | Meaning |
| --- | --- |
| `-Plan` | Print detected inputs/output paths without writing files or compiling |
| `-QtRoot` | Search a nonstandard installed Qt root instead of the default locations |
| `-QtPrefix` | Reuse an existing static kit; a new installation must be inside `BuildDirectory` |
| `-BuildQt` | Explicitly rebuild the app-local static Qt; normally detected automatically |
| `-QtSource` | Override the installed Qt Sources directory |
| `-QtBuild` | Override the Qt compilation subdirectory within `BuildDirectory` |
| `-Compiler MinGW` or `MSVC` | Native toolchain; MSVC requires an x64 Visual Studio developer shell |
| `-ToolchainBin` | Override the matching compiler's `bin` directory; its version/architecture are checked |
| `-BuildDirectory` | Output root, default `build/windows-static` in the App repository. Use a path outside any installed Qt root. |
| `-Jobs` | Parallel jobs, 1–128; default 4 |

Qt source/build/install paths must be space-free. The Qt build uses Schannel TLS and requires Windows,
offscreen, JPEG and SVG plugins. For a local cache created before Qt SVG was added, select a fresh
build directory. Configuration markers reject incompatible compiler, Qt and source caches. Rerun
an interrupted build to resume with the same configuration. External static kits are read-only.
Only one build can use an output directory at a time. In a deeply nested checkout, a new build uses
a temporary Windows drive for shorter paths. It records the letter in the output directory so it
can reopen the same CMake cache. If that drive is occupied, wait until it is free or select a fresh
`-BuildDirectory` under `build/`.
The helper shortens long generated Ninja object/dependency paths inside `.lem-obj/` and `.lem-deps/`.
MinGW can write a long object path but its archiver/dependency writer can still fail on that path.
The helper runs CMake explicitly before shortening compile and archive paths, then starts Ninja
with that manifest. Before installation, it copies objects back to their original paths so Qt's
installation and export files resolve them.
Qt's generated plugin `moc` files use short `.ag/` directories as well. A local CMake include sets
`AUTOGEN_BUILD_DIR` when long plugin targets are created, before Qt calculates its metatype paths;
normal library targets retain their original paths. No installed Qt source files are patched.

Outputs include `Lem.exe`, `portable/Lem.exe`, `dll-imports.json`, `build-result.json` after success,
and an appended `build.log` with full configure/compiler output. The portable smoke directory must
contain only the executable. Qt generated files are under `qt-build/` and `qt/`. These outputs are
ignored by Git. This replaces the previous `app/windows-static-transcript.log` location.

[verify-pe.py](../app/windows/verify-pe.py) can audit an existing executable without building
anything:

```powershell
python app/windows/verify-pe.py build/windows-static/Lem.exe --report build/windows-static/dll-imports.json
```

It reads normal and delay-loaded PE imports, rejects DLL names outside its explicit Windows-system
allowlist and optionally writes JSON. It uses only Python's standard library. It does not detect
arbitrary `LoadLibrary` calls or replace the isolated runtime test.

## Linux and macOS

Use the platform's Qt 6.12.1+ kit. From the App repository root, with `QT_PREFIX` set to that kit:

```bash
cmake -S app -B build/desktop -G Ninja \
  -DCMAKE_PREFIX_PATH="$QT_PREFIX" \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build/desktop --parallel 4
cmake --install build/desktop --prefix "$PWD/build/stage"
```

The Linux install adds the desktop entry and icon; distribute the required runtime libraries
separately. A macOS application bundle is configured by CMake. These commands describe supported
project configuration, not a claim that every platform has been validated on this computer.

For persistent sign-in on Linux, install `secret-tool` (for example, `libsecret-tools` on Ubuntu)
and run the app in a desktop session with an available Secret Service keyring. When the
credential store is unavailable, users can still sign in for the current run.

## Android

### Shell build and USB deployment (Windows / Ubuntu)

The two commands are `build` and `deploy`. Run them from the App repository root.
Windows PowerShell:

```powershell
.\tools\android.ps1 build
.\tools\android.ps1 deploy
```

Ubuntu 22.04+ on x86_64:

```bash
bash tools/android.sh build
bash tools/android.sh deploy
```

The launchers share [android.py](../tools/android.py). They find Python 3.10+ or install
it with Windows `winget` / Ubuntu `apt`. Windows needs Microsoft App Installer (`winget`)
for automatic Python/JDK/Git installation. If script execution is disabled in PowerShell,
invoke `powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\android.ps1 build`
for that process. `LEM_PYTHON` can point to an existing Python executable.

`build` produces a **debug APK**, defaulting to `arm64-v8a`, using Qt **6.12.1**, Java **21**,
NDK **30.0.16248370**, Android platform **37.0** and build tools **37.0.0**. It reuses matching
installed tools. Missing SDK packages and Android OpenSSL 3 libraries are installed automatically.
Missing CMake/Ninja are installed in an isolated tooling environment; Gradle is supplied by Qt's
wrapper and downloads its own distribution/dependencies on the first build.

If a matching Qt host or Android kit is absent, the script builds the needed kit from the official
Qt source tag, including Qt Base, Shader Tools, Declarative (Quick/Controls/Dialogs), SVG and Image
Formats. It builds the host tools before the Android libraries, using MinGW on Windows. Both kits
must match the requested version. Existing Qt installations are reused as supplied. The driver
rejects Qt 6.12.0 and leaves partially installed, unmanaged kits untouched.

| Dependency | Default location |
| --- | --- |
| Windows Qt | `C:\Qt\6.12.1\mingw_64` and `C:\Qt\6.12.1\android_arm64_v8a` |
| Ubuntu Qt | `~/Qt/6.12.1/gcc_64` and `~/Qt/6.12.1/android_arm64_v8a` |
| Windows Android SDK/NDK | `%LOCALAPPDATA%\Android\Sdk`, with NDK under `ndk/30.0.16248370` |
| Ubuntu Android SDK/NDK | `~/Android/Sdk`, with NDK under `ndk/30.0.16248370` |
| Java | Windows Temurin under `Program Files/Eclipse Adoptium`; Ubuntu package under `/usr/lib/jvm` |
| Additional CMake/Ninja and Qt source/build cache | `<qt-root>/.lem-android` |
| APK and success receipt | `build/android-arm64-v8a/`, inside the App repository |

The first Qt source build can take hours and tens of GB. Ubuntu may prompt for `sudo` to install
compiler/system development packages. Run the script as your normal user; it invokes `sudo` only
for package installation. On Windows, use short, space-free Qt source/build/install paths
(the default `C:\Qt\.lem-android` cache avoids long object-file paths). A different
ABI, compiler or Qt kit needs a separate build directory. The script detects incompatible reuse
and concurrent commands instead of deleting an existing build.

Useful options (same spelling on both platforms):

| Option | Purpose |
| --- | --- |
| `--jobs 4` | Limit native build parallelism; default at most 4 |
| `--no-bootstrap` | Require installed dependencies; do not download/install missing tools |
| `--inherit-windows-path` | In WSL, retain inherited Windows-drive PATH entries for custom tool setups |
| `--accept-licenses` | Accept Android SDK and Qt open-source licenses noninteractively; otherwise use their prompts |
| `--qt-root PATH`, `--qt-version 6.12.x` | Select the installation root and Qt 6.12.1 or a later patch in the 6.12 series |
| `--qt-host PATH`, `--qt-android PATH` | Select existing matching desktop/Android kits |
| `--sdk PATH`, `--java-home PATH` | Override SDK and JDK discovery |
| `--compiler-bin PATH`, `--openssl-root PATH` | Override the matching MinGW compiler or Android OpenSSL installation |
| `--build-dir PATH`, `--cache-dir PATH` | Relocate app outputs or dependency/source-build cache |
| `--abi arm64-v8a` | Also accepts `armeabi-v7a`, `x86_64`, `x86`; requires/builds that Qt kit |
| `--serial SERIAL` | Select a particular device for `deploy` |
| `--launch` | Open Lem after `deploy` |
| `--apk PATH` | Explicitly deploy a particular APK instead of the successful build receipt |

For USB deployment, enable Developer options and USB debugging on the phone, connect a data-capable
USB cable, unlock it and accept its authorization prompt. On Windows, the phone may require its
manufacturer's USB driver. On Ubuntu, `adb` needs permission to access the USB device (configure the
distribution's Android udev rules if it reports insufficient permissions). Multiple devices require
`--serial`; offline and unauthorized devices are rejected.

`deploy` uses **`adb install -r`**, retaining existing Lem data. It does not uninstall, clear data,
force a version downgrade or rebuild automatically. If using a custom build directory/ABI, pass
the same options to both commands. Deployment checks the APK against the successful build receipt;
a failed subsequent build invalidates that receipt. Signing/version conflicts stop deployment.
On TEC001 sign the build output with Rodrigo Amaral's permanent LEM identity, verify the certificate, then pass the signed file to `deploy --apk`. Preserve drafts by installing over the existing installation.

In WSL, build on the Linux filesystem for better I/O performance. WSL does not automatically expose
Windows USB devices: attach the phone using USB passthrough, or run the Windows `deploy --apk PATH`
command against the APK produced in Ubuntu. A Windows and Linux build must use separate SDK/Qt kits
and separate build directories. The Linux subprocess environment excludes inherited `/mnt/<drive>`
PATH entries in WSL to avoid slow Windows filesystem searches during CMake configuration; your shell
environment is unchanged. Explicit Qt/SDK/JDK paths are honored. Use `--inherit-windows-path` if your
custom Linux build tools are on a Windows-mounted drive. Installed Ubuntu system packages are checked
before invoking `apt`, so retries do not require `sudo` when those packages are already present.

Upstream references: [Qt command-line APK builds](https://doc.qt.io/qt-6/android-building-projects-from-commandline.html),
[building Qt for Android from source](https://doc.qt.io/qt-6/android-building.html),
[Qt Android prerequisites](https://doc.qt.io/qt-6/android-configure-dev-environment.html),
[Android SDK Manager](https://developer.android.com/tools/sdkmanager), and
[Android OpenSSL libraries](https://github.com/KDAB/android_openssl).

Tooling regression checks (no SDK, network or connected phone required):

```bash
python -m unittest discover -s tools/tests -v
```

### Qt Creator and device checks

Use an Android Qt kit, compatible SDK/NDK/JDK and the desired ABIs in Qt Creator. The project
currently declares package ID `pt.lem.app`, base version name `0.22.0` and version code **229**.
Increase the version code for a future Android release. Changing a package ID creates a different
installation; synchronize outstanding reports before switching or uninstalling.

HTTPS requires Android **OpenSSL 3** binaries for every selected ABI.
[AndroidOpenSSL.cmake](../app/cmake/AndroidOpenSSL.cmake) discovers standard Qt SDK locations or
accepts `LEM_ANDROID_OPENSSL_ROOT` as a CMake PATH/environment variable. It expects `libcrypto_3.so`
and `libssl_3.so` and validates ELF architecture headers. Desktop libraries, `/system/lib`,
wrong-ABI files and unsuffixed older library names are rejected. See the candidate paths in the
CMake error when discovery fails.

The Android package contains Java camera/video handling, FileProvider configuration and backup
exclusions. Check camera return, gallery/content URIs, orientation, system-bar margins, TLS,
signature capture and offline recovery on a real device. Offscreen desktop tests do not establish
Android correctness.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| `A single Lem.exe requires STATIC Qt` | Disable the option for a normal shared kit, or use the static packaging route |
| Compiler/runtime DLL errors | Match the compiler to the Qt kit and avoid older MinGW DLLs earlier in the executable search path |
| Icon compilation fails in a path with spaces | Reconfigure the current source; MinGW icon compilation is isolated from inherited Qt include paths |
| Missing `build.ninja` | Configuration did not finish; read the preceding error and use a fresh compatible build tree |
| Missing Python on Windows | Put an actual interpreter on PATH; a Windows Store execution alias is not an installed interpreter |
| Android HTTPS configuration fails | Supply the suffixed OpenSSL 3 pair for every ABI |
| Qt Network version error | Select Qt 6.12.1 or newer and configure a fresh build directory. Check both kits for Android and the static prefix for the portable EXE. |

Release validation and current test commands are in [Testing](testing.md). Keep SDK advisories and
dependency checks distinct from evidence that a particular application build was tested.

## Revision 0.2.5

App/API version `0.2.5` uses Android version code 176 and minimum/latest `0.2.5`.
MAN.14–18 now require photographs for applicable readings and observations for N/A. Upgrade app
and server together; preserve local reports. A rejected pending closure becomes editable with its
answers/evidence retained. Background signing, clockwise photo rotation and observer-cache closure
refresh are covered by native/API/UI tests. Accepted closed history is unchanged.

## Revision 0.2.4

App/API version is `0.2.4`, Android version code 175, minimum compatible client `0.2.2`.
The server fixes first-time contract presentation writes on PostgreSQL by checking an explicit
`RETURNING` result instead of INSERT `rowcount`. This repairs saves from older compatible clients
too. The app verifies saved settings with an independent read, keeps success/error feedback beside
the controls and permits settings writes while independent evidence downloads continue.

Update the server and its latest-client policy, then update the app in place. Save the intended
contract format again: earlier rejected transactions left the default LEM selection in the database.
Existing reports/evidence and administrator/technician ownership remain unchanged. Real PostgreSQL
and SQLite tests cover restart, concurrent administrators and PDF/ZIP output; native/QML tests cover
lost acknowledgements, failures, durable local settings and persistent save feedback.

## Revision 0.2.3

This compatible patch repairs PDF/ZIP exports of reports cached before contract presentation was
introduced. Missing contract IDs are recovered from catalogue data or a read-only report lookup;
an administrator can export a technician's closed report with the current contract issuer/logos
without modifying its owner, answers, evidence or revision. Unknown/invalid lookup responses do
not overwrite an export destination with the old default brand.

App/API version is `0.2.3`, Android version code 174, checklist version 6. Keep the minimum client
at `0.2.2` and promote latest to `0.2.3`: older compatible clients receive an update notice. Update
the server's latest-version policy before updating the app in place. No report/data migration or
reimport is required. The native/API regressions include administrator exports of technician reports,
missing legacy IDs/catalogues, direct PDFs, PDFs inside ZIPs and failed-lookup destination protection.

## Revision 0.2.2

This revision aligns the app and API at 0.2.2, Android version code 173, and checklist version 6.
It includes the revised checklist rules and N/A suggestions, optional general observations in
all groups, required technician signature on closure, 120-second/60-MiB videos and 400-MiB
report evidence totals. Synchronization fixes recover null optional answers, keep the pending
counter current and allow adding evidence while a draft is being synchronized. Evidence downloads
protect actions on their own report while allowing work on other reports. Contracts in retention
suspend their pending reports durably until a fresh contract list confirms restoration.
Desktop administrators can correct closed reports through atomic replacement. Contract branding
is applied from its save acknowledgement and checked before online exports. Evidence downloads
share a bounded server cache and retain independent cancellation/range state.

Both user manuals are editable Markdown/Typst sources with regenerated PDFs for 0.2.0.

Deploy the matching server policy and update the app in place, retaining package ID `pt.lem.app`
and the existing signing key. Default minimum/latest client versions are `0.2.2`/`0.2.2`:
earlier apps do not understand replacement tombstones and cannot safely preserve pending old-copy
changes. They must update before logging in to this server revision.
Follow the [version policy](../../Common/docs/maintenance.md#version-policy) for future changes.
Preserve local reports while updating; do not uninstall or
clear app data to resolve pending synchronization. Release artifacts still require the normal
build, signing and device checks; a source version bump does not publish an APK.

The user creates final commits. Prepare and review each repository separately, then let the
user execute the chosen commit, tag and push commands.
