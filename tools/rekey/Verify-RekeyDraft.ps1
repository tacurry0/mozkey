param(
    [Parameter(Mandatory = $true)][string]$MsiPath
)
$ErrorActionPreference = 'Stop'
$path = (Resolve-Path -LiteralPath $MsiPath).Path
$installer = New-Object -ComObject WindowsInstaller.Installer
$db = $installer.OpenDatabase($path, 0)
function Read-MsiProperty([string]$Name) {
    # SQL identifiers use literal backticks. Construct with single quotes
    # so PowerShell cannot treat them as escape characters.
    $sql = 'SELECT `Value` FROM `Property` WHERE `Property` = ''{0}''' -f $Name
    $view = $db.OpenView($sql)
    try {
        $view.Execute()
        $record = $view.Fetch()
        if ($null -eq $record) { throw "Missing MSI property: $Name" }
        return [string]$record.StringData(1)
    } finally {
        $view.Close()
    }
}
$name = Read-MsiProperty 'ProductName'
$manufacturer = Read-MsiProperty 'Manufacturer'
$upgradeCode = Read-MsiProperty 'UpgradeCode'
$productCode = Read-MsiProperty 'ProductCode'
$version = Read-MsiProperty 'ProductVersion'
if ($name -cne 'Rekey') { throw "Unexpected ProductName: $name" }
if ($manufacturer -cne 'Rekey Project') { throw "Unexpected Manufacturer: $manufacturer" }
if ($upgradeCode.Trim('{}') -ine 'C4E6D9B2-7A13-4F85-9D20-8B6A3C7E14F5') {
    throw "Unexpected UpgradeCode: $upgradeCode"
}
if ($productCode -ieq $upgradeCode) { throw 'Invalid ProductCode' }
$versionText = Get-Content -Raw -LiteralPath (Join-Path $PSScriptRoot '../../src/version.bzl')
$major = [regex]::Match($versionText, '(?m)^MOZKEY_RELEASE_VERSION_MAJOR = (\d+)\s*$')
$minor = [regex]::Match($versionText, '(?m)^MOZKEY_RELEASE_VERSION_MINOR = (\d+)\s*$')
$patch = [regex]::Match($versionText, '(?m)^MOZKEY_RELEASE_VERSION_PATCH = (\d+)\s*$')
if (-not ($major.Success -and $minor.Success -and $patch.Success)) { throw 'Missing release version' }
$expected = '{0}.{1}.{2}' -f (102 + [int]$major.Groups[1].Value), $minor.Groups[1].Value, $patch.Groups[1].Value
if ($version -cne $expected -or [version]$version -le [version]'101.1.0') {
    throw "MSI version $version is not the expected newer version $expected"
}
Write-Host "Verified Rekey MSI identity and upgrade version ordering: $version"

# Verify the MSI itself, not only the version generator. The first release's
# versioned binaries are all 101.1.0.0. A lower PE version can leave stale files.
$pin = (Get-Content -Raw (Join-Path $PSScriptRoot 'installer_history.json') | ConvertFrom-Json).First
if ($productCode -notmatch '^\{[0-9A-F]{8}(?:-[0-9A-F]{4}){3}-[0-9A-F]{12}\}$' -or
    $productCode -ieq $pin.product -or $upgradeCode -ine $pin.upgrade) {
    throw 'Expected a new ProductCode in the existing Rekey upgrade family'
}
if ($db.SummaryInformation(0).Property(7) -ine 'x64;1041') { throw 'Expected x64 Japanese MSI' }
if ((Get-AuthenticodeSignature -LiteralPath $path).Status -ne 'NotSigned') {
    throw 'Expected an unsigned Rekey draft; signing is not part of this lane'
}
$view = $db.OpenView('SELECT `FileName`, `Version` FROM `File`')
$versions = @{}
try {
    $view.Execute()
    while ($row = $view.Fetch()) {
        $file = ([string]$row.StringData(1) -split '\|')[-1]
        if ($versions.ContainsKey($file)) { throw "Duplicate MSI file: $file" }
        $versions[$file] = [string]$row.StringData(2)
    }
} finally {
    $view.Close()
}
foreach ($file in @('rekey_server.exe','rekey_renderer.exe','mozc_tip32.dll','mozc_tip64.dll',
                    'mozc_tool.exe','mozc_broker.exe','mozc_cache_service.exe','mozc_zenz_scorer.exe')) {
    if ($versions[$file] -cne "$expected.0") { throw "Unexpected MSI File.Version for $file" }
}
foreach ($file in @('llama-server.exe','zenz-v3.2-small-Q5_K_M.gguf','credits_en.html',
                    'DICTIONARY_NOTICES.md','SudachiDict-LEGAL.txt','THIRD_PARTY_NOTICES.md',
                    'Apache-2.0.txt','llama.cpp-MIT.txt','zenz-v3.2-small-gguf.txt')) {
    if (!$versions.ContainsKey($file)) { throw "Missing required file: $file" }
}
# Attributes: 0x002 OnlyDetect, 0x100 MinInclusive, 0x200 MaxInclusive.
$view = $db.OpenView('SELECT `UpgradeCode`, `VersionMin`, `VersionMax`, `Attributes`, `ActionProperty` FROM `Upgrade`')
$upgradeRules = @{}
try {
    $view.Execute()
    while ($row = $view.Fetch()) {
        $key = [string]$row.StringData(5)
        if ($upgradeRules.ContainsKey($key) -or $row.StringData(1) -ine $upgradeCode) {
            throw 'Unexpected or duplicate upgrade family'
        }
        $upgradeRules[$key] = @([string]$row.StringData(2), [string]$row.StringData(3), [int]$row.IntegerData(4))
    }
} finally {
    $view.Close()
}
if ($upgradeRules.Count -ne 2 -or
    ($upgradeRules['UPGRADING'] -join ':') -cne "0.0.0.0:${expected}:768" -or
    ($upgradeRules['NEWERVERSIONDETECTED'] -join ':') -cne "${expected}::2") {
    throw "Unexpected upgrade/downgrade rules for $expected"
}
Write-Host 'Verified unsigned MSI, architecture, PE versions, notices and upgrade boundaries'
