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
    UpgradeFrom051 = 'i Previous051,i Candidate,reject Previous051,x Candidate'
    UpgradeFrom052 = 'i Previous052,i Candidate,reject Previous052,x Candidate'
    UpgradeFrom053 = 'i Previous053,i Candidate,reject Previous053,x Candidate'
    UpgradeFrom054 = 'i Previous054,i Candidate,reject Previous054,x Candidate'
    UpgradeFrom055 = 'i Previous055,i Candidate,reject Previous055,x Candidate'
    UpgradeFrom057 = 'i Previous057,i Candidate,reject Previous057,x Candidate'
    UpgradeFrom058 = 'i Previous058,i Candidate,reject Previous058,x Candidate'
    UpgradeFrom059 = 'i Previous059,i Candidate,reject Previous059,x Candidate'
    UpgradeFrom0510 = 'i Previous0510,i Candidate,reject Previous0510,x Candidate'
    UpgradeFrom0511 = 'i Previous0511,i Candidate,reject Previous0511,x Candidate'
    UpgradeFrom0512 = 'i Previous0512,i Candidate,reject Previous0512,x Candidate'
    UpgradeFrom0513 = 'i Previous0513,i Candidate,reject Previous0513,x Candidate'
    UpgradeFrom0514 = 'i Previous0514,i Candidate,reject Previous0514,x Candidate'
    UpgradeFrom0515 = 'i Previous0515,i Candidate,reject Previous0515,x Candidate'
    UpgradeFrom0516 = 'i Previous0516,i Candidate,reject Previous0516,x Candidate'
    UpgradeFrom0517 = 'i Previous0517,i Candidate,reject Previous0517,x Candidate'
    UpgradeFrom0518 = 'i Previous0518,i Candidate,reject Previous0518,x Candidate'
    UpgradeFrom0519 = 'i Previous0519,i Candidate,reject Previous0519,x Candidate'
    UpgradeFrom0520 = 'i Previous0520,i Candidate,reject Previous0520,x Candidate'
    UpgradeFrom0521 = 'i Previous0521,i Candidate,reject Previous0521,x Candidate'
    UpgradeFrom0522 = 'i Previous0522,i Candidate,reject Previous0522,x Candidate'
    UpgradeFrom0523 = 'i Previous0523,i Candidate,reject Previous0523,x Candidate'
    UpgradeFrom0524 = 'i Previous0524,i Candidate,reject Previous0524,x Candidate'
    UpgradeFrom0525 = 'i Previous0525,i Candidate,reject Previous0525,x Candidate'
    UpgradeFrom0526 = 'i Previous0526,i Candidate,reject Previous0526,x Candidate'
    UpgradeFrom0531 = 'i Previous0531,i Candidate,reject Previous0531,x Candidate'
    UpgradeFrom0539 = 'i Previous0539,i Candidate,reject Previous0539,x Candidate'
    UpgradeFrom0544 = 'i Previous0544,i Candidate,reject Previous0544,x Candidate'
    UpgradeFrom0550 = 'i Previous0550,i Candidate,reject Previous0550,x Candidate'
    UpgradeFrom0556 = 'i Previous0556,i Candidate,reject Previous0556,x Candidate'
    UpgradeFrom0560 = 'i Previous0560,i Candidate,reject Previous0560,x Candidate'
    UpgradeFrom0565 = 'i Previous0565,i Candidate,reject Previous0565,x Candidate'
    UpgradeFrom0569 = 'i Previous0569,i Candidate,reject Previous0569,x Candidate'
    UpgradeFrom0583 = 'i Previous0583,i Candidate,reject Previous0583,x Candidate'
    UpgradeFrom0591 = 'i Previous0591,i Candidate,reject Previous0591,x Candidate'
    UpgradeFrom0601 = 'i Previous0601,i Candidate,reject Previous0601,x Candidate'
    UpgradeFrom0608 = 'i Previous0608,i Candidate,reject Previous0608,x Candidate'
    UpgradeFrom0612 = 'i Previous0612,i Candidate,reject Previous0612,x Candidate'
    UpgradeFrom0619 = 'i Previous0619,i Candidate,reject Previous0619,x Candidate'
    UpgradeFrom0627 = 'i Previous0627,i Candidate,reject Previous0627,x Candidate'
    UpgradeFrom0640 = 'i Previous0640,i Candidate,reject Previous0640,x Candidate'
    UpgradeFrom0650 = 'i Previous0650,i Candidate,reject Previous0650,x Candidate'
    UpgradeFrom0660 = 'i Previous0660,i Candidate,reject Previous0660,x Candidate'
    UpgradeFrom0678 = 'i Previous0678,i Candidate,reject Previous0678,x Candidate'
    UpgradeFrom0683 = 'i Previous0683,i Candidate,reject Previous0683,x Candidate'
    UpgradeFrom0687 = 'i Previous0687,i Candidate,reject Previous0687,x Candidate'
    UpgradeFrom0691 = 'i Previous0691,i Candidate,reject Previous0691,x Candidate'
    UpgradeFrom0696 = 'i Previous0696,i Candidate,reject Previous0696,x Candidate'
    UpgradeFrom0702 = 'i Previous0702,i Candidate,reject Previous0702,x Candidate'
    UpgradeFrom0706 = 'i Previous0706,i Candidate,reject Previous0706,x Candidate'
    UpgradeFrom0712 = 'i Previous0712,i Candidate,reject Previous0712,x Candidate'
    UpgradeFrom0723 = 'i Previous0723,i Candidate,reject Previous0723,x Candidate'
    UpgradeFrom0734 = 'i Previous0734,i Candidate,reject Previous0734,x Candidate'
    UpgradeFrom0741 = 'i Previous0741,i Candidate,reject Previous0741,x Candidate'
    UpgradeFrom0746 = 'i Previous0746,i Candidate,reject Previous0746,x Candidate'
    UpgradeFrom0752 = 'i Previous0752,i Candidate,reject Previous0752,x Candidate'
    UpgradeFrom0757 = 'i Previous0757,i Candidate,reject Previous0757,x Candidate'
    UpgradeFrom0764 = 'i Previous0764,i Candidate,reject Previous0764,x Candidate'
    UpgradeFrom0769 = 'i Previous0769,i Candidate,reject Previous0769,x Candidate'
    UpgradeFrom0773 = 'i Previous0773,i Candidate,reject Previous0773,x Candidate'
    UpgradeFrom0777 = 'i Previous0777,i Candidate,reject Previous0777,x Candidate'
    UpgradeFrom0784 = 'i Previous0784,i Candidate,reject Previous0784,x Candidate'
    UpgradeFrom0790 = 'i Previous0790,i Candidate,reject Previous0790,x Candidate'
    UpgradeFrom0796 = 'i Previous0796,i Candidate,reject Previous0796,x Candidate'
    UpgradeFrom0800 = 'i Previous0800,i Candidate,reject Previous0800,x Candidate'
    UpgradeFrom0805 = 'i Previous0805,i Candidate,reject Previous0805,x Candidate'
    UpgradeFrom0813 = 'i Previous0813,i Candidate,reject Previous0813,x Candidate'
    UpgradeFrom0820 = 'i Previous0820,i Candidate,reject Previous0820,x Candidate'
    UpgradeFrom0824 = 'i Previous0824,i Candidate,reject Previous0824,x Candidate'
    UpgradeFrom0828 = 'i Previous0828,i Candidate,reject Previous0828,x Candidate'
    UpgradeFrom0840 = 'i Previous0840,i Candidate,reject Previous0840,x Candidate'
    UpgradeFrom0850 = 'i Previous0850,i Candidate,reject Previous0850,x Candidate'
    UpgradeFrom0857 = 'i Previous0857,i Candidate,reject Previous0857,x Candidate'
    UpgradeFrom0876 = 'i Previous0876,i Candidate,reject Previous0876,x Candidate'
    UpgradeFrom0883 = 'i Previous0883,i Candidate,reject Previous0883,x Candidate'
    UpgradeFrom0891 = 'i Previous0891,i Candidate,reject Previous0891,x Candidate'
    UpgradeFrom0899 = 'i Previous0899,i Candidate,reject Previous0899,x Candidate'
    UpgradeFrom0901 = 'i Previous0901,i Candidate,reject Previous0901,x Candidate'
    UpgradeFrom0910 = 'i Previous0910,i Candidate,reject Previous0910,x Candidate'
    UpgradeFrom0917 = 'i Previous0917,i Candidate,reject Previous0917,x Candidate'
    UpgradeFrom0923 = 'i Previous0923,i Candidate,reject Previous0923,x Candidate'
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
$expectedKeys = @{Upgrade='First'; UpgradeFrom051='Previous051'; UpgradeFrom052='Previous052'; UpgradeFrom053='Previous053'; UpgradeFrom054='Previous054'; UpgradeFrom055='Previous055'; UpgradeFrom057='Previous057'; UpgradeFrom058='Previous058'; UpgradeFrom059='Previous059'; UpgradeFrom0510='Previous0510'; UpgradeFrom0511='Previous0511'; UpgradeFrom0512='Previous0512'; UpgradeFrom0513='Previous0513'; UpgradeFrom0514='Previous0514'; UpgradeFrom0515='Previous0515'; UpgradeFrom0516='Previous0516'; UpgradeFrom0517='Previous0517'; UpgradeFrom0518='Previous0518'; UpgradeFrom0519='Previous0519'; UpgradeFrom0520='Previous0520'; UpgradeFrom0521='Previous0521'; UpgradeFrom0522='Previous0522'; UpgradeFrom0523='Previous0523'; UpgradeFrom0524='Previous0524'; UpgradeFrom0525='Previous0525'; UpgradeFrom0526='Previous0526'; UpgradeFrom0531='Previous0531'; UpgradeFrom0539='Previous0539'; UpgradeFrom0544='Previous0544'; UpgradeFrom0550='Previous0550'; UpgradeFrom0556='Previous0556'; UpgradeFrom0560='Previous0560'; UpgradeFrom0565='Previous0565'; UpgradeFrom0569='Previous0569'; UpgradeFrom0583='Previous0583'; UpgradeFrom0591='Previous0591'; UpgradeFrom0601='Previous0601'; UpgradeFrom0608='Previous0608'; UpgradeFrom0612='Previous0612'; UpgradeFrom0619='Previous0619'; UpgradeFrom0627='Previous0627'; UpgradeFrom0640='Previous0640'; UpgradeFrom0650='Previous0650'; UpgradeFrom0660='Previous0660'; UpgradeFrom0678='Previous0678'; UpgradeFrom0683='Previous0683'; UpgradeFrom0687='Previous0687'; UpgradeFrom0691='Previous0691'; UpgradeFrom0696='Previous0696'; UpgradeFrom0702='Previous0702'; UpgradeFrom0706='Previous0706'; UpgradeFrom0712='Previous0712'; UpgradeFrom0723='Previous0723'; UpgradeFrom0734='Previous0734'; UpgradeFrom0741='Previous0741'; UpgradeFrom0746='Previous0746'; UpgradeFrom0752='Previous0752'; UpgradeFrom0757='Previous0757'; UpgradeFrom0764='Previous0764'; UpgradeFrom0769='Previous0769'; UpgradeFrom0773='Previous0773'; UpgradeFrom0777='Previous0777'; UpgradeFrom0784='Previous0784'; UpgradeFrom0790='Previous0790'; UpgradeFrom0796='Previous0796'; UpgradeFrom0800='Previous0800'; UpgradeFrom0805='Previous0805'; UpgradeFrom0813='Previous0813'; UpgradeFrom0820='Previous0820'; UpgradeFrom0824='Previous0824'; UpgradeFrom0828='Previous0828'; UpgradeFrom0840='Previous0840'; UpgradeFrom0850='Previous0850'; UpgradeFrom0857='Previous0857'; UpgradeFrom0876='Previous0876'; UpgradeFrom0883='Previous0883'; UpgradeFrom0891='Previous0891'; UpgradeFrom0899='Previous0899'; UpgradeFrom0901='Previous0901'; UpgradeFrom0910='Previous0910'; UpgradeFrom0917='Previous0917'; UpgradeFrom0923='Previous0923'; RemoveRekey='Peer'; RemoveMozkey='Peer'}
foreach ($key in $expectedKeys.Keys) {
    if ((Get-HistoryKey $key) -cne $expectedKeys[$key]) { throw "Incorrect fixture: $key" }
}
Assert-Rejected { Get-HistoryKey 'Clean' } 'Unexpected history'
Assert-Rejected { Get-HistoryKey 'unknown' } 'Unexpected history'
$testProduct = '{11111111-1111-1111-1111-111111111111}'
$family = $pins.First.upgrade
Assert-UpgradeLineage $pins '102.9.36' $testProduct $family
foreach ($blocked in '101.1.0', '102.5.0', '102.5.1', '102.5.2', '102.5.3', '102.5.4', '102.5.5', '102.5.6', '102.5.7', '102.5.8', '102.5.9', '102.5.10', '102.5.11', '102.5.12', '102.5.13', '102.5.14', '102.5.15', '102.5.16', '102.5.17', '102.5.18', '102.5.19', '102.5.20', '102.5.21', '102.5.22', '102.5.23', '102.5.24', '102.5.25', '102.5.26', '102.5.31', '102.5.39', '102.5.44', '102.5.50', '102.5.56', '102.5.60', '102.5.65', '102.5.69', '102.5.83', '102.5.91', '102.6.1', '102.6.8', '102.6.12', '102.6.19', '102.6.27', '102.6.40', '102.6.50', '102.6.60', '102.6.78', '102.6.83', '102.6.87', '102.6.91', '102.6.96', '102.7.2', '102.7.6', '102.7.12', '102.7.23', '102.7.34') {
    Assert-Rejected { Assert-UpgradeLineage $pins $blocked $testProduct $family } 'Not a newer'
}
foreach ($used in $pins.First.product, $pins.Previous051.product, $pins.Previous052.product, $pins.Previous053.product, $pins.Previous054.product, $pins.Previous055.product, $pins.Previous057.product, $pins.Previous058.product, $pins.Previous059.product, $pins.Previous0510.product, $pins.Previous0511.product, $pins.Previous0512.product, $pins.Previous0513.product, $pins.Previous0514.product, $pins.Previous0515.product, $pins.Previous0516.product, $pins.Previous0517.product, $pins.Previous0518.product, $pins.Previous0519.product, $pins.Previous0520.product, $pins.Previous0521.product, $pins.Previous0522.product, $pins.Previous0523.product, $pins.Previous0524.product, $pins.Previous0525.product, $pins.Previous0526.product, $pins.Previous0531.product, $pins.Previous0539.product, $pins.Previous0544.product, $pins.Previous0550.product, $pins.Previous0556.product, $pins.Previous0560.product, $pins.Previous0565.product, $pins.Previous0569.product, $pins.Previous0583.product, $pins.Previous0591.product, $pins.Previous0601.product, $pins.Previous0608.product, $pins.Previous0612.product, $pins.Previous0619.product, $pins.Previous0627.product, $pins.Previous0640.product, $pins.Previous0650.product, $pins.Previous0660.product, $pins.Previous0678.product, $pins.Previous0683.product, $pins.Previous0687.product, $pins.Previous0691.product, $pins.Previous0696.product, $pins.Previous0702.product, $pins.Previous0706.product, $pins.Previous0712.product, $pins.Previous0723.product, $pins.Previous0734.product, $pins.Previous0741.product, $pins.Previous0746.product, $pins.Previous0752.product, $pins.Previous0757.product, $pins.Previous0764.product, $pins.Previous0769.product, $pins.Previous0773.product, $pins.Previous0777.product, $pins.Previous0784.product, $pins.Previous0790.product, $pins.Previous0796.product, $pins.Previous0800.product, $pins.Previous0805.product, $pins.Previous0813.product, $pins.Previous0820.product, $pins.Previous0824.product, $pins.Previous0828.product, $pins.Previous0840.product, $pins.Previous0850.product, $pins.Previous0857.product, $pins.Previous0876.product, $pins.Previous0883.product, $pins.Previous0891.product, $pins.Previous0899.product, $pins.Previous0901.product, $pins.Previous0910.product, $pins.Previous0917.product, $pins.Previous0923.product, $pins.Peer.product) {
    Assert-Rejected { Assert-UpgradeLineage $pins '102.9.36' $used $family } 'Not a newer|collision'
}
Assert-Rejected { Assert-UpgradeLineage $pins '102.9.36' $testProduct $pins.Peer.upgrade } 'Not a newer'
foreach ($name in 'First','Previous051','Previous052','Previous053','Previous054','Previous055','Previous057','Previous058','Previous059','Previous0510','Previous0511','Previous0512','Previous0513','Previous0514','Previous0515','Previous0516','Previous0517','Previous0518','Previous0519','Previous0520','Previous0521','Previous0522','Previous0523','Previous0524','Previous0525','Previous0526','Previous0531','Previous0539','Previous0544','Previous0550','Previous0556','Previous0560','Previous0565','Previous0569','Previous0583','Previous0591','Previous0601','Previous0608','Previous0612','Previous0619','Previous0627','Previous0640','Previous0650','Previous0660','Previous0678','Previous0683','Previous0687','Previous0691','Previous0696','Previous0702','Previous0706','Previous0712','Previous0723','Previous0734','Previous0741','Previous0746','Previous0752','Previous0757','Previous0764','Previous0769','Previous0773','Previous0777','Previous0784','Previous0790','Previous0796','Previous0800','Previous0805','Previous0813','Previous0820','Previous0824','Previous0828','Previous0840','Previous0850','Previous0857','Previous0876','Previous0883','Previous0891','Previous0899','Previous0901','Previous0910','Previous0917','Previous0923','Peer') {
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
Write-Host "Installer policy: $($scenarios.Count) lifecycle sequences, upgrade ordering, environment gate, digest and identity rejection, PowerShell syntax passed (no MSI executed)"
