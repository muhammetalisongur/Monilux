# Code signing policy

**Releases are not signed yet.** Windows may therefore warn about an unknown publisher; compare the
download with `SHA256SUMS.txt` on the release page. An application to the
[SignPath Foundation](https://signpath.org) has been submitted.

- Releases are built on GitHub from the source in this repository, by the
  [build workflow](../.github/workflows/build.yml). Nothing built elsewhere is published.
- What is signed: `Monilux.exe`, its uninstaller and the installer, all made from this source.
- Every release is approved by hand before it is signed and published.

## Roles

| Role | Who |
|---|---|
| Committers and reviewers | [Muhammet Ali Songur](https://github.com/muhammetalisongur) |
| Approvers | [Muhammet Ali Songur](https://github.com/muhammetalisongur) |

Changes from anyone else come as pull requests and are reviewed before they are merged.

## Privacy

This program will not transfer any information to other networked systems unless specifically
requested by the user or the person installing or operating it. Details are in the
[privacy policy](privacy.md).
