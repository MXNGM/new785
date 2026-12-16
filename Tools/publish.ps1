# Publishes dev to the public branches without touching the working tree (temporary index).
#   main     = snapshot of dev WITHOUT .claude and mds   (public code; build/ is never tracked)
#   remote-m = snapshot of dev WITH .claude and mds      (full copy in the cloud)
# Histories of main and remote-m do not merge with dev (one snapshot commit per publish).
# Only on the owner's explicit consent. Add -Push to push both branches.
param([switch]$Push)
$ErrorActionPreference = "Stop"
Set-Location (Split-Path -Parent $PSScriptRoot)
if ((git branch --show-current) -ne "dev") { throw "switch to dev first" }
if (git status --porcelain --untracked-files=no) { throw "dev has uncommitted changes" }
$sha = git rev-parse --short HEAD
function Publish-Snapshot($branch, $exclude) {
    $idx = Join-Path $env:TEMP "785_publish_index"
    if (Test-Path $idx) { Remove-Item $idx -Force }
    $env:GIT_INDEX_FILE = $idx
    try {
        git read-tree dev
        foreach ($p in $exclude) { git rm -r -q --cached --ignore-unmatch $p | Out-Null }
        $tree = git write-tree
    } finally { Remove-Item Env:GIT_INDEX_FILE; if (Test-Path $idx) { Remove-Item $idx -Force } }
    $parent = git rev-parse --verify --quiet "refs/heads/$branch"
    $args2 = @($tree, "-m", "Snapshot of dev $sha")
    if ($parent) { $args2 += @("-p", $parent) }
    $commit = git commit-tree @args2
    git update-ref "refs/heads/$branch" $commit
}
Publish-Snapshot "main" @(".claude", "mds")
Publish-Snapshot "remote-m" @()
if ($Push) { git push origin main remote-m }
Write-Host "main and remote-m updated from dev $sha"
