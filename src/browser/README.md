# Occupation's Win32 browser host

The C code uses the COM interfaces in Microsoft's native WebView2 SDK. Use
the SDK include directory, pass its x64 import library to MinGW along with
ole32 and uuid, and stage WebView2Loader.dll beside the executable. The
application's C support code can link statically. The browser requires an
installed Microsoft Edge WebView2 Evergreen Runtime. The C interface and
loader do not require .NET.

The application initializes COM as a single-threaded apartment and pumps
Windows messages on the same thread. Each browser owns one controller. Pass
the same persistent profile directory to ordinary tabs for cookie and autofill
reuse. Destroy the controllers before destroying their host window or
uninitializing COM.

Ordinary browser controllers accept HTTP, HTTPS, and the blank page. Popup
requests are canceled in WebView2 and handed to the host for a tab decision.
Inline HTML is for app-owned content and requires a blank page. Request a PNG
capture after the page has painted. The completion callback borrows the bytes.

The Calls controller has its own profile and maps the bundled assets to the
fixed occupation-calls.test origin. Top-level navigation is pinned, and the
controller cancels popups and frame navigations. Camera and microphone access
use normal WebView2 prompts. Calls receives verified identity as JSON over the
native WebView2 channel after the bundled document finishes loading.

Company channel controllers use separate profiles and call the application's
current allowlist policy for HTTPS navigations and document loads. They deny
popups, downloads, and permission requests. Only ordinary browser profiles
enable password autosave and autofill. The password-clear operation removes
only saved passwords from its selected ordinary profile.

The smoke fixtures use separate profiles and capture real WebView2 viewports.
The Python runner verifies a browser pixel at 1920 × 958 from an inline HTML
document and checks that a loopback popup never received a request. The Calls
fixture runs the shipped assets with synthetic directory responses and no
live service access.
