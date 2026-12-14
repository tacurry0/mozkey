# Rekey v1.0 development

Target: Windows 11 x64, Japanese UI, local-first Simeji-style IME with no external transmission of input. One integrated development line; intermediate MSI artifacts remain test-only and version 0.x until acceptance.

Integrated first slices: independent Windows identity, 0.1.0 branding, forward-compatible Windows package version, narrow deterministic alternate reading correction and explicit local phrase candidates. Candidate templates are blocked in private/password/incognito contexts and do not learn. These are not general AI correction or a full template editor. Tests for the added code are included in the Windows draft workflow; build and real update/coexistence remain unverified.

Remaining work: contextual typo/grammar correction without bypassing the existing protection policy, prediction and app-specific modes, local assistant/translation feasibility, editable templates, clipboard history with privacy controls, emoji search, settings/themes, update notification, and full installation/upgrade/IME verification. Existing functional draft must remain recoverable; no final v1 release until the functions and validation are complete.
