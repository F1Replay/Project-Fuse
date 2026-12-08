$ErrorActionPreference = 'Stop'

$repo = 'F1Replay/Project-Fuse'
$dist = 'C:\Users\risa lol\Desktop\ProjectFuse-Public\dist'
$tag = 'v1.0.0'

# token from the git credential store (never printed)
$out = "protocol=https`nhost=github.com`n`n" | git credential fill 2>$null
$token = ($out | Select-String '^password=' | ForEach-Object { $_.Line }) -replace '^password=', ''

if (-not $token) {
    Write-Output 'no-token'
    exit 1
}

Write-Output ("token length: " + $token.Length)

$headers = @{
    Authorization = "token $token"
    Accept        = 'application/vnd.github+json'
    'User-Agent'  = 'project-fuse-release'
}

$notes = Get-Content 'C:\Users\risa lol\Desktop\ProjectFuse-Public\CHANGELOG.md' -Raw

$body = @{
    tag_name         = $tag
    name             = 'Project Fuse 1.0.0'
    body             = $notes
    draft            = $false
    prerelease       = $false
    target_commitish = 'main'
} | ConvertTo-Json

try {
    $release = Invoke-RestMethod -Uri "https://api.github.com/repos/$repo/releases" -Method Post -Headers $headers -Body $body -ContentType 'application/json'
    Write-Output ("release created: " + $release.html_url + " (id " + $release.id + ")")
} catch {
    $resp = $_.Exception.Response
    $code = if ($resp) { [int]$resp.StatusCode } else { 0 }
    Write-Output ("release failed: " + $code + " " + $_.Exception.Message)

    if ($code -eq 422 -or $code -eq 403 -or $code -eq 0) {
        exit 2
    }
    exit 1
}

$files = @('ProjectFuse-Setup-1.0.0.msi', 'ProjectFuse-Portable-1.0.0.zip', 'SHA256SUMS.txt')

foreach ($file in $files) {
    $path = Join-Path $dist $file

    if (-not (Test-Path $path)) {
        Write-Output "missing: $file"
        continue
    }

    $size = [math]::Round((Get-Item $path).Length / 1MB, 1)
    Write-Output "uploading $file ($size MB)..."

    try {
        $result = Invoke-RestMethod -Uri "https://uploads.github.com/repos/$repo/releases/$($release.id)/assets?name=$file" `
            -Method Post -Headers $headers -InFile $path -ContentType 'application/octet-stream' -TimeoutSec 3600
        Write-Output ("  ok: " + $result.size + " bytes")
    } catch {
        Write-Output ("  failed: " + $_.Exception.Message)
    }
}

$check = Invoke-RestMethod -Uri "https://api.github.com/repos/$repo/releases/latest" -Headers $headers
Write-Output ("assets: " + (($check.assets | ForEach-Object { $_.name + '=' + $_.state }) -join ', '))
