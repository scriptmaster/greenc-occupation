param(
    [Parameter(Mandatory)] [string]$Executable,
    [string]$Objdump = 'objdump.exe'
)

$ErrorActionPreference = 'Stop'
$binary = Get-Item -LiteralPath $Executable
$sections = & $Objdump -p $binary.FullName
if ($LASTEXITCODE -ne 0) { throw 'Could not inspect the executable.' }
$clr = $sections | Where-Object { $_ -match '^Entry e\s+0+\s+0+\s+CLR Runtime Header' }
if (-not $clr) { throw 'Expected an executable with an empty CLR header.' }

$dlls = [System.Collections.Generic.List[string]]::new()
$usesUcrt = $false
foreach ($line in $sections) {
    if ($line -notmatch '^\s*DLL Name:\s+(?<name>[\w.-]+\.dll)\s*$') { continue }
    if ($Matches.name -like 'api-ms-win-crt-*') {
        $usesUcrt = $true
    } else {
        $dlls.Add($Matches.name)
    }
}
if ($usesUcrt) { $dlls.Add('ucrtbase.dll') }

$dependencies = foreach ($dll in $dlls | Sort-Object -Unique) {
    $path = Join-Path $binary.DirectoryName $dll
    $source = 'bundled'
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        $path = Join-Path ([Environment]::SystemDirectory) $dll
        $source = 'Windows'
    }
    $file = Get-Item -LiteralPath $path -ErrorAction SilentlyContinue
    [ordered]@{ name = $dll; bytes = $file.Length; source = $source }
}

$wic = Get-Item -LiteralPath (Join-Path ([Environment]::SystemDirectory) 'WindowsCodecs.dll') -ErrorAction SilentlyContinue
$editorModule = Get-Item -LiteralPath (Join-Path $binary.DirectoryName 'editor/editor-visualize.dll') -ErrorAction SilentlyContinue

[ordered]@{
    exe = $binary.FullName
    bytes = $binary.Length
    clrRuntimeHeader = $false
    dependencies = @($dependencies)
    activatedWindowsComponent = @{ name = 'WindowsCodecs.dll'; bytes = $wic.Length; purpose = 'WIC image decoding' }
    optionalEditorModule = @{ name = 'editor-visualize.dll'; bytes = $editorModule.Length }
} | ConvertTo-Json -Depth 4
