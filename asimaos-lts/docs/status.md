# Status

## Current

Cosmic LTS is built on Arch by the same shared builder as Asima OS (D71). The edition adds COSMIC,
`linux-lts`, CuteCosmic and its own desktop/session files; the applications, services, immutable
system, installer, Rescue and tester are shared.

The current release is **2026.12.20.1**, named **Stable 1.12.1**. It passed every suite in the
full 20–21 December 2026 VM round: services and the shared application code, the Arch OS build,
installed-disk checks (59/59), enforced Secure Boot (18/18), TPM unlock and optional PIN (20/20),
settings reset and factory reset (8/8), own Secure Boot keys (4/4), Asima Rescue (23/23), repair
from a USB stick (4/4), encrypted and plain ISO installation (73/73 each) and Flathub/Distrobox
(4/4). The first Arch build, 2026.12.10.1, had passed the 11–13 December round as Beta 1.12. The
2026.12.15.1 files were removed on 16 December and are not reused.

Virtual-machine success does not replace validation on real hardware. Real-hardware validation of
2026.12.20.1 remains open.

## Trust and releases

The update manifest carries signed `PRODUCT_ID=asimaos-lts`; Main and Cosmic LTS refuse each other's
signed updates. LTS release, Secure Boot and TPM signing identities are separate and remain outside
Git. The working copies are in the mode-700 Cosmic LTS key store outside the workspace; asimaos-official's encrypted archive remains the off-PC restore copy.

The release is published under the fixed names on the Internet Archive (`asimaos-lts-stable`), and
the website's Download page and Asima Hub carry it; Asima Hub 1.12.2 is on GitHub Releases and the
SourceForge mirror is pending. The post-release source fixes noted in Main's status document are
shared in the repository for the next update, without a new image yet.
