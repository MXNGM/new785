param([switch]$Send)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "discord_common.ps1")
$cfg = Get-DiscordConfig
$home_ = $cfg.home
if (-not $home_ -or -not $home_.url) { throw "no 'home' webhook in discord.local.json" }
$text = (Get-Content (Join-Path $PSScriptRoot "discord_home.md") -Raw -Encoding UTF8).Trim()
if ($text.Length -gt 2000) { throw "message too long ($($text.Length) > 2000)" }
$imgFile = Join-Path $PSScriptRoot "discord_home_images.txt"
$embeds = @()
if (Test-Path $imgFile) {
    foreach ($img in (Get-Content $imgFile -Encoding UTF8 | Where-Object { $_.Trim() })) {
        $embeds += @{ url = "https://www.hoppe.org.pl/785"; image = @{ url = "https://www.hoppe.org.pl/assets/785/zdjecia/" + $img.Trim() } }
    }
}
$payload = @{ username = "785"; content = $text; allowed_mentions = @{ parse = @() }; embeds = $embeds } | ConvertTo-Json -Depth 6
$bytes = [System.Text.Encoding]::UTF8.GetBytes($payload)
Write-Host "Dlugosc: $($text.Length) znakow; messageId: '$($home_.messageId)'"
if (-not $Send) { Write-Host "Podglad. Wyslij/edytuj z -Send."; return }
if ($home_.messageId) {
    Invoke-RestMethod -Uri "$($home_.url)/messages/$($home_.messageId)" -Method Patch -ContentType "application/json; charset=utf-8" -Body $bytes | Out-Null
    Write-Host "Zedytowano wiadomosc."
} else {
    $r = Invoke-RestMethod -Uri "$($home_.url)?wait=true" -Method Post -ContentType "application/json; charset=utf-8" -Body $bytes
    $cfg.home | Add-Member -NotePropertyName messageId -NotePropertyValue ([string]$r.id) -Force
    Save-DiscordConfig $cfg
    Write-Host "Wyslano, zapisano messageId."
}
