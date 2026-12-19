function Get-DiscordConfig {
    $file = Join-Path $PSScriptRoot "discord.local.json"
    if (-not (Test-Path $file)) { throw "missing Tools\discord.local.json (webhooks, not in git)" }
    return Get-Content $file -Raw -Encoding UTF8 | ConvertFrom-Json
}

function Save-DiscordConfig($cfg) {
    $file = Join-Path $PSScriptRoot "discord.local.json"
    [System.IO.File]::WriteAllText($file, ($cfg | ConvertTo-Json -Depth 5), (New-Object System.Text.UTF8Encoding($false)))
}

function Get-DiscordHook([string]$Name) {
    $cfg = Get-DiscordConfig
    $h = $cfg.$Name
    if (-not $h -or -not $h.url) { throw "no webhook '$Name' in discord.local.json" }
    if ($Name -eq "announce") { throw "announce webhook is the owner's: never post there" }
    return $h
}

function Get-RolePrefix($Hook) {
    if ($Hook.role) { return "<@&$($Hook.role)> " }
    return ""
}

function Get-AllowedMentions($Hook) {
    if ($Hook.role) { return @{ parse = @(); roles = @([string]$Hook.role) } }
    return @{ parse = @() }
}
