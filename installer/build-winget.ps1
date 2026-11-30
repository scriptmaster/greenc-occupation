[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Installer,
    [Parameter(Mandatory)][string]$Output,
    [string]$Version = '1.4.2',
    [switch]$AllowUnsigned
)

$ErrorActionPreference = 'Stop'
if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw 'Use the three-part MSI version.' }
$InstallerUrl = "https://occupation.in.msheriff.com/downloads/occupation-$Version.msi"
$schemaVersion = '1.28.0'

$file = Get-Item -LiteralPath $Installer
$signature = Get-AuthenticodeSignature -LiteralPath $file.FullName
if ($signature.Status -ne 'Valid' -and !($AllowUnsigned -and $signature.Status -eq 'NotSigned')) {
    throw 'Use a trusted signature, or pass -AllowUnsigned for an explicitly unsigned MSI.'
}

$msi = New-Object -ComObject WindowsInstaller.Installer
$db = $msi.GetType().InvokeMember('OpenDatabase', 'InvokeMethod', $null, $msi, @($file.FullName, 0))
function Read-MsiProperty([string]$Name) {
    $sql = 'SELECT `Value` FROM `Property` WHERE `Property` = ''' + $Name + ''''
    $view = $db.GetType().InvokeMember('OpenView', 'InvokeMethod', $null, $db, @($sql))
    try {
        [void]$view.GetType().InvokeMember('Execute', 'InvokeMethod', $null, $view, $null)
        $record = $view.GetType().InvokeMember('Fetch', 'InvokeMethod', $null, $view, $null)
        if (!$record) { throw "Installer property $Name is missing." }
        return $record.GetType().InvokeMember('StringData', 'GetProperty', $null, $record, @(1))
    } finally { [void]$view.GetType().InvokeMember('Close', 'InvokeMethod', $null, $view, $null) }
}

if ((Read-MsiProperty 'ProductVersion') -ne $Version -or (Read-MsiProperty 'ProductName') -ne 'Occupation Native') {
    throw 'The installer name or version does not match the release.'
}
$productCode = Read-MsiProperty 'ProductCode'
[void][guid]::Parse($productCode)

$sha = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash
$versionManifest = @"
# yaml-language-server: `$schema=https://aka.ms/winget-manifest.version.$schemaVersion.schema.json
PackageIdentifier: GreenC.Occupation
PackageVersion: $Version
DefaultLocale: en-US
ManifestType: version
ManifestVersion: $schemaVersion
"@
$localeManifest = @"
# yaml-language-server: `$schema=https://aka.ms/winget-manifest.defaultLocale.$schemaVersion.schema.json
PackageIdentifier: GreenC.Occupation
PackageVersion: $Version
PackageLocale: en-US
Publisher: GreenC
PublisherUrl: https://msheriff.in/
PublisherSupportUrl: https://github.com/scriptmaster/greenc-occupation/issues
PrivacyUrl: https://occupation.in.msheriff.com/#privacy
PackageName: Occupation
PackageUrl: https://occupation.in.msheriff.com/
License: Proprietary
Copyright: Copyright (c) 2026 GreenC
ShortDescription: Native Windows workspace for sprint planning, calls, and personal work tools.
Description: >-
  Occupation keeps sprint planning, a journal, recurring reminders, browser tabs,
  and workspace calls together on Windows.
ReleaseNotesUrl: https://github.com/scriptmaster/greenc-occupation/releases/tag/v$Version
Tags:
- productivity
- sprint-planning
- tasks
- workspace
ManifestType: defaultLocale
ManifestVersion: $schemaVersion
"@
$installerManifest = @"
# yaml-language-server: `$schema=https://aka.ms/winget-manifest.installer.$schemaVersion.schema.json
PackageIdentifier: GreenC.Occupation
PackageVersion: $Version
InstallerType: msi
Scope: user
Dependencies:
  PackageDependencies:
  - PackageIdentifier: Microsoft.EdgeWebView2Runtime
ProductCode: '$productCode'
AppsAndFeaturesEntries:
- DisplayName: Occupation Native
  Publisher: GreenC
  DisplayVersion: $Version
  ProductCode: '$productCode'
Installers:
- Architecture: x64
  InstallerUrl: $InstallerUrl
  InstallerSha256: $sha
ManifestType: installer
ManifestVersion: $schemaVersion
"@
$outputDir = New-Item -ItemType Directory -Path $Output -Force
$utf8 = [Text.UTF8Encoding]::new($false)
[IO.File]::WriteAllText((Join-Path $outputDir.FullName 'GreenC.Occupation.yaml'), $versionManifest + "`n", $utf8)
[IO.File]::WriteAllText((Join-Path $outputDir.FullName 'GreenC.Occupation.locale.en-US.yaml'), $localeManifest + "`n", $utf8)
[IO.File]::WriteAllText((Join-Path $outputDir.FullName 'GreenC.Occupation.installer.yaml'), $installerManifest + "`n", $utf8)
Get-Item -LiteralPath $outputDir.FullName
