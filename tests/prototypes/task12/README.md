# T12.0 isolated probes

This standalone CMake project does not participate in the root build. It imports
the existing Debug ADS 5.0.0 library from `build/task12-t120`, uses the real
`SclTableInteraction`, and creates only bounded synthetic widgets. It does not
start Redis, open real engineering files, or register production pages/resources.

Run from the repository root in PowerShell 7. Build PATH uses the selected
`D:/msys64/ucrt64/bin`; native runners replace it with deployed runtime + Windows
system directories. Use a new output name for every run; failures are retained.

```powershell
$env:PATH = 'D:/msys64/ucrt64/bin;C:/Windows/System32;C:/Windows'
cmake -S . -B build/task12-t120 -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON -DIEC61850_ENABLE_SCL_UNIT_EXPORT=OFF -DIEC61850_BUILD_MMS_PROTOTYPE=OFF -DIEC61850_BUILD_SCL_EDIT_PROTOTYPE=OFF
cmake --build build/task12-t120 -j 4
$env:PATH = "$PWD/build/task12-t120/bin;C:/Windows/System32;C:/Windows"
$env:QT_QPA_PLATFORM = 'offscreen'
$env:IEC61850_LOCAL_SCL = $null
& D:/msys64/ucrt64/bin/ctest.exe --test-dir build/task12-t120 --output-on-failure -j 1
# Freeze only once. The script refuses an existing frozen folder.
./scripts/FreezeTask12Baseline.ps1

$env:PATH = 'D:/msys64/ucrt64/bin;C:/Windows/System32;C:/Windows'
cmake -S tests/prototypes/task12 -B build/task12-t120/probes -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/task12-t120/probes -j 3
./tests/prototypes/task12/RunProbes.ps1 -OutputName repeat-probes
./tests/prototypes/task12/RunBaseline.ps1 -OutputName repeat-native
# Known T12.0 native anchor failure, isolated reproduction:
./tests/prototypes/task12/RunBaseline.ps1 -OutputName repeat-dataset -DataSetOnly
```

For an independent baseline directory, pass `-DTASK12_BASELINE=<absolute build>`
to CMake and the matching `-BaselineDirectory` to RunProbes. The current import
layout targets the documented Windows UCRT64 Debug build, not other platforms.

Probe assertions cover ADS object identity/focus/float/restore, MDI title dragging
and canvas clipping, physical raster sizes at four DPR settings, and visible
wrapped-row alignment with one measuring owner. They do not certify all product
menus, history, keyboard use, physical DPI/cross-screen, or optical icon quality.
The frozen native regression is separate and currently fails the dataset return
anchor gate. The production fix was verified later; this frozen failure remains unchanged. See [validation status](../../../docs/VALIDATION.md).
