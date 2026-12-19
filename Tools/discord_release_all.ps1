param([switch]$Send)
$ErrorActionPreference = "Stop"
. (Join-Path $PSScriptRoot "discord_common.ps1")
$hook = Get-DiscordHook "release"
$rels = Invoke-RestMethod -Uri "https://api.github.com/repos/MXNGM/new785/releases?per_page=30" -Headers @{ "User-Agent" = "785-devtools" }
$rels = @($rels | Sort-Object { [datetime]$_.created_at })
foreach ($r in $rels) {
    $body = ([string]$r.body).Trim()
    if ($body.Length -gt 1500) { $body = $body.Substring(0, 1500) + "..." }
    if (-not $body) { $body = "Wydanie $($r.tag_name)." }
    $date = ([datetime]$r.created_at).ToString("dd.MM.yyyy")
    $payload = @{
        username = "785"
        content = ((Get-RolePrefix $hook) + "Release **$($r.tag_name)** ($date): $($r.html_url)")
        allowed_mentions = (Get-AllowedMentions $hook)
        embeds = @(@{ title = "785 $($r.tag_name)"; url = $r.html_url; description = ($body + "`n`n**Pobierz:** $($r.html_url)"); color = 2241116 })
    } | ConvertTo-Json -Depth 6
    Write-Host "$($r.tag_name) $date prerelease=$($r.prerelease) assets=$($r.assets.Count)"
    if ($Send) {
        Invoke-RestMethod -Uri $hook.url -Method Post -ContentType "application/json; charset=utf-8" -Body ([System.Text.Encoding]::UTF8.GetBytes($payload)) | Out-Null
        Start-Sleep -Seconds 2
    }
}
if (-not $Send) { Write-Host "Podglad. Wyslij z -Send." }
