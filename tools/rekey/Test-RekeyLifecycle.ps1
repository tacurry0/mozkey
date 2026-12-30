# Destructive by design: restricted to clean, ephemeral hosted Windows CI jobs.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][ValidateSet('Clean','Upgrade','UpgradeFrom051','UpgradeFrom052','UpgradeFrom053','UpgradeFrom054','UpgradeFrom055','UpgradeFrom057','UpgradeFrom058','UpgradeFrom059','UpgradeFrom0510','UpgradeFrom0511','UpgradeFrom0512','UpgradeFrom0513','UpgradeFrom0514','UpgradeFrom0515','UpgradeFrom0516','UpgradeFrom0517','UpgradeFrom0518','UpgradeFrom0519','UpgradeFrom0520','UpgradeFrom0521','UpgradeFrom0522','UpgradeFrom0523','UpgradeFrom0524','UpgradeFrom0525','UpgradeFrom0526','UpgradeFrom0531','UpgradeFrom0539','UpgradeFrom0544','UpgradeFrom0550','UpgradeFrom0556','UpgradeFrom0560','UpgradeFrom0565','UpgradeFrom0569','UpgradeFrom0583','UpgradeFrom0591','UpgradeFrom0601','UpgradeFrom0608','UpgradeFrom0612','UpgradeFrom0619','UpgradeFrom0627','UpgradeFrom0640','UpgradeFrom0650','UpgradeFrom0660','UpgradeFrom0678','UpgradeFrom0683','UpgradeFrom0687','UpgradeFrom0691','UpgradeFrom0696','UpgradeFrom0702','UpgradeFrom0706','UpgradeFrom0712','UpgradeFrom0723','UpgradeFrom0734','UpgradeFrom0741','UpgradeFrom0746','UpgradeFrom0752','UpgradeFrom0757','UpgradeFrom0764','UpgradeFrom0769','UpgradeFrom0773','UpgradeFrom0777','UpgradeFrom0784','UpgradeFrom0790','UpgradeFrom0796','UpgradeFrom0800','UpgradeFrom0805','UpgradeFrom0813','UpgradeFrom0820','UpgradeFrom0824','UpgradeFrom0828','UpgradeFrom0840','UpgradeFrom0850','UpgradeFrom0857','UpgradeFrom0876','UpgradeFrom0883','UpgradeFrom0891','UpgradeFrom0899','UpgradeFrom0901','UpgradeFrom0910','UpgradeFrom0917','UpgradeFrom0923','RemoveRekey','RemoveMozkey')][string]$Scenario,
    [Parameter(Mandatory)][string]$CandidateMsi,
    [Parameter(Mandatory)][string]$CandidateSha256,
    [string]$HistoricalMsi
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot/InstallerChecks.ps1"
Assert-DisposableDraftHost

$pins = Get-Content -Raw (Join-Path $PSScriptRoot 'installer_history.json') | ConvertFrom-Json
$msi = @{Candidate = (Resolve-Path -LiteralPath $CandidateMsi).Path}
$digests = @{Candidate = $CandidateSha256}
Assert-MsiHash $msi.Candidate $digests.Candidate
& "$PSScriptRoot/Verify-RekeyDraft.ps1" -MsiPath $msi.Candidate
$metadata = @{Candidate = Get-MsiFields $msi.Candidate}
if ($Scenario -ne 'Clean') {
    $kind = Get-HistoryKey $Scenario
    $pin = $pins.$kind
    if ($env:REKEY_HISTORY_RUN -cne [string]$pin.run -or
        $env:REKEY_HISTORY_ARTIFACT -cne [string]$pin.artifact -or
        (Get-Item -LiteralPath $HistoricalMsi).Length -ne $pin.bytes) {
        throw 'Historical source or size mismatch; refusing execution'
    }
    $msi[$kind] = (Resolve-Path -LiteralPath $HistoricalMsi).Path
    $digests[$kind] = $pins.$kind.sha256
    Assert-MsiHash $msi[$kind] $digests[$kind]
    $metadata[$kind] = Get-MsiFields $msi[$kind]
    Assert-HistoricalIdentity $metadata[$kind] $pins.$kind
    if ($Scenario -ceq 'UpgradeFrom0515') {
        # The same optional read-only extractor can be supplied to the user
        # if the installed model is not available. Verify it on Windows.
        $modelOut=Join-Path $env:RUNNER_TEMP 'rekey-0515-extracted-model.gguf'
        & "$PSScriptRoot/ExtractModel-0515.ps1" -OldMsi $msi[$kind] -OutputModel $modelOut
        Assert-MsiHash $modelOut '29c223d4c23327b80fd13ebb5ab2555057a46317997d5da391584ffbef0db673'
        Write-Host 'Exact historical model extraction passed.'
    }
}

# No generic process termination, profile cleanup, default-IME override or
# full verbose logs in evidence. A failed job's VM is discarded by the host.
$identity = @{
    Rekey = @{
        Directory = 'Rekey'; Prefix = 'rekey'
        Clsid = '{A7B6E142-5F83-4A9D-B721-0F8E4C6D239A}'
        Profile = '{DA4C7E19-8B25-4F63-A9D0-5E217BC846F2}'
    }
    Mozkey = @{
        Directory = 'Mozc'; Prefix = 'mozc'
        Clsid = '{10A67BC8-22FA-4A59-90DC-2546652C56BF}'
        Profile = '{186F700C-71CF-43FE-A00E-AACB1D9E6D3D}'
    }
}
$programs = ${env:ProgramFiles(x86)}
# Resolve the actual LocalLow known folder rather than AppData\Local.
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class RekeyTestHost {
  [DllImport("shell32.dll", ExactSpelling=true, PreserveSig=false)]
  public static extern void SHGetKnownFolderPath(
    [MarshalAs(UnmanagedType.LPStruct)] Guid rfid, uint flags, IntPtr token,
    [MarshalAs(UnmanagedType.LPWStr)] out string path);
  [DllImport("msi.dll", CharSet=CharSet.Unicode, ExactSpelling=true)]
  public static extern int MsiQueryProductStateW(string productCode);
}
'@
$low = ''
[RekeyTestHost]::SHGetKnownFolderPath([guid]'A520A1A4-1780-4FF6-BD18-167343C5AF16', 0, [IntPtr]::Zero, [ref]$low)
if (!$low -or !$programs) { throw 'Unknown profile or application directory' }
$fixtureArgs = @()
if ($Scenario -cin @('UpgradeFrom052','UpgradeFrom053','UpgradeFrom054','UpgradeFrom055','UpgradeFrom057','UpgradeFrom058','UpgradeFrom059','UpgradeFrom0510','UpgradeFrom0511','UpgradeFrom0512','UpgradeFrom0513','UpgradeFrom0514','UpgradeFrom0515','UpgradeFrom0516','UpgradeFrom0517','UpgradeFrom0518','UpgradeFrom0519','UpgradeFrom0520','UpgradeFrom0521','UpgradeFrom0522','UpgradeFrom0523','UpgradeFrom0524','UpgradeFrom0525','UpgradeFrom0526','UpgradeFrom0531','UpgradeFrom0539','UpgradeFrom0544','UpgradeFrom0550','UpgradeFrom0556','UpgradeFrom0560','UpgradeFrom0565','UpgradeFrom0569','UpgradeFrom0583','UpgradeFrom0591','UpgradeFrom0601','UpgradeFrom0608','UpgradeFrom0612','UpgradeFrom0619','UpgradeFrom0627','UpgradeFrom0640','UpgradeFrom0650','UpgradeFrom0660','UpgradeFrom0678','UpgradeFrom0683','UpgradeFrom0687','UpgradeFrom0691','UpgradeFrom0696','UpgradeFrom0702','UpgradeFrom0706','UpgradeFrom0712','UpgradeFrom0723','UpgradeFrom0734','UpgradeFrom0741','UpgradeFrom0746','UpgradeFrom0752','UpgradeFrom0757','UpgradeFrom0764','UpgradeFrom0769','UpgradeFrom0773','UpgradeFrom0777','UpgradeFrom0784','UpgradeFrom0790','UpgradeFrom0796','UpgradeFrom0800','UpgradeFrom0805','UpgradeFrom0813','UpgradeFrom0820','UpgradeFrom0824','UpgradeFrom0828','UpgradeFrom0840','UpgradeFrom0850','UpgradeFrom0857','UpgradeFrom0876','UpgradeFrom0883','UpgradeFrom0891','UpgradeFrom0899','UpgradeFrom0901','UpgradeFrom0910','UpgradeFrom0917','UpgradeFrom0923')) { $fixtureArgs += '--rekey-spelling-off' }
$fixtures = python -B "$PSScriptRoot/installer_fixtures.py" @fixtureArgs | ConvertFrom-Json
if ($LASTEXITCODE -ne 0) { throw 'Synthetic profile generation failed' }
$seeded = @{}
$active = @{}

function Read-RegistryValue([string]$Hive, [int]$Bits, [string]$Key, [string]$Value) {
    $h = [Microsoft.Win32.RegistryKey]::OpenBaseKey($Hive, "Registry$Bits")
    try {
        $k = $h.OpenSubKey($Key, $false)
        if (!$k) { return $null }
        try { return $k.GetValue($Value) } finally { $k.Dispose() }
    } finally { $h.Dispose() }
}

function Assert-Profile([string]$Product) {
    $profile = Join-Path $low $identity[$Product].Directory
    $seed = !$seeded.ContainsKey($Product)
    if ($seed -and !$active.ContainsKey($Product)) { return }
    if ($seed) {
        [IO.Directory]::CreateDirectory($profile) | Out-Null
        if ((Get-Item -LiteralPath $profile).Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw 'Unexpected profile reparse point'
        }
    }
    foreach ($leaf in @('config1.db','user_dictionary.db')) {
        $path = Join-Path $profile $leaf
        $expected = $fixtures.$Product.$leaf
        if ($seed) {
            # Never overwrite an existing config/dictionary, even on a CI VM.
            $file = [IO.File]::Open($path, 'CreateNew', 'Write', 'None')
            try {
                $bytes = [Convert]::FromBase64String($expected)
                $file.Write($bytes, 0, $bytes.Length)
            } finally { $file.Dispose() }
        }
        if ([Convert]::ToBase64String([IO.File]::ReadAllBytes($path)) -cne $expected) {
            throw "$Product synthetic $leaf changed"
        }
    }
    $seeded[$Product] = $true
}

function Assert-Registration([string]$Product) {
    $spec = $identity[$Product]
    $name = $spec.Directory
    $path = Join-Path $programs $name
    $installed = $active.ContainsKey($Product)
    $service = "${name}CacheService"
    $image = Read-RegistryValue LocalMachine 64 "SYSTEM\CurrentControlSet\Services\$service" 'ImagePath'
    $svc = Get-Service -Name $service -ErrorAction SilentlyContinue
    if ([bool]$svc -ne $installed -or [bool]$image -ne $installed -or
        ($installed -and $image.Trim('"') -ine (Join-Path $path 'mozc_cache_service.exe'))) {
        throw "$Product service mismatch"
    }
    if ($svc) { $svc.Dispose() }
    foreach ($bits in 32, 64) {
        $dll = Read-RegistryValue ClassesRoot $bits "CLSID\$($spec.Clsid)\InprocServer32" ''
        if ([bool]$dll -ne $installed -or ($installed -and $dll -ine (Join-Path $path "mozc_tip$bits.dll"))) {
            throw "$Product COM mismatch ($bits)"
        }
    }
    $tip = "HKLM:\SOFTWARE\Microsoft\CTF\TIP\$($spec.Clsid)\LanguageProfile\0x00000411\$($spec.Profile)"
    if ((Test-Path -LiteralPath $tip) -ne $installed) { throw "$Product language profile mismatch" }
    $run = Read-RegistryValue LocalMachine 64 'Software\Microsoft\Windows\CurrentVersion\Run' "$name Prelauncher"
    if ([bool]$run -ne $installed -or ($installed -and $run -ine ('"{0}\mozc_broker.exe" --mode=prelaunch_processes' -f $path))) {
        throw "$Product prelauncher mismatch"
    }
    $drivers = @("$($spec.Prefix)_server", "$($spec.Prefix)_renderer")
    foreach ($exe in $drivers) {
        $entry = Read-RegistryValue LocalMachine 64 'SYSTEM\CurrentControlSet\Control\Terminal Server\SysProcs' "$exe.exe"
        if (($null -ne $entry) -ne $installed) { throw "$Product SysProcs mismatch" }
    }
    $executables = $drivers + @('mozc_tool','mozc_broker','mozc_cache_service','mozc_zenz_scorer','llama-server')
    $rules = @(Get-NetFirewallRule -PolicyStore ActiveStore -ErrorAction Stop |
               Where-Object DisplayName -Like "$name Offline - Block *")
    if ($rules.Count -ne (7 * [int]$installed)) { throw "$Product firewall count mismatch" }
    if ($installed) {
        foreach ($exe in $executables) {
            $expected = Join-Path $path "$exe.exe"
            $rule = @($rules | Where-Object DisplayName -eq "$name Offline - Block $exe outbound")
            if ($rule.Count -ne 1 -or $rule[0].Enabled -ne 'True' -or
                $rule[0].Direction -ne 'Outbound' -or $rule[0].Action -ne 'Block' -or
                [string]$rule[0].Profile -ne 'Any') {
                throw "$Product outbound block missing or misconfigured: $exe"
            }
            $filters = @($rule[0] | Get-NetFirewallApplicationFilter)
            if ($filters.Count -ne 1 -or [Environment]::ExpandEnvironmentVariables($filters[0].Program) -ine $expected) {
                throw "$Product firewall target mismatch: $exe"
            }
        }
        $expectedVersion = $metadata[$active[$Product]].ProductVersion
        $binaries = @($executables | Where-Object { $_ -ne 'llama-server' } | ForEach-Object { "$_.exe" })
        foreach ($binary in ($binaries + @('mozc_tip32.dll','mozc_tip64.dll'))) {
            $v = (Get-Item -LiteralPath (Join-Path $path $binary)).VersionInfo
            $version = ($v.FileMajorPart,$v.FileMinorPart,$v.FileBuildPart,$v.FilePrivatePart) -join '.'
            if ($version -cne "$expectedVersion.0") { throw "$Product stale PE: $binary" }
        }
        if ($active[$Product] -eq 'Candidate') {
            $lock = Get-Content -Raw "$PSScriptRoot/../../src/zenz_runtime/llama_runtime.lock.json" | ConvertFrom-Json
            Assert-MsiHash (Join-Path $path 'llama-server.exe') $lock.windows.x64.sha256
            Assert-MsiHash (Join-Path $path "models/$($lock.model.file)") $lock.model.sha256
            foreach ($file in 'Apache-2.0.txt','llama.cpp-MIT.txt','zenz-v3.2-small-gguf.txt','THIRD_PARTY_NOTICES.md',
                              'DICTIONARY_NOTICES.md','SudachiDict-LEGAL.txt') {
                $license = $file -notin @('DICTIONARY_NOTICES.md','SudachiDict-LEGAL.txt')
                $source = if ($license) { 'win32/installer/zenz_runtime/licenses' } else { 'data/installer' }
                $folder = if ($license) { 'licenses' } else { 'documents' }
                $hash = (Get-FileHash -LiteralPath "$PSScriptRoot/../../src/$source/$file" -Algorithm SHA256).Hash
                Assert-MsiHash (Join-Path $path "$folder/$file") $hash
            }
        }
    }
    Assert-Profile $Product
}

function Assert-IconIsolation {
    # Candidate's normal elevated style entry point, not a simulated registry
    # write. Both install orders must leave Mozkey's style/resource untouched.
    $keys = @{}
    foreach ($productName in 'Rekey', 'Mozkey') {
        $spec = $identity[$productName]
        $keys[$productName] = "SOFTWARE\Microsoft\CTF\TIP\$($spec.Clsid)\LanguageProfile\0x00000411\$($spec.Profile)"
    }
    $peerFile = Read-RegistryValue LocalMachine 64 $keys.Mozkey 'IconFile'
    $peerIndex = Read-RegistryValue LocalMachine 64 $keys.Mozkey 'IconIndex'
    $expectedFile = Join-Path $programs 'Rekey\mozc_tip32.dll'
    $tool = Join-Path $programs 'Rekey\mozc_tool.exe'
    if (!$peerFile -or (Read-RegistryValue LocalMachine 64 $keys.Rekey 'IconFile') -ine $expectedFile) {
        throw 'Missing installed profile icon resource'
    }
    $cases = [ordered]@{
        monochrome_black = 15; monochrome_white = 16; monochrome_high_contrast = 17
        invalid = 17; default = 0
    }
    foreach ($style in $cases.Keys) {
        $process = Start-Process -FilePath $tool -PassThru -ArgumentList @(
            '--mode=tsf_profile_icon_style_update', "--windows_ime_icon_style=$style"
        )
        $exit = if ($style -eq 'invalid') { 2 } else { 0 }
        if (!$process.WaitForExit(20000) -or $process.ExitCode -ne $exit) {
            throw "TSF icon helper failed: $style"
        }
        if ((Read-RegistryValue LocalMachine 64 $keys.Rekey 'IconFile') -ine $expectedFile -or
            (Read-RegistryValue LocalMachine 64 $keys.Rekey 'IconIndex') -ne $cases[$style] -or
            (Read-RegistryValue LocalMachine 64 $keys.Mozkey 'IconFile') -cne $peerFile -or
            (Read-RegistryValue LocalMachine 64 $keys.Mozkey 'IconIndex') -ne $peerIndex) {
            throw "TSF icon isolation check failed: $style"
        }
    }
    Write-Host 'TSF icon isolation: four styles and invalid argument passed'
}

function Assert-ExpectedState {
    foreach ($kind in $metadata.Keys) {
        $fields = $metadata[$kind]
        $state = [RekeyTestHost]::MsiQueryProductStateW($fields.ProductCode)
        $expected = if ($active[$fields.ProductName] -eq $kind) { 5 } else { -1 }
        if ($state -ne $expected) { throw "$kind MSI state $state, expected $expected" }
    }
    Assert-Registration Rekey
    Assert-Registration Mozkey
}

foreach ($spec in $identity.Values) {
    if ((Test-Path -LiteralPath (Join-Path $programs $spec.Directory)) -or
        (Test-Path -LiteralPath (Join-Path $low $spec.Directory))) {
        throw 'Expected a clean, disposable Windows runner'
    }
}
Assert-ExpectedState
$step = 0
foreach ($action in (Get-InstallerPlan $Scenario)) {
    $verb, $kind = $action.Split(' ')
    $product = $metadata[$kind].ProductName
    $operation = if ($verb -eq 'reject') { 'i' } else { $verb }
    $log = Join-Path $env:RUNNER_TEMP "rekey-$Scenario-$(++$step).log"
    Assert-MsiHash $msi[$kind] $digests[$kind]
    $argsLine = '/{0} "{1}" /qn /norestart /L*v "{2}"' -f $operation, $msi[$kind], $log
    $result = Start-Process "$env:WINDIR\System32\msiexec.exe" -ArgumentList $argsLine -PassThru -Wait
    $code = $result.ExitCode
    Write-Host "$Scenario $action exit=$code (3010 means restart requested, NOT reboot-tested)"
    if ($verb -eq 'reject') {
        if ($code -ne 1603 -or !(Select-String -Path $log -SimpleMatch 'NewerVersionError' -Quiet)) {
            throw 'No evidence of a deliberate MSI downgrade rejection'
        }
    } elseif ($code -notin @(0,3010)) {
        throw "MSI step failed: $action ($code)"
    } elseif ($verb -eq 'i') {
        $active[$product] = $kind
    } else {
        $active.Remove($product)
    }
    if ($active['Rekey'] -eq 'Candidate' -and $active.ContainsKey('Mozkey')) {
        Assert-IconIsolation
    }
    Assert-ExpectedState
    if ($Scenario -ceq 'UpgradeFrom0515' -and $verb -ceq 'i' -and $kind -ceq 'Candidate') {
        & "$PSScriptRoot/Test-RekeyOfflineModel.ps1" -InstallDir (Join-Path $programs 'Rekey')
    }
    Write-Host "$Scenario $action registration, service, COM/TSF, firewall, profile bytes and version checks passed"
}
if ($active.Count) { throw 'An installation remains' }
