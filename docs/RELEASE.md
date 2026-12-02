# GitHub 1.0.0 handoff

Publication follows the owner’s 1.0.0 approval. Keep the local `main` history and release candidate available for review. Before publishing, confirm the final version, repository name, visibility and license, run the tests in [Testing](TESTING.md), and record feed permissions in [Data](DATA.md).

Review the staged files for credentials, station network details, raw provider data, and physical-device logs. Confirm the README screenshots and setup page match the flashed build. Build the production environment and archive its firmware and SHA-256 checksum for the approved release. The local candidate directory under `.qa/release-candidate/` contains an app image, a full image for a fresh device, and a checksum list. Use the documented PlatformIO upload for an existing watch to preserve its settings.

After approval, create the chosen GitHub repository, set its URL as `origin`, push `main`, and tag the reviewed commit `v1.0.0`. Publish a GitHub release from that tag with the approved changelog and production firmware. Preserve the existing license notice for Casio code in source and release bundles.
