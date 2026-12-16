# Nexusflow Notepad development standards

These instructions apply to the entire repository. Review the affected code, README.md, build files, and relevant tests before changing behavior.

## Documentation

- Keep README.md accurate to the application users can run today. Update the relevant sections in the same change whenever a user-facing feature is added, modified, or removed.
- Document new or changed keyboard shortcuts, configuration options, and visible behavior. Remove obsolete descriptions. Update build and installation instructions when those processes change.
- Avoid README.md edits for internal implementation details that do not affect users. Keep `docs/requirements.md` aligned when a product requirement changes.

## Bugs and regression testing

- Reproduce or trace a bug to its root cause before changing code. Add a focused regression test for the discovered failure wherever practical; explain when a useful automated test is not feasible.
- Run relevant existing tests after every code change. Verify that existing functionality still works, including startup, tab changes, and editor interactions when relevant.
- `make -j2 all test-build` builds the Windows application and native regression executable. Run `tests/highlighting_test.exe` on Windows, or through WSL Windows interoperability. The test uses a private Windows desktop and clipboard.
- A successful MinGW cross-build establishes that a Windows executable was produced; it does not establish correct Windows UI behavior. Report build, native runtime, and manual UI results separately. State explicitly which tests could not be run.

## Code quality

- Preserve existing behavior and shortcuts unless the task explicitly changes them. Reuse the current Win32, RichEdit, tab, status bar, and workspace utilities where practical.
- Follow the surrounding C++17 style. Keep changes focused and avoid duplicate logic, unnecessary dependencies, and architectural changes unrelated to the request.
- Preserve document contents, active tab, selection, scroll position, focus, and workspace recovery behavior when changing editor or tab code.

## UI quality

- Keep controls visually consistent with the existing palette and maintain a professional appearance. Design affected UI for both light and dark themes; verify both where available and report when a theme cannot be exercised.
- Check Windows DPI scaling, resizing, and keyboard accessibility for affected UI. Avoid clipped controls, stale tab ranges, rendering artifacts, and flicker.
- Test actual Windows control behavior where rendering or interaction depends on Win32 or RichEdit; source inspection and cross-compilation alone are insufficient.

## Definition of done

Before reporting completion:

1. Confirm the requested behavior works and the application builds successfully.
2. Run relevant regression tests and review the diff for unintended side effects.
3. Confirm README.md remains accurate, and update it in the same change whenever user-facing behavior or build/install steps change.
4. Report the files changed, tests run and their results, and any Windows UI or other checks that remain unverified.
