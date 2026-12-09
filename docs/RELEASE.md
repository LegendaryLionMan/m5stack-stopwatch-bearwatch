# GitHub release runbook

Publication follows the owner’s approval. Confirm the version in [VERSION](../VERSION), repository visibility, and license. Run the tests in [Testing](TESTING.md) and record feed permissions in [Data](DATA.md).

Review the Git history and release files for credentials, station network details, raw provider data, and physical-device logs. Build the production environment from a clean checkout or Git archive. Archive the firmware and its SHA-256 checksum. Use the documented PlatformIO upload for an existing watch to preserve its settings.

Push `main` and an annotated `vMAJOR.MINOR.PATCH` tag for the reviewed commit. Create the GitHub release from that tag with a version and descriptive title, release notes, and production firmware. Preserve the Casio license notice in source and release bundles.
