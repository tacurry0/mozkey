# Rekey Windows identity migration — work in progress

Core names assigned for the Rekey draft:

| Identifier | Value |
| --- | --- |
| MSI UpgradeCode | C4E6D9B2-7A13-4F85-9D20-8B6A3C7E14F5 |
| TSF text service CLSID | A7B6E142-5F83-4A9D-B721-0F8E4C6D239A |
| TSF Japanese profile GUID | DA4C7E19-8B25-4F63-A9D0-5E217BC846F2 |
| Install directory | Program Files (x86)/Rekey |
| User profile directory | FOLDERID_LocalAppDataLow/Rekey (normally %USERPROFILE%/AppData/LocalLow/Rekey; not %LOCALAPPDATA%/Rekey) |
| Cache service | RekeyCacheService |
| IPC prefix | rekey. |

This commit updates these primary source locations together, including the TSF registry lookup. The C++ namespace and internal file names are intentionally not globally renamed.

**Do not install or distribute this draft.** Remaining work includes finding other hard-coded GUIDs, process basename collisions and shared SysProcs registry entries, Zenz named pipes and mutexes, firewall and installer custom actions, resource/UI branding, all installer identity verification scripts, and install/upgrade/uninstall coexistence tests. Existing upstream release contract tests still expect upstream identifiers; do not bypass them to ship a Rekey MSI. Create a separate Rekey contract before enabling a Rekey release. The baseline build runs on the unchanged main commit.

## Follow-up isolation

- Firewall rule names now use the Rekey prefix, so install/remove operations target the Rekey rules rather than deleting upstream rules with the same names. The existing outbound blocking behavior is retained.
- Windows Zenz scorer, default client configuration and diagnostic scripts use the same new pipe name; the scorer singleton mutex is separate.
- Windows cache service resource strings display Rekey.
- Remaining: check all additional pipe-name literals in tests, GUI config, lifecycle scripts and runtime probes; validate concurrent Zenz instances; separate executable basenames and shared SysProcs registry entries; audit release scripts and run coexistence/upgrade/removal tests. Existing upstream tests may still require old names. This is not a release approval.

## Process and build validation follow-up

- The Windows server and renderer build outputs, installed names, default runtime paths, firewall program paths and Terminal Server SysProcs entries now use rekey_server.exe and rekey_renderer.exe. Other process basenames remain under review. 
- The network import/string scanners include both mozc and rekey binary prefixes; the offline checks are not removed.
- Windows executable product/company metadata now displays Rekey while the original copyright remains intact.
- Added a separate branch-triggered Rekey draft build, with source identity tests and the existing offline checks and focused conversion tests. It does not publish releases. A successful build is not proof of safe coexistence; any artifact is an unsigned VM-only draft.
- Remaining: Windows actual install/uninstall/upgrade/coexistence, remaining process identity checks, UI branding/icons, independent public version numbering and update notifications.

## Next revision (kept separate from the current in-flight CI)

- User-facing release version is 0.1.0 using existing version-generation machinery, with MSI technical version 102.1.0 under Rekey's own UpgradeCode, using a new Rekey-specific Windows version mapping. This exceeds the first draft (101.1.0). The actual upgrade must still be tested.
- Configuration dialog's TSF icon lookup and refresh now target Rekey GUIDs; default-IME restore points use an independent registry path.
- GUI product label and help links point to Rekey; original license/copyright unchanged.
- Added a new multi-resolution product icon (teal keycap with white R). The primary language-bar icon is separate from the unchanged selectable monochrome icons; verify resource order on the compiled DLL. Other mode indicators are retained.
- Existing in-flight draft workflow remains on its original commit. This follow-up requires a new build after integration; none of these changes have been compiled yet.

## Resume checkpoint

- The first Rekey draft (8a4cbb3d2986) passed its Windows CI; the user reported that install and normal typing work on a Windows PC. Coexistence, removal and upgrading were not confirmed.
- Corrected package and PE file version ordering together before starting the next build. A lower 0.1 product version must not cause an MSI downgrade or skip newer versioned binaries.
- New CI checks read the actual MSI database without installing it, verify product identity, UpgradeCode and expected version, and run independent version mapping tests. This is not an actual upgrade test.
- v0.5 and v1.0 stay on separate draft branches pending targeted tests; main remains unchanged.
