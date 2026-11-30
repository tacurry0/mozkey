# Rekey Windows identity migration — work in progress

Core names assigned for the Rekey draft:

| Identifier | Value |
| --- | --- |
| MSI UpgradeCode | C4E6D9B2-7A13-4F85-9D20-8B6A3C7E14F5 |
| TSF text service CLSID | A7B6E142-5F83-4A9D-B721-0F8E4C6D239A |
| TSF Japanese profile GUID | DA4C7E19-8B25-4F63-A9D0-5E217BC846F2 |
| Install directory | Program Files (x86)/Rekey |
| User profile directory | LocalAppData/Rekey |
| Cache service | RekeyCacheService |
| IPC prefix | rekey. |

This commit updates these primary source locations together, including the TSF registry lookup. The C++ namespace and internal file names are intentionally not globally renamed.

**Do not install or distribute this draft.** Remaining work includes finding other hard-coded GUIDs, process basename collisions and shared SysProcs registry entries, Zenz named pipes and mutexes, firewall and installer custom actions, resource/UI branding, all installer identity verification scripts, and install/upgrade/uninstall coexistence tests. Existing upstream release contract tests still expect upstream identifiers; do not bypass them to ship a Rekey MSI. Create a separate Rekey contract before enabling a Rekey release. The baseline build runs on the unchanged main commit.
