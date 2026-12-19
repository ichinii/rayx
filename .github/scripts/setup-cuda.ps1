# installs the parts of the cuda toolkit that rayx needs, from nvidia's redistributable archives instead of the 3 GB
# installer: nvcc, the cuda runtime and cccl. any version that nvidia publishes under cuda/redist works.
#   INPUT_CUDA_VERSION: <major>.<minor>.<patch>, e.g. 12.9.1
#   INPUT_CUDA_COMPONENTS: optional, comma separated, the default is cuda_nvcc,cuda_cudart,cuda_cccl
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue" # the progress bar makes Invoke-WebRequest many times slower

$version = $env:INPUT_CUDA_VERSION
if ($version -notmatch "^(?<major>[1-9][0-9]*)\.(?<minor>[0-9]+)\.(?<patch>[0-9]+)$") {
    throw "Invalid CUDA version '$version', <major>.<minor>.<patch> required"
}
$major = $Matches.major
$minor = $Matches.minor
$components = if ($env:INPUT_CUDA_COMPONENTS) { $env:INPUT_CUDA_COMPONENTS -split "," } else { @("cuda_nvcc", "cuda_cudart", "cuda_cccl") }

$redist = "https://developer.download.nvidia.com/compute/cuda/redist"
$dst = "C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v$major.$minor"
$tmp = Join-Path $env:RUNNER_TEMP "cuda-redist"
New-Item -ItemType Directory -Force -Path $dst, $tmp | Out-Null

# the manifest names the archive of each component per platform
$manifest = Invoke-RestMethod "$redist/redistrib_$version.json"
foreach ($component in $components) {
    $archive = $manifest.$component."windows-x86_64".relative_path
    if (-not $archive) { throw "CUDA $version has no component $component for windows-x86_64" }
    $zip = Join-Path $tmp (Split-Path $archive -Leaf)
    Write-Output "Downloading $archive"
    Invoke-WebRequest "$redist/$archive" -OutFile $zip
    # each archive holds one folder, <component>-windows-x86_64-<version>-archive, with bin, include, lib, ...
    & 'C:\Program Files\7-Zip\7z' x $zip -o"$tmp" -y | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Extracting $zip failed" }
    $folder = Join-Path $tmp ([IO.Path]::GetFileNameWithoutExtension($zip))
    Copy-Item -Path "$folder\*" -Destination $dst -Recurse -Force
}

Write-Output "Installed CUDA $version ($($components -join ', ')) to $dst"
Write-Output "CUDA_PATH=$dst" >> $env:GITHUB_ENV
Write-Output "CUDA_PATH_V$($major)_$($minor)=$dst" >> $env:GITHUB_ENV
Write-Output "CUDAToolkit_ROOT=$dst" >> $env:GITHUB_ENV
Write-Output "CMAKE_CUDA_COMPILER=$dst\bin\nvcc.exe" >> $env:GITHUB_ENV
Write-Output "CUDA_VERSION=$version" >> $env:GITHUB_ENV
# the runner image updates msvc on its own schedule, a newer one than nvcc knows must not stop the build
Write-Output "NVCC_APPEND_FLAGS=-allow-unsupported-compiler" >> $env:GITHUB_ENV
Write-Output "$dst\bin" >> $env:GITHUB_PATH
