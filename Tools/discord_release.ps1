param(
    [Parameter(Mandatory = $true)][string]$Version,
    [string[]]$Images = @("interfejs/nowa-jazda-dokad.webp", "interfejs/nowa-jazda-czym.webp", "swiat-wezel.webp", "swiat-hale.webp"),
    [switch]$Send
)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "discord_common.ps1")
$root = Split-Path -Parent $PSScriptRoot
$hook = Get-DiscordHook "release"
$Images = @($Images | ForEach-Object { $_ -split "," } | Where-Object { $_ })
$cl = Join-Path $root "mds\Docs\Progress\Changelog\$Version\changelog_B.md"
if (-not (Test-Path $cl)) { throw "missing $cl" }
$text = Get-Content $cl -Raw -Encoding UTF8
$m = [regex]::Match($text, "(?s)## v$([regex]::Escape($Version))[^\r\n]*[\r\n]+(.*)$")
if (-not $m.Success) { throw "no '## v$Version' section in changelog" }
$body = ($m.Groups[1].Value -replace "!\[[^\]]*\]\([^)]*\)", "").Trim()
if ($body.Length -gt 3500) { $body = $body.Substring(0, 3500) + "..." }
$url = "https://github.com/MXNGM/new785/releases/tag/v$Version"
$site = "https://www.hoppe.org.pl/assets/785/zdjecia/"
$embeds = @()
$first = $true
foreach ($img in $Images) {
    $e = @{ url = $url; image = @{ url = $site + $img } }
    if ($first) {
        $e.title = "785 v$Version"
        $e.description = $body + "`n`n**Pobierz:** $url`n[Changelog](https://www.hoppe.org.pl/785/changelog)"
        $e.color = 2241116
        $first = $false
    }
    $embeds += $e
}
if ($embeds.Count -eq 0) { $embeds = @(@{ title = "785 v$Version"; url = $url; description = $body + "`n`n**Pobierz:** $url"; color = 2241116 }) }
$payload = @{ username = "785"; content = ((Get-RolePrefix $hook) + "Nowy release **v$Version**: $url"); allowed_mentions = (Get-AllowedMentions $hook); embeds = $embeds } | ConvertTo-Json -Depth 6
Write-Host "---- PODGLAD (kanal release) ----"
Write-Host ((Get-RolePrefix $hook) + "Nowy release v${Version}: $url")
Write-Host $body
Write-Host "Obrazki:"; $Images | ForEach-Object { Write-Host "  $site$_" }
Write-Host "---------------------------------"
if (-not $Send) { Write-Host "Podglad. Wyslij z -Send."; return }
$bytes = [System.Text.Encoding]::UTF8.GetBytes($payload)
Invoke-RestMethod -Uri $hook.url -Method Post -ContentType "application/json; charset=utf-8" -Body $bytes | Out-Null
Write-Host "Wyslano na kanal release."
