# Memory and idle processor time of a running process.
param([string]$ProcessName = 'Monilux', [int]$Seconds = 60)

$ErrorActionPreference = 'Stop'
$process = @(Get-Process -Name $ProcessName)[0]
$cpuBefore = $process.TotalProcessorTime
Start-Sleep -Seconds $Seconds
$process.Refresh()

$perf = Get-CimInstance Win32_PerfRawData_PerfProc_Process -Filter "IDProcess = $($process.Id)"
[pscustomobject]@{
    PrivateBytesMB      = [math]::Round($process.PrivateMemorySize64 / 1MB, 2)
    PrivateWorkingSetMB = [math]::Round($perf.WorkingSetPrivate / 1MB, 2)
    Handles             = $process.HandleCount
    Threads             = $process.Threads.Count
    CpuMs               = ($process.TotalProcessorTime - $cpuBefore).TotalMilliseconds
    WindowSeconds       = $Seconds
}
