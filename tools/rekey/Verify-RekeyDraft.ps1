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
