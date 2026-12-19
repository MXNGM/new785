param(
    [string]$Message = "",
    [string[]]$Files = @()
)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "discord_common.ps1")
$hook = Get-DiscordHook "devlog"
$Files = @($Files | ForEach-Object { $_ -split "," } | Where-Object { $_ })
if (-not $Message -and $Files.Count -eq 0) { throw "give -Message and/or -Files" }
$content = (Get-RolePrefix $hook) + $Message
$payloadFile = Join-Path $env:TEMP "discord_payload.json"
[System.IO.File]::WriteAllText($payloadFile, (@{ username = "785"; content = $content; allowed_mentions = (Get-AllowedMentions $hook) } | ConvertTo-Json -Compress -Depth 5), (New-Object System.Text.UTF8Encoding($false)))
$curlArgs = @("-sS", "-o", "NUL", "-w", "%{http_code}", "-F", "payload_json=<$payloadFile;type=application/json")
for ($i = 0; $i -lt [Math]::Min($Files.Count, 10); $i++) {
    $full = (Resolve-Path $Files[$i]).Path
    $curlArgs += @("-F", "files[$i]=@$full")
}
$curlArgs += $hook.url
$code = & curl.exe @curlArgs
if ($code -ne "200" -and $code -ne "204") { throw "Discord answered HTTP $code" }
Write-Host "Wyslano na devlog ($code)."
