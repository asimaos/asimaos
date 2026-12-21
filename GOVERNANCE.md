# How Asima OS is run

Asima OS is a community open-source project, maintained in the open by the Asima OS team. This
page explains who decides, how changes get in and how a release is made.

## Who decides

The project's maintainers decide what Asima OS does, what goes into a version, and when a version
is released. The project lead for now is the project account `asimaos-official`. Every decision and
its reason is written down in [`docs/decisions.md`](asimaos-main/docs/decisions.md), which wins
wherever other documents disagree. Questions and ideas are welcome in the issues; a decision that
changes how something works is discussed first and then recorded there.

## How changes get in

Work happens in the project's private working repository. The public repositories, `asimaos`,
`asimaos-hub` and `asimaos-website`, are published from it, each commit with its message, author
and date. A pull request here is applied there with its author kept, and appears here with the next
publish; the pull request is then closed with a note. Contributions are under GPL-3.0-or-later,
with no sign-off line or extra agreement.

## How a version is released

1. The version is built from a pinned Arch Linux snapshot, and the automated checks run: formatting
   and lint, the services' tests, the apps' screens, and the virtual machine suites (installing,
   updating, going back, Secure Boot, TPM unlock, the repair tools).
2. The maintainers test it on real computers.
3. The release key signs the update file and the checksums of the ISO. The key stays with the
   project's maintainer, in an encrypted backup, and is never in any repository.
4. The release goes to the website, the news, the Internet Archive and (as a mirror) SourceForge,
   and Asima Hub tells people about it.

[`docs/status.md`](asimaos-main/docs/status.md) shows what works today and the limits.

## Becoming a maintainer

Someone who has helped for a good while — with changes, tests on real hardware or answers to other
people — may be invited to become a maintainer. Maintainers review and merge changes and look after
the issues. The signing keys stay with the project's maintainer.

## Conduct

Everyone here follows the [code of conduct](CODE_OF_CONDUCT.md).

## Changes to this page

The maintainers change this page; each change is in the repository's history.
