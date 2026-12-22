# Run once after the Windows build and UI tests. Generates a sibling, versioned ZIP.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression.FileSystem

$root = Get-Item -LiteralPath (Split-Path -Parent $PSScriptRoot)
$name = $root.Name
if ($name -notmatch '^LiteReplay-Win98-Edition-(\d+\.\d+\.\d+)$') { throw "Unexpected version directory: $name" }
$version = $Matches[1]
$runtime = Join-Path $root.FullName 'bin/windows-x64'
foreach ($exe in 'LiteReplay-Win98.exe','LiteReplay.exe') {
    $file = Get-Item -LiteralPath (Join-Path $runtime $exe)
    if ($file.VersionInfo.FileVersion -ne $version) { throw "Build $exe for $version first." }
}
foreach ($needed in 'editor-tools/ffprobe.exe','editor-tools/ffmpeg.exe','languages/zh-CN.lang',
                     'languages/en-US.lang','BUILD_INFO.txt','START_HERE.md','CHANGELOG.md') {
    if (!(Test-Path -LiteralPath (Join-Path $runtime $needed) -PathType Leaf)) { throw "Missing runtime file: $needed" }
}
$target = Join-Path $root.Parent.FullName "$name.zip"
if (Test-Path -LiteralPath $target) { throw "Release archive already exists: $target" }
$stage = "$target.$([guid]::NewGuid().ToString('N')).tmp"
$files = [ordered]@{}
foreach ($part in 'bin/windows-x64','docs','languages','scripts','src','tests','CMakeLists.txt',
                   'LICENSE','README.md','THIRD_PARTY.md','vcpkg.json') {
    $item = Get-Item -LiteralPath (Join-Path $root.FullName $part)
    $items = if ($item.PSIsContainer) { Get-ChildItem -LiteralPath $item.FullName -Recurse -File } else { $item }
    foreach ($file in $items) {
        $relative = $file.FullName.Substring($root.FullName.Length+1).Replace('\','/')
        if ($relative -match '(^|/)(__pycache__|\.git|build-mingw|recordings|screenshots|logs|autosaves|profiles|cache)/') { continue }
        if ($relative -match '\.(pyc|obj|o|pdb|tmp|bak|log|library|ini|db|mp4|mov|mkv|avi|webm|lrproj)$') { continue }
        if ($relative -match '(^|/)LiteReplay-[^/]*(Smoke|LibraryTest|Test-)[^/]*\.exe$') { continue }
        if ($file.Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Unexpected link: $relative" }
        $files["$name/$relative"] = $file.FullName
    }
}

try {
    $zip = [IO.Compression.ZipFile]::Open($stage,[IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($key in $files.Keys) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
                $zip, $files[$key], $key, [IO.Compression.CompressionLevel]::Optimal)
        }
    } finally { $zip.Dispose() }

    # Compare every uncompressed entry with the original before publishing the archive.
    $zip = [IO.Compression.ZipFile]::OpenRead($stage)
    try {
        if ($zip.Entries.Count -ne $files.Count) { throw 'Archive file count mismatch' }
        foreach ($key in $files.Keys) {
            $entry = $zip.GetEntry($key)
            if (!$entry) { throw "Missing entry: $key" }
            $stream = $entry.Open()
            try { $hash = (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash }
            finally { $stream.Dispose() }
            if ($hash -ne (Get-FileHash -LiteralPath $files[$key] -Algorithm SHA256).Hash) {
                throw "Archive verification failed: $key"
            }
        }
    } finally { $zip.Dispose() }
    [IO.File]::Move($stage, $target)
    Write-Output "Verified $($files.Count) files: $target"
    Get-FileHash -LiteralPath $target -Algorithm SHA256
} finally {
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Force }
}
