# Portable tests. No Windows API, installer execution, profile writes or downloads.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/InstallerChecks.ps1"

function Assert-Rejected([scriptblock]$Operation, [string]$Pattern) {
    try { & $Operation }
    catch {
        if ($_.Exception.Message -match $Pattern) { return }
        throw
    }
    throw "Expected rejection: $Pattern"
}

# COM automation methods can emit empty strings in addition to the record.
class RekeyTestMsiRecord {
    [string] $Value
    [string] StringData([int]$Field) {
        if ($Field -ne 1) { throw 'Unexpected property column' }
        return $this.Value
    }
}
class RekeyTestMsiView {
    [RekeyTestMsiRecord] $Record
    [bool] $Closed
    [string] Execute() { return '' }
    [RekeyTestMsiRecord] Fetch() { return $this.Record }
    [string] Close() { $this.Closed = $true; return '' }
}
class RekeyTestMsiDatabase {
    [RekeyTestMsiView] $View
    [RekeyTestMsiView] OpenView([string]$Query) {
        if ($Query -cne 'SELECT `Value` FROM `Property` WHERE `Property` = ''ProductName''') {
            throw 'Unexpected property SQL'
        }
        return $this.View
    }
}
$fakeDatabase = [RekeyTestMsiDatabase]::new()
$fakeDatabase.View = [RekeyTestMsiView]::new()
$fakeDatabase.View.Record = [RekeyTestMsiRecord]::new()
$fakeDatabase.View.Record.Value = 'Rekey'
$property = Read-MsiProperty $fakeDatabase 'ProductName'
if ($property -isnot [string] -or $property -cne 'Rekey' -or !$fakeDatabase.View.Closed) {
    throw 'MSI reader must return one raw string and close its view'
}
$fakeDatabase.View.Record.Value = ' Rekey '
if ((Read-MsiProperty $fakeDatabase 'ProductName') -cne ' Rekey ') {
    throw 'MSI reader must not hide actual whitespace from identity checks'
}
$fakeDatabase.View.Closed = $false
$fakeDatabase.View.Record = $null
Assert-Rejected { Read-MsiProperty $fakeDatabase 'ProductName' } 'Missing MSI property'
if (!$fakeDatabase.View.Closed) { throw 'MSI view was not closed after a missing property' }

$scenarios = @{
    Clean = 'i Candidate,x Candidate,i Candidate,x Candidate'
    Upgrade = 'i First,i Candidate,reject First,x Candidate'
    RemoveRekey = 'i Peer,i Candidate,x Candidate,x Peer'
    RemoveMozkey = 'i Candidate,i Peer,x Peer,x Candidate'
}
foreach ($scenario in $scenarios.Keys) {
    if (((Get-InstallerPlan $scenario) -join ',') -cne $scenarios[$scenario]) {
        throw "Unexpected operation sequence: $scenario"
    }
}
Assert-Rejected { Get-InstallerPlan 'other' } 'Unexpected scenario'
$original = $env:RUNNER_ENVIRONMENT
try {
    $env:RUNNER_ENVIRONMENT = 'self-hosted'
    Assert-Rejected { Assert-DisposableDraftHost } 'GitHub-hosted'
} finally {
    $env:RUNNER_ENVIRONMENT = $original
}

$path = Join-Path $PSScriptRoot 'installer_history.json'
$hash = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
Assert-MsiHash $path $hash.ToLowerInvariant()
Assert-Rejected { Assert-MsiHash $path ('0' * 64) } 'digest mismatch'
Assert-Rejected { Assert-MsiHash $path '' } 'digest mismatch'
$pins = Get-Content -Raw $path | ConvertFrom-Json
foreach ($name in 'First','Peer') {
    $pin = $pins.$name
    $fields = @{ ProductName=$pin.name; ProductVersion=$pin.version; ProductCode=$pin.product; UpgradeCode=$pin.upgrade }
    Assert-HistoricalIdentity $fields $pin
    foreach ($key in $fields.Keys) {
        $copy = $fields.Clone()
        $copy[$key] = 'wrong'
        Assert-Rejected { Assert-HistoricalIdentity $copy $pin } 'identity mismatch'
    }
}
foreach ($script in 'Verify-RekeyDraft.ps1','Test-RekeyLifecycle.ps1') {
    $errors = $null
    $null = [System.Management.Automation.Language.Parser]::ParseFile(
        (Join-Path $PSScriptRoot $script), [ref]$null, [ref]$errors)
    if ($errors.Count) { throw ($errors -join '; ') }
}
Write-Host 'Installer policy: 4 lifecycle sequences, environment gate, digest and identity rejection, PowerShell syntax passed (no MSI executed)'
