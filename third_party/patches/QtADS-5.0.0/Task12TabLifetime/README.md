# QtADS 5.0.0 · queued tab lifetime patch

Date: 2026-12-01. Local compatibility patch for Task12 T12.2; the upstream version remains 5.0.0.

`ShellUserLayout` reproduced an access violation (`0xc0000005`, QWidget::isAncestorOf / QScrollArea::ensureWidgetVisible) after unpinning, saving, reopening and resetting an ADS layout. `DockAreaTabBarPrivate::updateTabs()` captured a raw tab pointer in a zero-delay timer; layout changes can delete or reparent that tab while the tab bar remains alive.

The queued call now holds a QPointer to the tab and checks that it still belongs to the receiver tab bar before scrolling. The QObject context still cancels the callback if the bar dies. Active-tab behavior and docking ownership are unchanged.

- Original source, including its copyright header: `OriginalDockAreaTabBar.cpp`.
- Original SHA-256: `1F827B9A94B21C30C0CAF432F06BB8E7BF188D20B4A2AE246E1949E296190AD9`.
- Patched source SHA-256: `E6333C3D4BE1B1A52960C18D6E81B17BB03BC874736E9D2FD84FF92509DFF613`.
- Exact root-relative patch: `TabLifetime.patch`. It is already applied to the vendored source; do not apply it twice.
- License: existing QtADS LGPL 2.1-or-later; see [license](../../../Qt-Advanced-Docking-System-5.0.0/gnu-lgpl-v2.1.md).

No new library, runtime tool or binary is distributed here. Only `build/task12-t122/` is rebuilt. T12.0/T12.1 frozen runtime files remain unchanged. The original crash and regression outcomes are recorded in [T12.2](../../../../docs/Tasks/Task12T12.2.md).
