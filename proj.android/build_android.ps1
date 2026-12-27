[CmdletBinding()]
param(
    [string]$EnginePath = $env:COCOS2DX_ROOT,
    [ValidateSet('arm64-v8a', 'x86')][string]$Abi = 'arm64-v8a',
    [ValidateRange(1,16)][int]$Jobs = 3,
    [switch]$Offline,
    [switch]$NativeOnly
)
$ErrorActionPreference = 'Stop'
$android = $env:ANDROID_HOME
if (!$android -or !$env:JAVA_HOME) { throw 'Set ANDROID_HOME and JAVA_HOME (JDK 21).' }
if (!$EnginePath) { $EnginePath = Join-Path $PSScriptRoot '../cocos2d' }
$engine = (Resolve-Path -LiteralPath $EnginePath).Path.Replace('\','/')
$ndk = "$android/ndk/27.3.13750724"
$cmake = "$android/cmake/3.22.1/bin/cmake.exe"
$ninja = "$android/cmake/3.22.1/bin/ninja.exe"
$toolchain = "$ndk/build/cmake/android.toolchain.cmake"
foreach ($required in @($toolchain, $cmake, $ninja, "$android/platforms/android-36/android.jar",
    "$env:JAVA_HOME/bin/javac.exe", "$engine/external/png/prebuilt/android/$Abi/libpng.a")) {
    if (!(Test-Path -LiteralPath $required -PathType Leaf)) { throw "Missing $required. See docs/android.md." }
}
$out = Join-Path $PSScriptRoot "out/$Abi"
& $cmake -S $PSScriptRoot -B $out -G Ninja "-DCMAKE_MAKE_PROGRAM=$ninja" `
    "-DCMAKE_TOOLCHAIN_FILE=$toolchain" "-DANDROID_ABI=$Abi" -DANDROID_PLATFORM=android-26 `
    -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=Debug "-DCOCOS2DX_ROOT_PATH=$engine"
if ($LASTEXITCODE) { throw 'Native configuration failed.' }
& $cmake --build $out --target projectsts -j $Jobs
if ($LASTEXITCODE) { throw 'Native build failed.' }
# Retain symbols in jni/ for diagnostics and package only the stripped copy.
$libDir = Join-Path $out "packaged/$Abi"
New-Item -ItemType Directory -Path $libDir -Force | Out-Null
& "$ndk/toolchains/llvm/prebuilt/windows-x86_64/bin/llvm-strip.exe" --strip-unneeded -o "$libDir/libprojectsts.so" "$out/jni/$Abi/libprojectsts.so"
if ($LASTEXITCODE) { throw 'Failed to strip native symbols.' }
if ($NativeOnly) { return }
$gradle = (Get-Command gradle.bat -ErrorAction Stop).Source
$options = @('--no-daemon', '-p', $PSScriptRoot, "-PengineDir=$engine", "-PgameAbi=$Abi")
if ($Offline) { $options += '--offline' }
& $gradle @options ':app:clean' ':app:assembleDebug'
if ($LASTEXITCODE) { throw 'APK assembly failed.' }
$apk = Join-Path $PSScriptRoot 'app/build/outputs/apk/debug/app-debug.apk'
$file = Join-Path $out "projectSTS-$Abi-debug.apk"
Copy-Item -LiteralPath $apk -Destination $file -Force
& "$android/build-tools/35.0.0/apksigner.bat" verify $file
if ($LASTEXITCODE) { throw 'APK verification failed.' }
& "$android/build-tools/35.0.0/zipalign.exe" -c -P 16 4 $file
if ($LASTEXITCODE) { throw 'APK alignment failed.' }
& python -X utf8 "$PSScriptRoot/check_apk.py" $file $Abi
if ($LASTEXITCODE) { throw 'APK contents differ from source.' }
Get-FileHash -Algorithm SHA256 -LiteralPath $file
