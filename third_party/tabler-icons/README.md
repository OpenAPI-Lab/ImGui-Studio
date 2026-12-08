# Tabler Icons

ImGui Studio embeds a subset of the outline TrueType font from the official [Tabler Icons 3.55.0 release](https://github.com/tabler/tabler-icons/releases/tag/v3.55.0). The original copyright and MIT notice accompany the subset. The [semantic mapping](../../src/editor/studio_glyphs.inc) assigns each editor role to an upstream name and code point. Dear ImGui renders the outline glyphs with the active palette and the existing control positions and states. Building or running Studio requires only the checked-in subset.

To replace a glyph, update its upstream name in the mapping. Run the script with the pinned local archive from the [official package registry](https://registry.npmjs.org/@tabler/icons-webfont/-/icons-webfont-3.55.0.tgz) and FontTools 4.61.1.

```sh
python third_party/tabler-icons/update_subset.py path/to/icons-webfont-3.55.0.tgz
```

The script verifies the package hash and checks all icon names against the outline catalog. Review the mapping and subset together. Run `imgui_studio --font-smoke-test` to verify glyph coverage. Updates to the upstream version require a new archive pin and a license review. [Upstream license](LICENSE)
