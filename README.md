# Occupation

Occupation is a Windows workspace for sprint planning, calls, browsing, and personal work tools.

<p>
  <a href="https://github.com/scriptmaster/greenc-occupation"><img src="server/site/badges/source.png" height="23" alt="Public GitHub source"></a>
  <a href="https://occupation.in.msheriff.com/security.html"><img src="server/site/badges/defender.png" height="23" alt="Defender reported no threats in the tested 1.4.2 release"></a>
</p>

[Windows download and screenshots](https://occupation.in.msheriff.com/) · [Release checks](https://occupation.in.msheriff.com/security.html)

The publisher makes this source available for inspection. The Windows installer is distributed as proprietary software.

The native desktop is a Windows x64 build. GreenC lowers the C entry point,
workspace code, platform bindings, and data client to C. MinGW GCC compiles and
links the generated code into a native Windows executable. The app binds to
Win32 and WebView2 through C APIs. The Go workspace service lives in `server/`.

## Build and run

Install x64 MinGW GCC with windres, GNU Make, Python, and the Microsoft Edge
WebView2 Evergreen Runtime. In a fresh checkout, extract the Microsoft
WebView2 SDK NuGet package and set `WEBVIEW2_SDK` to its `build/native`
directory, which contains `include` and `x64`. This workspace defaults to the
SDK 1.0.3650.58 copy in `archive/build-local/native-webview2/sdk/build/native`.

```powershell
make
.\build.bat
.\launch.bat
.\clean.bat
```

For a standalone clone, check out [GreenC](https://github.com/scriptmaster/greenc) and pass
`GREENC_ROOT=C:/Projects/greenc GREENC=C:/Projects/greenc/greenc.exe WEBVIEW2_SDK=...`
to Make. The extended Editor bundle is optional. Place the three Editor binaries in the sibling
Editor example if you want the local package to include it.

Run from `examples/occupation`. Plain `make` builds and launches the app.
`build.bat` only builds. `launch.bat` launches `bin/occupation.exe` if
present and builds and launches it otherwise. `clean.bat` removes `build/`
and preserves the runnable files in `bin/`. A successful build, test, or
package also removes `build/`.

The build stages the native WebView2 loader, Calls web assets, and the complete
GreenC Editor bundle when built in the sibling Editor example. The compiler
support code is statically linked. Evergreen supplies the browser engine.

The app starts borderless on the primary display. Alt+F4 closes the workspace.
The native desktop stores its own settings, browser profiles, and new local
documents under `%LOCALAPPDATA%\GreenC\OccupationNative`. The workspace data
client understands the existing DPAPI device identity and task cache for the
same API origin.

## Validation and rollback

Run `make installer` with x64 Python 3.12 to create
`bin/occupation-installer.msi`. The offline per-user installer embeds the
native runtime payload and adds an Occupation shortcut to Start. A successful
interactive install or upgrade opens the app. Silent installs and reruns of the
same version leave launch to the Start shortcut. Install with the standard
Windows Installer or `msiexec /i bin\occupation-installer.msi`.
Install the Evergreen runtime separately if needed. The Occupation website
serves this unsigned MSI at `/downloads/occupation-installer.msi`. The WPF
installer and its signed update feed remain available for older clients.

For a Store submission, run `installer/store.py` with Python 3.12, Pillow,
and the Windows SDK's MakeAppx. Supply the name, publisher, publisher display
name, and reserved app name from Partner Center. The script creates an unsigned
x64 MSIX for submission. Microsoft signs the package after certification.

The WPF project and its old installer are under `archive/legacy-dotnet/`.
The original sources and packaged 1.3.0 release are also preserved in
`archive/build/occupation-dotnet-1.3.0-backup.tar.gz`.

From `examples/occupation`, use the following commands with Pillow and NumPy
installed. The web fixture directory contains native WebView2 CapturePreview
images from the browser fixture tests. The capture script composes those
unscaled child viewports at the native host's viewport coordinates. The
comparator checks RGB equality at original resolution and reports a separate
score for visible edges. The Timesheet comparison uses the same underlying
synthetic attachment as the WPF fixture. Its test data directory contains
Windows DPAPI files readable by the account that generated them.

```powershell
$env:OCCUPATION_NATIVE_TIMESHEET_FIXTURE = (Resolve-Path archive/build-local/native-baseline/timesheet-data).Path
python -B test/capture_native_screenshots.py bin/occupation.exe archive/captures --web-fixtures archive/build-local/native-webview2
python -B test/compare_native_screenshots.py archive/captures --json archive/captures/report.json --diff-dir archive/captures/diffs
```

The native app has separate visual and functional acceptance checks.
Refer to the measured report for incomplete views and any frames below the
98% exact RGB threshold.

`make test` from `examples/occupation` exercises native window startup,
board rendering, and shutdown. The native browser, data, Docs, mail, and
DevOps fixtures exercise their respective subsystems with synthetic data.
Mail uses the Windows system `curl.exe` for IMAPS, POP3S, and SMTP with TLS.
The native inbox shows message numbers and raw message text.

The native Timesheet records attendance and can open saved DPAPI attachments.
Automatic desktop capture and local model descriptions are pending. Browser
windows opened as new native tabs currently have independent opener contexts.
