param(
    [string]$Message = "",
    [string[]]$Files = @()
)
$ErrorActionPreference = "Stop"
$hookFile = Join-Path $PSScriptRoot "discord.local.txt"
if (-not (Test-Path $hookFile)) { throw "missing Tools\discord.local.txt (webhook URL, one line)" }
$hook = (Get-Content $hookFile -Raw -Encoding UTF8).Trim()
$Files = @($Files | ForEach-Object { $_ -split "," } | Where-Object { $_ })
if (-not $Message -and $Files.Count -eq 0) { throw "give -Message and/or -Files" }
$payloadFile = Join-Path $env:TEMP "discord_payload.json"
[System.IO.File]::WriteAllText($payloadFile, (@{ username = "785"; content = $Message } | ConvertTo-Json -Compress), (New-Object System.Text.UTF8Encoding($false)))
$curlArgs = @("-sS", "-o", "NUL", "-w", "%{http_code}", "-F", "payload_json=<$payloadFile;type=application/json")
for ($i = 0; $i -lt [Math]::Min($Files.Count, 10); $i++) {
    $full = (Resolve-Path $Files[$i]).Path
    $curlArgs += @("-F", "files[$i]=@$full")
}
$curlArgs += $hook
$code = & curl.exe @curlArgs
if ($code -ne "200" -and $code -ne "204") { throw "Discord answered HTTP $code" }
Write-Host "Wyslano ($code)."
