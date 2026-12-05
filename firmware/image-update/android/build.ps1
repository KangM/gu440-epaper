param(
    [string]$AndroidSdk,
    [string]$JavaHome,
    [string]$OutputPath = (Join-Path $PSScriptRoot 'epaper-image-nfc.apk'),
    [string]$DebugKeystore = (Join-Path $env:USERPROFILE '.android\debug.keystore')
)

$ErrorActionPreference = 'Stop'
if (-not $AndroidSdk) {
    $AndroidSdk = $env:ANDROID_HOME
}
if (-not $AndroidSdk) {
    $AndroidSdk = Join-Path $env:LOCALAPPDATA 'Android\Sdk'
}
if (-not $JavaHome) {
    $JavaHome = $env:JAVA_HOME
}
if (-not $JavaHome) {
    $JavaHome = 'C:\Program Files\Android\Android Studio\jbr'
}

function Invoke-BuildTool([string]$Executable, [string[]]$Arguments) {
    & $Executable @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$(Split-Path -Leaf $Executable) failed (exit $LASTEXITCODE)"
    }
}

$tools = Join-Path $AndroidSdk 'build-tools\36.0.0'
$android = Join-Path $AndroidSdk 'platforms\android-36.1\android.jar'
$javac = Join-Path $JavaHome 'bin\javac.exe'
$jar = Join-Path $JavaHome 'bin\jar.exe'
foreach ($required in @($tools, $android, $javac, $jar, $DebugKeystore)) {
    if (-not (Test-Path -LiteralPath $required)) {
        throw "Missing build dependency $required"
    }
}

$tempRoot = (Resolve-Path -LiteralPath ([IO.Path]::GetTempPath())).Path
$scratch = Join-Path $tempRoot ('epaper-android-' + [Guid]::NewGuid().ToString('N'))
$classes = Join-Path $scratch 'classes'
$dex = Join-Path $scratch 'dex'
New-Item -ItemType Directory -Path $scratch, $classes, $dex | Out-Null
$previousJavaHome = $env:JAVA_HOME
$env:JAVA_HOME = $JavaHome

try {
    $manifest = Join-Path $PSScriptRoot 'AndroidManifest.xml'
    $sources = @(Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'src\epaper\image') -Filter '*.java' |
        ForEach-Object FullName)
    $classJar = Join-Path $scratch 'classes.jar'
    $unaligned = Join-Path $scratch 'unaligned.apk'
    $aligned = Join-Path $scratch 'aligned.apk'
    $signed = Join-Path $scratch 'signed.apk'
    Invoke-BuildTool $javac (@('-encoding', 'UTF-8', '--release', '8', '-classpath', $android,
        '-d', $classes) + $sources)
    Invoke-BuildTool $jar @('--create', '--file', $classJar, '-C', $classes, '.')
    Invoke-BuildTool (Join-Path $tools 'd8.bat') @('--min-api', '24', '--lib', $android,
        '--output', $dex, $classJar)
    Invoke-BuildTool (Join-Path $tools 'aapt2.exe') @('link', '-I', $android,
        '--manifest', $manifest, '-o', $unaligned)

    Add-Type -AssemblyName 'System.IO.Compression.FileSystem'
    $archive = [IO.Compression.ZipFile]::Open($unaligned, [IO.Compression.ZipArchiveMode]::Update)
    try {
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,
            (Join-Path $dex 'classes.dex'), 'classes.dex') | Out-Null
    } finally {
        $archive.Dispose()
    }
    Invoke-BuildTool (Join-Path $tools 'zipalign.exe') @('-f', '4', $unaligned, $aligned)
    Invoke-BuildTool (Join-Path $tools 'apksigner.bat') @('sign', '--ks', $DebugKeystore,
        '--ks-key-alias', 'androiddebugkey', '--ks-pass', 'pass:android',
        '--key-pass', 'pass:android', '--out', $signed, $aligned)
    Invoke-BuildTool (Join-Path $tools 'apksigner.bat') @('verify', '--verbose', $signed)
    Copy-Item -LiteralPath $signed -Destination $OutputPath -Force
    Get-FileHash -LiteralPath $OutputPath
} finally {
    $env:JAVA_HOME = $previousJavaHome
    $resolvedScratch = (Resolve-Path -LiteralPath $scratch).Path
    if ($resolvedScratch -eq $scratch -and (Split-Path -Parent $resolvedScratch) -eq $tempRoot) {
        Remove-Item -LiteralPath $resolvedScratch -Recurse -Force
    }
}
