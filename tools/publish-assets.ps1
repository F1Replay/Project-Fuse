$ErrorActionPreference = 'Stop'

$repo = 'F1Replay/Project-Fuse'
$dist = 'C:\Users\risa lol\Desktop\ProjectFuse-Public\dist'
$tag = 'v1.0.0'

$out = "protocol=https`nhost=github.com`n`n" | git credential fill 2>$null
$token = ($out | Select-String '^password=' | ForEach-Object { $_.Line }) -replace '^password=', ''

$headers = @{
    Authorization = "token $token"
    Accept        = 'application/vnd.github+json'
    'User-Agent'  = 'project-fuse-release'
}

$release = Invoke-RestMethod -Uri "https://api.github.com/repos/$repo/releases/tags/$tag" -Headers $headers
Write-Output ("release: " + $release.html_url)

# real notes
$notes = (Get-Content "$dist\..\CHANGELOG.md" -Raw) -replace "`r`n", "`n"

$patch = @{
    name = 'Project Fuse 1.0.0'
    body = $notes
    draft = $false
    prerelease = $false
} | ConvertTo-Json -Depth 4

$updated = Invoke-RestMethod -Uri "https://api.github.com/repos/$repo/releases/$($release.id)" -Method Patch -Headers $headers -Body $patch -ContentType 'application/json'
Write-Output ("notes: " + $updated.body.Length + " chars")

$existing = @{}
foreach ($asset in $release.assets) { $existing[$asset.name] = $asset }

$files = @('ProjectFuse-Setup-1.0.0.msi', 'ProjectFuse-Portable-1.0.0.zip', 'SHA256SUMS.txt')

foreach ($file in $files) {
    $path = Join-Path $dist $file

    if ($existing.ContainsKey($file)) {
        Write-Output "already uploaded: $file"
        continue
    }

    $size = [math]::Round((Get-Item $path).Length / 1MB, 1)
    Write-Output "uploading $file ($size MB)..."

    try {
        $result = Invoke-RestMethod -Uri "https://uploads.github.com/repos/$repo/releases/$($release.id)/assets?name=$file" `
            -Method Post -Headers $headers -InFile $path -ContentType 'application/octet-stream' -TimeoutSec 3600
        Write-Output ("  ok: " + $result.size + " bytes, state " + $result.state)
    } catch {
        Write-Output ("  failed: " + $_.Exception.Message)
    }
}

$final = Invoke-RestMethod -Uri "https://api.github.com/repos/$repo/releases/tags/$tag" -Headers $headers
Write-Output "---"
foreach ($asset in $final.assets) {
    Write-Output ("asset: " + $asset.name + "  " + [math]::Round($asset.size / 1MB, 1) + " MB  " + $asset.state)
}
