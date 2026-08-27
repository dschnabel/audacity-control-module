<#
.SYNOPSIS
    Interactive client for the mod-remote-control Audacity module.

.DESCRIPTION
    Connects to the module's loopback socket and lets you drive recording from
    the keyboard while showing transport events as they arrive.

    The events are the point. Press R here and you will see the reply and then
    a transport event. Now click Record in Audacity's own toolbar instead: you
    get the event anyway, because the module reports what Audacity is actually
    doing rather than echoing what it was told to do. That is the thing
    mod-script-pipe cannot do -- asking it for status stops the recording.

.PARAMETER Port
    Defaults to 51000, matching the module's /RemoteControl/Port preference.

.PARAMETER SelfTest
    Run a scripted check instead of the interactive session. Records for a few
    seconds, polling status throughout, and verifies the recording survives it.

.EXAMPLE
    .\audacity-remote.ps1

.EXAMPLE
    .\audacity-remote.ps1 -SelfTest
#>

[CmdletBinding()]
param(
    [int]    $Port = 51000,
    [string] $ComputerName = '127.0.0.1',
    [switch] $SelfTest
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

# --- connection --------------------------------------------------------------

$script:client = $null
$script:stream = $null
$script:pending = ''
$script:nextId = 1
$script:status = $null

function Connect-Module {
    Write-Host "Connecting to $ComputerName`:$Port ..." -ForegroundColor DarkGray
    $script:client = New-Object System.Net.Sockets.TcpClient
    try {
        $script:client.Connect($ComputerName, $Port)
    }
    catch {
        Write-Host ''
        Write-Host "Could not connect to $ComputerName`:$Port" -ForegroundColor Red
        Write-Host ''
        Write-Host 'Check that:' -ForegroundColor Yellow
        Write-Host '  - Audacity is running'
        Write-Host '  - mod-remote-control-3.7.x is Enabled in Edit > Preferences > Modules'
        Write-Host '    (a module set to "New" is listed but never loaded)'
        Write-Host '  - Audacity was restarted after enabling it'
        Write-Host ''
        exit 2
    }
    $script:stream = $script:client.GetStream()
    Write-Host 'Connected.' -ForegroundColor Green
}

function Disconnect-Module {
    if ($script:stream) { $script:stream.Close() }
    if ($script:client) { $script:client.Close() }
}

# --- protocol ----------------------------------------------------------------

function Send-Command {
    param([string] $Command)

    $id = $script:nextId
    $script:nextId++

    $line = "{""id"":$id,""cmd"":""$Command""}"
    $bytes = [System.Text.Encoding]::UTF8.GetBytes($line + "`n")
    $script:stream.Write($bytes, 0, $bytes.Length)
    $script:stream.Flush()

    Write-Host "  -> $line" -ForegroundColor DarkCyan
    return $id
}

#! Pull whatever has arrived and return it as decoded objects. Never blocks.
function Receive-Messages {
    $messages = @()
    while ($script:stream.DataAvailable) {
        $buffer = New-Object byte[] 4096
        $read = $script:stream.Read($buffer, 0, $buffer.Length)
        if ($read -le 0) { break }
        $script:pending += [System.Text.Encoding]::UTF8.GetString($buffer, 0, $read)
    }

    while ($script:pending.Contains("`n")) {
        $at = $script:pending.IndexOf("`n")
        $line = $script:pending.Substring(0, $at).TrimEnd("`r")
        $script:pending = $script:pending.Substring($at + 1)
        if ($line.Length -eq 0) { continue }

        try   { $messages += (ConvertFrom-Json $line) }
        catch { Write-Host "  <- (unparseable) $line" -ForegroundColor Red }
    }
    return $messages
}

function Format-Status {
    param($Message)
    if ($Message.recording)  { return 'RECORDING' }
    elseif ($Message.playing) { return 'playing' }
    else                      { return 'stopped' }
}

function Show-Message {
    param($Message)

    $hasEvent = $Message.PSObject.Properties.Name -contains 'event'

    if ($hasEvent -and $Message.event -eq 'hello') {
        Write-Host ("  <- hello: Audacity {0}, module {1}, protocol {2}" -f `
            $Message.audacity, $Message.module, $Message.protocol) -ForegroundColor Green
        return
    }

    if ($hasEvent -and $Message.event -eq 'transport') {
        $script:status = $Message
        $text = Format-Status $Message
        if ($Message.paused) { $text += ' (paused)' }
        # Marked distinctly: nobody asked for this, Audacity volunteered it.
        Write-Host "  <* EVENT  $text" -ForegroundColor Magenta
        return
    }

    if ($Message.PSObject.Properties.Name -contains 'ok') {
        if (-not $Message.ok) {
            Write-Host "  <- error: $($Message.error)" -ForegroundColor Red
            return
        }
        if ($Message.PSObject.Properties.Name -contains 'recording') {
            $script:status = $Message
            Write-Host "  <- status: $(Format-Status $Message) (paused=$($Message.paused))" -ForegroundColor Cyan
        }
        else {
            Write-Host "  <- ok" -ForegroundColor DarkGreen
        }
        return
    }

    Write-Host "  <- $($Message | ConvertTo-Json -Compress)" -ForegroundColor DarkGray
}

#! Drain for a while, showing whatever turns up.
function Wait-Messages {
    param([int] $Milliseconds = 400)

    $deadline = (Get-Date).AddMilliseconds($Milliseconds)
    while ((Get-Date) -lt $deadline) {
        foreach ($message in Receive-Messages) { Show-Message $message }
        Start-Sleep -Milliseconds 25
    }
}

# --- interactive -------------------------------------------------------------

function Show-Help {
    Write-Host ''
    Write-Host '  R      start recording' -ForegroundColor White
    Write-Host '  S      stop' -ForegroundColor White
    Write-Host '  Space  toggle (stop if recording, else start)' -ForegroundColor White
    Write-Host '  G      get status' -ForegroundColor White
    Write-Host '  ?      this help' -ForegroundColor White
    Write-Host '  Q      quit' -ForegroundColor White
    Write-Host ''
    Write-Host '  Try clicking Record in Audacity itself -- the event still shows up here.' -ForegroundColor DarkGray
    Write-Host ''
}

#! [Console]::KeyAvailable throws when input is redirected or there is no
#! console at all, so probe once rather than trapping on every loop iteration.
function Test-Console {
    try   { $null = [Console]::KeyAvailable; return $true }
    catch { return $false }
}

function Start-Monitor {
    Write-Host ''
    Write-Host 'No interactive console, so keys are unavailable. Watching for events;' -ForegroundColor Yellow
    Write-Host 'press Ctrl+C to stop. Run this from a terminal window to drive it.' -ForegroundColor Yellow
    Write-Host ''
    while ($true) {
        foreach ($message in Receive-Messages) { Show-Message $message }
        if ($script:client.Client.Poll(0, [System.Net.Sockets.SelectMode]::SelectRead) `
            -and -not $script:stream.DataAvailable) {
            Write-Host 'Connection closed by Audacity.' -ForegroundColor Yellow
            return
        }
        Start-Sleep -Milliseconds 50
    }
}

function Start-Interactive {
    if (-not (Test-Console)) { Start-Monitor; return }
    Show-Help
    Wait-Messages 500          # the greeting
    [void](Send-Command 'get_status')
    Wait-Messages 400

    while ($true) {
        if ([Console]::KeyAvailable) {
            $key = [Console]::ReadKey($true)

            switch ($key.Key) {
                'R'      { [void](Send-Command 'start_recording') }
                'S'      { [void](Send-Command 'stop') }
                'G'      { [void](Send-Command 'get_status') }
                'Spacebar' {
                    if ($script:status -and $script:status.recording) {
                        [void](Send-Command 'stop')
                    } else {
                        [void](Send-Command 'start_recording')
                    }
                }
                'Q'      { return }
                'Escape' { return }
                default  {
                    if ($key.KeyChar -eq '?') { Show-Help }
                }
            }
        }

        foreach ($message in Receive-Messages) { Show-Message $message }

        if ($script:client.Client.Poll(0, [System.Net.Sockets.SelectMode]::SelectRead) `
            -and -not $script:stream.DataAvailable) {
            Write-Host 'Connection closed by Audacity.' -ForegroundColor Yellow
            return
        }

        Start-Sleep -Milliseconds 25
    }
}

# --- self test ---------------------------------------------------------------

$script:failures = 0

function Assert-That {
    param([bool] $Condition, [string] $What)
    if ($Condition) { Write-Host "  PASS  $What" -ForegroundColor Green }
    else            { Write-Host "  FAIL  $What" -ForegroundColor Red; $script:failures++ }
}

#! Send a command and return the reply matching its id.
function Invoke-ModuleCommand {
    param([string] $Command, [int] $TimeoutMilliseconds = 3000)

    $id = Send-Command $Command
    $deadline = (Get-Date).AddMilliseconds($TimeoutMilliseconds)
    while ((Get-Date) -lt $deadline) {
        foreach ($message in Receive-Messages) {
            Show-Message $message
            if ($message.PSObject.Properties.Name -contains 'id' -and $message.id -eq $id) {
                return $message
            }
        }
        Start-Sleep -Milliseconds 25
    }
    return $null
}

function Start-SelfTest {
    Write-Host ''
    Write-Host 'Self test' -ForegroundColor White
    Write-Host '---------' -ForegroundColor White
    Write-Host 'Audacity will record for a few seconds. Make sure a recording device' -ForegroundColor DarkGray
    Write-Host 'is selected and that losing an unsaved project is acceptable.' -ForegroundColor DarkGray
    Write-Host ''

    Wait-Messages 500

    $status = Invoke-ModuleCommand 'get_status'
    Assert-That ($null -ne $status -and $status.ok) 'get_status replies'
    Assert-That ($null -ne $status -and -not $status.recording) 'not recording to begin with'

    $bad = Invoke-ModuleCommand 'no_such_command'
    Assert-That ($null -ne $bad -and -not $bad.ok) 'unknown command is refused'

    Write-Host ''
    Write-Host 'Starting recording...' -ForegroundColor White
    $started = Invoke-ModuleCommand 'start_recording'
    Assert-That ($null -ne $started -and $started.ok) 'start_recording accepted'

    Start-Sleep -Milliseconds 800
    $status = Invoke-ModuleCommand 'get_status'
    Assert-That ($null -ne $status -and $status.recording) 'status reports recording'

    # The whole reason this module exists. Over mod-script-pipe the equivalent
    # poll would stop the recording, because GetInfo is dispatched with
    # kConfigured and DoAudacityCommand calls Stop() before running it.
    Write-Host ''
    Write-Host 'Polling status 15x while recording (this must NOT stop it)...' -ForegroundColor White
    $survived = $true
    for ($i = 0; $i -lt 15; $i++) {
        $status = Invoke-ModuleCommand 'get_status'
        if ($null -eq $status -or -not $status.recording) { $survived = $false; break }
        Start-Sleep -Milliseconds 100
    }
    Assert-That $survived 'recording survives repeated status polls'

    $second = Invoke-ModuleCommand 'start_recording'
    Assert-That ($null -ne $second -and -not $second.ok) 'start_recording while recording is refused'

    Write-Host ''
    Write-Host 'Stopping...' -ForegroundColor White
    $stopped = Invoke-ModuleCommand 'stop'
    Assert-That ($null -ne $stopped -and $stopped.ok) 'stop accepted'

    Start-Sleep -Milliseconds 800
    Wait-Messages 400
    $status = Invoke-ModuleCommand 'get_status'
    Assert-That ($null -ne $status -and -not $status.recording) 'status reports stopped'

    $again = Invoke-ModuleCommand 'stop'
    Assert-That ($null -ne $again -and $again.ok) 'stop is idempotent'

    Write-Host ''
    if ($script:failures -eq 0) { Write-Host 'ALL PASSED' -ForegroundColor Green }
    else                        { Write-Host "$script:failures FAILED" -ForegroundColor Red }
    Write-Host ''
}

# --- main --------------------------------------------------------------------

try {
    Connect-Module
    if ($SelfTest) { Start-SelfTest } else { Start-Interactive }
}
finally {
    Disconnect-Module
}

if ($SelfTest -and $script:failures -gt 0) { exit 1 }
