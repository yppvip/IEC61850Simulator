# UI foundation resources

`icons/` contains mechanical copies of the 90 dual-theme PNGs from
`design/supplements/task12-20261130/icons-supplement/`. Geometry remains owned by
`design/icons/GenerateIcons.js`; do not hand-edit these copies. Run
`./scripts/SyncUiIcons.ps1` from PowerShell to verify source hashes, refresh PNGs,
copy the existing seven-size app ICO into `res/Application.ico`, and regenerate
`res/Ui.qrc` and `manifest.json`. No new third-party library or font is distributed.
Original repository rights apply; no new redistribution license is inferred.

`App.qss` consumes ThemeTokens. `Ui_en.json` is the built-in English catalog for
the new foundation components, loaded by a scoped QTranslator. The catalog does
not translate SCL values, paths, enums or business DTOs. Complete legacy UI
translation remains T12.9 work. Runtime resources are embedded in the executable;
the deployed app does not read `design/`.

T12.2 adds shell/rail styles and scoped translations for module empty states,
layout notices, and basic command/task panels. Icon geometry and manifests are
unchanged. Complete legacy strings and diagnostic workflows remain T12.9.
