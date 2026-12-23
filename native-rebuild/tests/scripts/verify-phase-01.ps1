$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..')).Path
$buildRoot = Join-Path $repoRoot 'build-artifacts\native-rebuild\debug'
$verificationRoot = Join-Path $repoRoot 'build-artifacts\native-rebuild\verification'
New-Item -ItemType Directory -Force -Path $verificationRoot | Out-Null
$reportPath = Join-Path $verificationRoot 'phase-01.txt'

# LumeLauncher 使用 --dry-run 验证转发链路；LumeShell.exe 是常驻 GUI 进程，
# 不能以 -Wait 启动（会永久阻塞），此处校验产物存在与 PE 头完整性即可；
# LumeMusicHost.exe 无 --pipe 参数时会立即返回 0。
$executables = @(
    [pscustomobject]@{ Name = 'LumeLauncher.exe'; Arguments = @('--dry-run'); Execute = $true },
    [pscustomobject]@{ Name = 'LumeShell.exe'; Arguments = @(); Execute = $false },
    [pscustomobject]@{ Name = 'LumeMusicHost.exe'; Arguments = @(); Execute = $true }
)

$lines = [System.Collections.Generic.List[string]]::new()
$lines.Add("Phase=01")
$lines.Add("GeneratedAt=$([DateTime]::UtcNow.ToString('o'))")

foreach ($entry in $executables) {
    $path = Join-Path $buildRoot $entry.Name
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) {
        throw "Missing executable: $path"
    }
    $file = Get-Item -LiteralPath $path
    if (-not $entry.Execute) {
        $header = [System.IO.File]::ReadAllBytes($path)
        if ($header.Length -lt 2 -or $header[0] -ne 0x4D -or $header[1] -ne 0x5A) {
            throw "Invalid PE executable: $($entry.Name)"
        }
        $lines.Add("$($entry.Name)=$($file.Length) bytes pe=ok")
        continue
    }
    $startArgs = @{
        FilePath    = $path
        PassThru    = $true
        WindowStyle = 'Hidden'
    }
    if ($entry.Arguments.Count -gt 0) {
        $startArgs['ArgumentList'] = $entry.Arguments
    }
    $process = Start-Process @startArgs
    if (-not $process.WaitForExit(15000)) {
        try { $process.Kill() } catch {}
        throw "Executable timed out: $($entry.Name)"
    }
    if ($process.ExitCode -ne 0) {
        throw "Executable failed: $($entry.Name) exit=$($process.ExitCode)"
    }
    $lines.Add("$($entry.Name)=$($file.Length) bytes exit=0")
}

$sourceFiles = Get-ChildItem -LiteralPath (Join-Path $repoRoot 'native-rebuild') -Recurse -File |
    Where-Object { $_.Extension -in @('.cpp', '.h', '.cmake', '.json', '.txt') }
$forbidden = $sourceFiles | Select-String -Pattern '#include\s*[<"]node\.h[>"]|electron|vscode[-_ ]?shim' -CaseSensitive:$false
if ($forbidden) {
    $details = $forbidden | ForEach-Object { "$($_.Path):$($_.LineNumber):$($_.Line.Trim())" }
    throw ("Forbidden runtime dependency found: " + ($details -join [Environment]::NewLine))
}

$ctestRoot = Join-Path $repoRoot 'build-artifacts\native-rebuild\debug'
Push-Location $ctestRoot
try {
    ctest --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "CTest failed with exit code $LASTEXITCODE" }
} finally {
    Pop-Location
}

$lines.Add('CTest=PASS')
$lines.Add('ForbiddenDependencies=NONE')
$lines.Add('Result=PHASE_01_PASS')
$lines | Set-Content -LiteralPath $reportPath -Encoding UTF8
Write-Output 'PHASE_01_PASS'
