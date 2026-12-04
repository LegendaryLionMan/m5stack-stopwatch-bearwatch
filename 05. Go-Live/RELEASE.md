# Bear Watch release gate

Bear Watch is in the Testing stage. The first planned public version is `1.0.0`. The [changelog](../CHANGELOG.md) collects local changes under Unreleased. Use the [publication runbook](../docs/RELEASE.md) once the owner approves the release and repository destination.

1. Review the [verification matrix](../03.%20Testing/TESTING.md), [bug report](../03.%20Testing/BUG_REPORT.md), and [data permissions and coverage](../docs/DATA.md). Record the tested commit, build target, and device evidence.
2. Verify the final README and owner card against the production build. Keep private setup values and device logs out of Git and the release bundle. Confirm the product and reused code licenses.
3. Build the production firmware, record the checksum, and review the changelog for the approved release. Build and publication instructions are in the [publication runbook](../docs/RELEASE.md).
