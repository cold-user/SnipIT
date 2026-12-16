<#
.SYNOPSIS
Test the interactive one-click updater in a disposable Windows user account.
Run only in an empty test account; this deliberately installs both releases.
#>
param(
  [Parameter(Mandatory=$true)][string]$OldInstaller,
  [Parameter(Mandatory=$true)][string]$NewInstaller,
  [switch]$VerifyRollback
)
$ErrorActionPreference='Stop'
$root=Join-Path $env:LOCALAPPDATA 'Programs\SnipIT'
$app=Join-Path $root 'SnipIT.exe'
$key='HKCU:\Software\SnipIT'
$uninstall='HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\SnipIT'
$run='HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
if((Test-Path $root) -or (Test-Path $key) -or (Test-Path $uninstall) -or (Get-Process SnipIT -ErrorAction SilentlyContinue)) {
  throw 'Use an empty, disposable Windows profile.'
}
$old=(Resolve-Path $OldInstaller).Path
$new=(Resolve-Path $NewInstaller).Path
function StopOnFailure([bool]$ok,[string]$message) {
  if(!$ok){ throw $message }
}
function Start-Setup([string]$file,[bool]$quiet) {
  $setup=if($quiet){Start-Process $file -ArgumentList '/S' -PassThru}else{Start-Process $file -PassThru}
  if(!$setup.WaitForExit(35000)){throw 'Installer did not exit within 35 seconds.'}
  return $setup.ExitCode
}
function Find-SnipIT {
  return Get-Process SnipIT -ErrorAction SilentlyContinue |
    Where-Object { $_.Path -eq $app } | Select-Object -First 1
}
function Wait-SnipIT {
  for($i=0;$i -lt 50;$i++){
    $p=Find-SnipIT
    if($p){return $p}
    Start-Sleep -Milliseconds 100
  }
  throw 'SnipIT did not relaunch.'
}

StopOnFailure ((Start-Setup $old $true) -eq 0) 'Initial setup failed.'
$oldVersion=(Get-Item $app).VersionInfo.ProductVersion
$folder=Join-Path $env:LOCALAPPDATA ('SnipIT smoke capture '+[guid]::NewGuid().ToString())
New-Item $folder -ItemType Directory | Out-Null
$sentinel=Join-Path $folder 'existing-capture.png'
[IO.File]::WriteAllBytes($sentinel,[byte[]]@(137,80,78,71,13,10,26,10))
$expected=(Get-FileHash $sentinel).Hash
Set-ItemProperty $key -Name Folder -Value $folder
# A valid non-default shortcut: Ctrl+Shift+F8.
Set-ItemProperty $key -Name Hotkey -Value 0x7706 -Type DWord
Remove-ItemProperty $run -Name SnipIT -ErrorAction SilentlyContinue
if(!(Find-SnipIT)){Start-Process $app -ArgumentList '--startup'}
$before=Wait-SnipIT

if($VerifyRollback){
  # Deny deletion of just the live EXE. The updater should roll back
  # previously replaced files, restart the old app and return an error.
  $oldSource=(Get-FileHash (Join-Path $root 'SnipIT-source.zip')).Hash
  $lock=[IO.File]::Open($app,'Open','Read','Read')
  try {
    StopOnFailure ((Start-Setup $new $true) -ne 0) 'An upgrade succeeded despite the file lock.'
  } finally { $lock.Dispose() }
  StopOnFailure (((Get-Item $app).VersionInfo.ProductVersion) -eq $oldVersion) 'The old EXE was not retained.'
  StopOnFailure (((Get-FileHash (Join-Path $root 'SnipIT-source.zip')).Hash) -eq $oldSource) 'The old source ZIP was not restored.'
  $before=Wait-SnipIT
}

StopOnFailure ((Start-Setup $new $false) -eq 0) 'Interactive one-click upgrade failed.'
$after=Wait-SnipIT
StopOnFailure ($before.Id -ne $after.Id) 'The previous instance was not restarted.'
StopOnFailure (((Get-Item $app).VersionInfo.ProductVersion) -ne $oldVersion) 'The new executable was not installed.'
StopOnFailure (((Get-ItemProperty $key).Folder) -eq $folder) 'The screenshot folder setting was lost.'
StopOnFailure (((Get-ItemProperty $key).Hotkey) -eq 0x7706) 'The hotkey setting was lost.'
StopOnFailure ($null -eq (Get-ItemProperty $run).PSObject.Properties['SnipIT']) 'The sign-in setting was reset.'
StopOnFailure (((Get-FileHash $sentinel).Hash) -eq $expected) 'The existing capture marker was changed.'
StopOnFailure (((Get-ItemProperty $uninstall).InstallLocation) -eq $root) 'The registered installation changed.'
StopOnFailure (!(Get-ChildItem $root -Directory -Filter '*.tmp')) 'The staging directory was not removed.'
Write-Host 'Upgrade: restart, settings, and existing capture preservation passed.'
