# ISEP 1.0 catalog lab

This optional Go helper verifies one target or one publisher's restriction list from a TUF test repository. It is built separately from Studio using Go 1.27 and the pinned go-tuf/v2 module. The lab uses public test roots and disposable profiles.

## Invocation

Build with `go build -mod=readonly -trimpath .`. Send one JSON object on standard input and read one JSON result from standard output. A failing invocation returns a nonzero exit status and a bounded diagnostic on standard error.

| Request field | Meaning |
| --- | --- |
| origin | Name assigned to the source in approved local configuration |
| metadataUrl | Approved HTTPS metadata endpoint, or literal loopback HTTP for a lab server |
| rootFile and rootSha256 | Absolute path and independently confirmed SHA-256 of the bootstrap root |
| cacheDir | Absolute path to an owner-controlled directory for trusted metadata |
| publisherId and channel | Expected publisher namespace and package channel |
| path | Repository-relative path under the expected publisher's namespace |

The helper rejects redirects and never accepts credentials on the command line. The caller must bind each configured origin to its approved endpoint and root. Keep the trusted cache across runs. A failed or interrupted refresh can leave `refresh.lock`. Recover through the trusted profile only after verifying that the writer has exited. Keep the cached metadata and version history.

A package result contains `sourceId`, `origin`, `path`, `length`, `sha256`, `publisherId`, `id`, `version`, `manifestSha256` and `channel`. The derived source ID binds the name, endpoint and pinned bootstrap root. Stage the package privately. Verify the bytes and ISEP signature with Reader and pass an authenticated candidate to Store. The application still controls user consent and execution. An approved catalog manifest can be remembered for offline use with Store’s approveCatalogArtifact. Keep catalog consent separate from the permission to execute native modules.

To query restrictions, request `<publisherId>/revocations.json`. In the lab the signed TUF target's custom metadata carries schema 1, publisherId, channel and an ordered list of entries with digest and reason. The restriction affects the source and publisher returned by the helper. The caller can add those digests to Store's durable denylist. An empty list leaves previously learned restrictions in place. Scope any report to the returned source, publisher and digest. A useful report includes the package version, reason or symptom, observation time, validation outcome and supporting evidence. The lab does not transmit reports.

## Validation

Run `go test -mod=readonly -v .`. The subprocess integration test also requires `ISEP_TEST_HELPER` set to the absolute helper executable path and `ISEP_TEST_STORE` set to the absolute path of the existing CMake verify_isep_store test executable. It serves the independent signed ISEP fixture over loopback, takes both receipts from the helper process, checks installation and offline use through Store, then confirms that a durable authenticated restriction blocks use. An optional graphical harness also runs the Marketplace source, installation and revocation controls. A production bootstrap requires separately approved roots.

## Marketplace in an ISEP-enabled build

Set `IMGUI_STUDIO_ISEP_CATALOG_HELPER` to the absolute path of the verified helper for the platform before launching Studio. Marketplace does not get an executable path from catalog configuration. Open the ISEP section and expand **TUF**. Enter the path to the source JSON and select **Review TUF source**. The source JSON uses the same fields as the request table, with the exception of `cacheDir`, which Studio supplies from its private profile. It also accepts `packageProfile` with `light`, `general` (default), or `development`. Review that upper bound before authorizing the source. ISEP still checks the effective contributions and their budgets. Review the displayed endpoint, bootstrap root path and SHA-256, publisher, channel and selected target before authorizing the request.

The lab source must supply an authenticated `<publisherId>/revocations.json` entry, even if its list is empty. **Trust this root and review package** checks restrictions first and then prepares the usual ISEP review, including license, signature, contribution and compatibility. The installation button rechecks the policy and exact target before committing. The transport rejects redirects and streams to a private temporary file. It checks the authenticated length, authorized profile, free space and SHA-256. The archive limits are 1 GiB, 4 GiB and 16 GiB for light, general and development. Initial native activation uses the existing project-session consent. A compatible update from the same source and channel uses the existing generation coordinator and revalidates catalog trust before publication. If a version is pinned, the module cannot coexist, or a consumer is busy, Studio defers the update.

**Trust this root and check revocations** updates restrictions independently of the downloadable target. The current Studio session closes matching native draw entry points before the next draw and keeps references until the existing Vulkan fences permit retirement. The project and the selected installation remain available for diagnosis. When an idle second process needs to learn a restriction, use Marketplace refresh. Native activation and rollback check the saved restrictions independently before use.
