# Editor updates

[Español](UPDATES.es.md)

| File | What it does | Behavior to preserve |
| --- | --- | --- |
| [studio_updates.hpp](../../src/services/studio_updates.hpp) | Defines preferences, release metadata, and panel states. | Allow one network job at a time and keep it cancellable. |
| [studio_updates.cpp](../../src/services/studio_updates.cpp) | Chooses a release, verifies installer bytes, and saves the download. | Require a newer release and a matching EXE name, architecture, size, and SHA-256. |
| [studio_update_panel.cpp](../../src/editor/studio_update_panel.cpp) | Displays settings, results, notes, and actions. | Require a click to download. The user opens the installer from Explorer. |
| [studio_upgrade.nsh](../../packaging/studio_upgrade.nsh) | Detects an installed EXE, compares versions, and preserves the directory. | Keep the CPack flow for fresh installs and stop when downgrading or when the EXE is in use. |
| [verify_updates.cpp](../../tests/verify_updates.cpp) | Tests channels, numeric ordering, tags, and installer selection. | Add rejection cases when changing the release or asset format. |

## Checks

`StudioApp` loads `updates.json` from its state directory. Startup checks and pre-releases default to off. When a startup check finds a release, Studio opens the panel. `StudioUpdates::poll` reads the result on the UI thread and shutdown requests cancellation of the active job.

The service reads up to 30 public releases and compares the three numbers in `vX.Y.Z` tags. It skips drafts, legacy unnumbered tags, and equal or older releases. It displays notes as plain text. `STUDIO_UPDATE_NETWORK=OFF` disables checks. [GitHub Releases API](https://docs.github.com/en/rest/releases/releases#list-releases)

## Download and installation

On Windows, the asset version and architecture must match and GitHub must provide its SHA-256. The transport uses HTTPS, limits redirects and size, and verifies the bytes before saving to a unique folder under `updates/` with the Internet zone marker. Linux and macOS link to the release so users can choose a package.

The installer reads the public Windows installers' registry entry and the installed EXE version. It offers to update an older version or reinstall the same version in the recorded directory. Preferences and projects stay in their user locations. CPack generates the payload and uninstaller.

## Contributing

Run `StudioUpdatesTest` when changing release selection. To verify the installer, start from the previous installer in an isolated environment and test a custom path, a user preference, and editor startup after the upgrade. Automatic installation is pending Authenticode signing, verification of the expected publisher, and a Windows upgrade test. [Build guide](../BUILD_AND_TEST.md)


## ISEP and official announcements

| File | Responsibility |
| --- | --- |
| [src/services/studio_news.cpp](../../src/services/studio_news.cpp) | Announcement catalog and read state. |
| [src/services/studio_news.hpp](../../src/services/studio_news.hpp) | Announcement catalog and read state. |
