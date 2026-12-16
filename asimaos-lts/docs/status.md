# Status

## Current

Cosmic LTS is built on Arch by the same shared builder as Asima OS (D71). The edition adds COSMIC,
`linux-lts`, CuteCosmic and its own desktop/session files; the applications, services, immutable
system, installer, Rescue and tester are shared.

The first Arch build, **2026.12.10.1**, passed every suite in the full 11–13 December round. It was
validated as Beta 1.12. The later release rebuild, **2026.12.15.1** (Stable 1.12.1), was built and
partly exercised in a VM on 16 December, then both its local copies and its Internet Archive copies
were removed at asimaos-official's request. It is not a release and its downloadable files no longer exist.

## Verified for build 2026.12.10.1

| Area | Result |
| --- | --- |
| Services and the shared application code | Passed |
| Arch OS build and installed-disk checks | Passed |
| Secure Boot enforced | Passed |
| TPM unlock and optional PIN | Passed |
| Settings reset and factory reset | Passed |
| Own Secure Boot keys | Passed |
| Asima Rescue and repair from a USB stick | Passed |
| ISO installation, encrypted and without encryption | Passed / passed |
| Flathub and Distrobox | Passed |

Virtual-machine success does not replace validation on asimaos-official's hardware or the release
rebuild's test round.

## Trust and releases

The update manifest carries signed `PRODUCT_ID=asimaos-lts`; Main and Cosmic LTS refuse each other's
signed updates. LTS release, Secure Boot and TPM signing identities are separate and remain outside
Git. The working copies are in the mode-700 Cosmic LTS key store outside the workspace; asimaos-official's encrypted archive remains the off-PC restore copy.

Publication, a feed download offering and the stable release decision remain asimaos-official-approved steps.
