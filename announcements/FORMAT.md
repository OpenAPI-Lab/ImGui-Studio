# Official announcements format 1

ImGui Studio fetches `announcements/catalog.txt` from the `main` branch of the official OpenAPI-Lab/ImGui-Studio GitHub repository. Updating this file can deliver announcements to compatible installations without a new application release. The initial catalog is empty.

## File format

Use UTF-8 with LF or CRLF. Start with `FORMAT_VERSION=1` and `REVISION=N`. Increase the unsigned revision for each change. A revision is immutable once distributed. Separate each `[ANNOUNCEMENT]` block by a blank line. Field names are case-sensitive and unique within a block. Unknown fields invalidate that block.

Required fields are `ID`, `PUBLISHED`, `CATEGORY`, `PRIORITY`, `TITLE.en` and `CONTENT.en`. IDs have 32 lowercase hexadecimal digits and are permanent across edits and translations. Assign a new random ID to a new announcement. Dates use UTC in the form `2026-12-15T12:00:00Z`. `EXPIRES` is optional and exclusive. `MIN_VERSION` and `MAX_VERSION` follow the updater's SemVer precedence. Bounds are inclusive except `MAX_VERSION` for `UPDATE`, which is required and denotes the first installed version that satisfies the update.

Add matching `TITLE.<language>` and `CONTENT.<language>` for each language. Codes are lowercase letters, digits and hyphens. The editor tries the exact language, its primary language and English. `LINK.<language>` is optional and must point to the project's official HTTPS GitHub repository or a path below it. Links require a click. Text is literal. Use `\\` for a literal backslash and `\n` for a line break in content. An equals sign after the field separator is literal.

| Category | Default duration in the authoring tool |
| --- | --- |
| GENERAL, MARKETPLACE, FEATURE | 14 days |
| IMPORTANT, RELEASE | 30 days |
| SECURITY | Until withdrawal or an explicit expiry |
| UPDATE | Until the target version is installed, expiry, or explicit replacement |
| PERMANENT | Until withdrawal or an explicit expiry |

Priorities are `NORMAL`, `HIGH`, and `CRITICAL`. Display order is priority, newest publication time, then ID. An active announcement remains available after it is read.

## Withdrawal, replacement and limits

Set `STATE=WITHDRAWN` on the previous block and retain it as a tombstone. A replacement is a new, later announcement with `REPLACES=<old ID>`. Its old ID must appear as withdrawn. Keep tombstones in later revisions and preserve the meaning of expired or withdrawn IDs. Create a new ID to reissue a finished announcement.

The reader bounds the catalog to 1 MiB and 2,048 blocks, with up to 64 KiB and 40 fields per block. Titles allow 256 bytes, content 4 KiB, and links 512 bytes. Individual malformed blocks can be skipped when there is no valid cached catalog. Once a valid catalog is present, a partial or older catalog cannot replace it. All active applicable entries are navigable.

## Requests and local state

HTTPS requests run in the background through Studio's existing HTTP layer. The normal refresh is every six hours with ETag validation. Transient errors retry after fifteen minutes and keep the last valid snapshot. The existing GitHub release check supplies recent eligible release notes and update notifications from its own response. Its startup and prerelease settings remain in effect. It retains a bounded copy of the GitHub release response for offline news.

Read state lives under Studio's user state directory in `notifications-read.txt`. It records positive read identities only. Official announcements use their ID and updates use the normalized release version, independent of notes and language. Writes use the editor's atomic file writer. Valid lines are recovered under a recognized header. After a fresh complete catalog is confirmed, the reader can remove read entries for explicit withdrawals and entries expired for at least 90 days. It keeps entries missing from a snapshot, version-inapplicable records, and update-version identities to prevent stale or edited data from being marked new. Network failures and cached reads do not trigger pruning.
