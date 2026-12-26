# CI-only real model inference after exact old-trial upgrade.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$InstallDir)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. "$PSScriptRoot/InstallerChecks.ps1"
Assert-DisposableDraftHost
$expected=Join-Path ${env:ProgramFiles(x86)} 'Rekey'
if ((Resolve-Path -LiteralPath $InstallDir).Path -ine $expected) {throw "Unexpected candidate installation path"}
$EvidenceDir=Join-Path $env:RUNNER_TEMP ("rekey-scorer-"+[Guid]::NewGuid().ToString("N"))
New-Item -ItemType Directory -Path $EvidenceDir | Out-Null

function Get-Utf8Text {
  param([Parameter(Mandatory)][string]$Base64)
  return [Text.Encoding]::UTF8.GetString([Convert]::FromBase64String($Base64))
}


function Read-Exactly {
  param(
    [Parameter(Mandatory)][System.IO.Stream]$Stream,
    [Parameter(Mandatory)][int]$Count
  )

  $buffer = [byte[]]::new($Count)
  $offset = 0
  while ($offset -lt $Count) {
    $read = $Stream.Read($buffer, $offset, $Count - $offset)
    if ($read -le 0) {
      throw "Unexpected EOF while reading named-pipe response."
    }
    $offset += $read
  }
  return ,$buffer
}

function Invoke-ZenzPipeRequest {
  param(
    [Parameter(Mandatory)][string]$Prompt,
    [uint32]$Generation,
    [uint32]$TimeoutMsec = 5000,
    [uint32]$MaxOutputChars = 32
  )

  $promptBytes = [Text.Encoding]::UTF8.GetBytes($Prompt)
  $pipe = [IO.Pipes.NamedPipeClientStream]::new(
    ".",
    "rekey_zenz_scorer",
    [IO.Pipes.PipeDirection]::InOut,
    [IO.Pipes.PipeOptions]::None
  )

  try {
    $pipe.Connect(7000)
    $headerStream = [IO.MemoryStream]::new()
    $writer = [IO.BinaryWriter]::new($headerStream, [Text.Encoding]::UTF8, $true)
    try {
      $writer.Write([uint32]0x315A4E5A)
      $writer.Write([uint16]1)
      $writer.Write([uint16]1)
      $writer.Write([uint32]$Generation)
      $writer.Write([uint32]$TimeoutMsec)
      $writer.Write([uint32]$MaxOutputChars)
      $writer.Write([uint32]$promptBytes.Length)
      $writer.Flush()
      $header = $headerStream.ToArray()
    }
    finally {
      $writer.Dispose()
      $headerStream.Dispose()
    }

    if ($header.Length -ne 24) {
      throw "Unexpected Zenz request header length: $($header.Length)"
    }

    $pipe.Write($header, 0, $header.Length)
    $pipe.Write($promptBytes, 0, $promptBytes.Length)
    $pipe.Flush()

    $responseHeader = Read-Exactly -Stream $pipe -Count 28
    $responseStream = [IO.MemoryStream]::new($responseHeader, $false)
    $reader = [IO.BinaryReader]::new($responseStream, [Text.Encoding]::UTF8, $true)
    try {
      $magic = $reader.ReadUInt32()
      $version = $reader.ReadUInt16()
      $kind = $reader.ReadUInt16()
      $responseGeneration = $reader.ReadUInt32()
      $status = $reader.ReadUInt32()
      $latency = $reader.ReadUInt32()
      $valueSize = $reader.ReadUInt32()
      $debugSize = $reader.ReadUInt32()
    }
    finally {
      $reader.Dispose()
      $responseStream.Dispose()
    }

    if ($magic -ne 0x315A4E5A -or $version -ne 1 -or $kind -ne 2) {
      throw "Invalid Zenz response header."
    }
    if ($responseGeneration -ne $Generation) {
      throw "Zenz generation mismatch."
    }
    if ($valueSize -gt 65536 -or $debugSize -gt 65536) {
      throw "Zenz response exceeds audit limit."
    }

    $valueBytes = if ($valueSize) {
      Read-Exactly -Stream $pipe -Count ([int]$valueSize)
    } else {
      [byte[]]::new(0)
    }
    $debugBytes = if ($debugSize) {
      Read-Exactly -Stream $pipe -Count ([int]$debugSize)
    } else {
      [byte[]]::new(0)
    }

    return [pscustomobject]@{
      Status = $status
      LatencyMsec = $latency
      Value = [Text.Encoding]::UTF8.GetString($valueBytes)
      Debug = [Text.Encoding]::UTF8.GetString($debugBytes)
    }
  }
  finally {
    $pipe.Dispose()
  }
}

function Invoke-ScorerContextGate {
  param([Parameter(Mandatory)][string]$InstallDir)

  $scorer = Join-Path $InstallDir "mozc_zenz_scorer.exe"
  $stdout = Join-Path $EvidenceDir "upgrade-scorer.stdout.log"
  $stderr = Join-Path $EvidenceDir "upgrade-scorer.stderr.log"

  $proc = Start-Process $scorer -PassThru -WindowStyle Hidden `
    -RedirectStandardOutput $stdout `
    -RedirectStandardError $stderr

  try {
    $context = [string][char]0xEE02
    $inputStart = [string][char]0xEE00
    $outputStart = [string][char]0xEE01

    $dentistContext = Get-Utf8Text "5q2v44GM55eb44GE44Gu44Gn"
    $haishaKana = Get-Utf8Text "44OP44Kk44K344Oj"
    $dentistExpected = Get-Utf8Text "5q2v5Yy76ICF"
    $scrapContext = Get-Utf8Text "6LuK44GM5aOK44KM44Gf44Gu44Gn"
    $scrapExpected = Get-Utf8Text "5buD6LuK"

    $vectors = @(
      [pscustomobject]@{
        Name = "dentist"
        Prompt = $context+$dentistContext+$inputStart+$haishaKana+$outputStart
        Expected = $dentistExpected
      }
      [pscustomobject]@{
        Name = "scrap_car"
        Prompt = $context+$scrapContext+$inputStart+$haishaKana+$outputStart
        Expected = $scrapExpected
      }
    )

    $generation = [uint32]500
    $rows = @()

    foreach ($v in $vectors) {
      $ok = $false
      $last = $null
      for ($attempt = 1; $attempt -le 12; $attempt++) {
        if ($proc.HasExited) {
          throw "Scorer exited unexpectedly: $($proc.ExitCode)"
        }
        try {
          $generation++
          $last = Invoke-ZenzPipeRequest -Prompt $v.Prompt -Generation $generation
          if ($last.Status -eq 0 -and $last.Value -ceq $v.Expected) {
            $ok = $true
            break
          }
        }
        catch {
          $last = [pscustomobject]@{
            Status = 999
            Value = ""
            Debug = $_.Exception.Message
          }
        }
        Start-Sleep -Seconds 2
      }

      $rows += [pscustomobject]@{
        Test = $v.Name
        Status = if ($last) { $last.Status } else { -1 }
        Expected = $v.Expected
        Actual = if ($last) { [string]$last.Value } else { "" }
        Debug = if ($last) { [string]$last.Debug } else { "" }
        Pass = $ok
      }

      if (-not $ok) {
        throw "Post-upgrade scorer E2E failed for $($v.Name)"
      }
    }

    Write-Host "Offline scorer context inference passed 2/2."
    $rows | Export-Csv (Join-Path $EvidenceDir "post-upgrade-scorer-e2e.csv") `
      -NoTypeInformation -Encoding utf8
  }
  finally {
    if (-not $proc.HasExited) {
      Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
    }
    # The scorer owns llama-server in a kill-on-close job. Stop only
    # our actual started process; no unrelated processes or security changes.
    if (!$proc.HasExited) { [void]$proc.WaitForExit(10000) }
  }
}

Invoke-ScorerContextGate -InstallDir $InstallDir
