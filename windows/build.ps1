$ErrorActionPreference = 'Stop'
$revision = 'c331e9ca30b539cb5104150cabd654b6d6cd011c'
New-Item -ItemType Directory -Force build/engine | Out-Null
curl.exe --retry 3 -fsSL "https://codeload.github.com/ggml-org/whisper.cpp/tar.gz/$revision" -o build/source.tar.gz
if ($LASTEXITCODE -or (Get-FileHash build/source.tar.gz).Hash -ne 'eb9477674d4688b6ceb2681730b1ebb7967c14330e951a8dd30a925feaa11643') { throw 'Source integrity' }
tar -xf build/source.tar.gz -C build/engine --strip-components=1
if ($LASTEXITCODE) { throw 'Extraction' }
cmake -S windows -B build/win -A x64
if ($LASTEXITCODE) { throw 'Configure' }
cmake --build build/win --config Release --target GoyAlmaSTT --parallel 4
if ($LASTEXITCODE) { throw 'Compile' }
$exe = Resolve-Path build/win/app/GoyAlmaSTT.exe
if ((Start-Process $exe -ArgumentList '--test' -PassThru -Wait).ExitCode) { throw 'Smoke tests' }
if ((Start-Process $exe -ArgumentList '--preview build\preview' -PassThru -Wait).ExitCode) { throw 'Window previews' }
