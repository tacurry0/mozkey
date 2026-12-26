# Read-only helper for the exact previously delivered Rekey 0.5.15 MSI.
# Does not install, elevate, execute the MSI, change settings or download.
[CmdletBinding()]
param(
  [Parameter(Mandatory=$true)][string]$OldMsi,
  [Parameter(Mandatory=$true)][string]$OutputModel
)
$ErrorActionPreference = 'Stop'
$old = (Resolve-Path -LiteralPath $OldMsi).Path
$out = [IO.Path]::GetFullPath($OutputModel)
if (Test-Path -LiteralPath $out) { throw 'Output already exists. Select a new filename.' }
if (!(Test-Path -LiteralPath ([IO.Path]::GetDirectoryName($out)) -PathType Container)) {
  throw 'Output parent directory does not exist.'
}
$oldHash='56f06458e10304111a00c41d0088292fc106f620c3a309059e390e297ff0c2a8'
$cabHash='5f08e54a3b551165bccb9e32221036aa6be5b96f392831debbbec20da2a81731'
$modelHash='29c223d4c23327b80fd13ebb5ab2555057a46317997d5da391584ffbef0db673'
if ((Get-Item -LiteralPath $old).Length -ne 115027968 -or (Get-FileHash -LiteralPath $old -Algorithm SHA256).Hash -ine $oldHash) {
  throw 'Not the exact previously delivered 0.5.15 MSI.'
}
$work=Join-Path ([IO.Path]::GetTempPath()) ('RekeyModelExtract-'+[Guid]::NewGuid().ToString('N'))
$null=New-Item -ItemType Directory -Path $work
try {
  $cab=Join-Path $work 'Mozc.cab'
  $spans=@(
    ,@([long]2560000,[long]4096)
    ,@([long]2555904,[long]4096)
    ,@([long]2564096,[long]1634304)
    ,@([long]4202496,[long]4190208)
    ,@([long]8396800,[long]4190208)
    ,@([long]12591104,[long]4190208)
    ,@([long]16785408,[long]4190208)
    ,@([long]20979712,[long]4190208)
    ,@([long]25174016,[long]4190208)
    ,@([long]29368320,[long]4190208)
    ,@([long]33562624,[long]4190208)
    ,@([long]37756928,[long]4190208)
    ,@([long]41951232,[long]4190208)
    ,@([long]46145536,[long]4190208)
    ,@([long]50339840,[long]4190208)
    ,@([long]54534144,[long]4190208)
    ,@([long]58728448,[long]4190208)
    ,@([long]62922752,[long]4190208)
    ,@([long]67117056,[long]4190208)
    ,@([long]71311360,[long]4190208)
    ,@([long]75505664,[long]4190208)
    ,@([long]79699968,[long]4190208)
    ,@([long]83894272,[long]4190208)
    ,@([long]88088576,[long]4190208)
    ,@([long]92282880,[long]4190208)
    ,@([long]96477184,[long]4190208)
    ,@([long]100671488,[long]4190208)
    ,@([long]104865792,[long]4190208)
    ,@([long]109060096,[long]4190208)
    ,@([long]113254400,[long]1742040)
  )
  $src=[IO.File]::Open($old,[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
  try {
    $dst=[IO.File]::Open($cab,[IO.FileMode]::CreateNew,[IO.FileAccess]::Write,[IO.FileShare]::None)
    try {
      $buf=New-Object byte[] 1048576
      foreach($span in $spans) {
        $src.Position=[long]$span[0];[long]$remain=$span[1]
        while($remain -gt 0) {
          $chunk=[int][Math]::Min($remain,$buf.Length)
          $read=$src.Read($buf,0,$chunk)
          if($read -le 0) { throw 'Unexpected end of old MSI.' }
          $dst.Write($buf,0,$read);$remain-=$read
        }
      }
    } finally {$dst.Dispose()}
  } finally {$src.Dispose()}
  if ((Get-Item -LiteralPath $cab).Length -ne 112329944 -or (Get-FileHash -LiteralPath $cab -Algorithm SHA256).Hash -ine $cabHash) {
    throw 'CAB reconstruction hash mismatch.'
  }
  $expand=Join-Path $env:SystemRoot 'System32\expand.exe'
  & $expand $cab '-F:zenz_v3_2_small_Q5_K_M_gguf' $work
  if($LASTEXITCODE -ne 0) { throw 'Cabinet extraction failed.' }
  $extracted=Join-Path $work 'zenz_v3_2_small_Q5_K_M_gguf'
  if (!(Test-Path -LiteralPath $extracted -PathType Leaf) -or (Get-Item -LiteralPath $extracted).Length -ne 73871936 -or (Get-FileHash -LiteralPath $extracted -Algorithm SHA256).Hash -ine $modelHash) {
    throw 'The extracted model does not match the required model.'
  }
  [IO.File]::Move($extracted,$out)
  Write-Host "Verified model saved: $out"
} finally {
  # Only the unique directory generated above, never user files.
  Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue
}
