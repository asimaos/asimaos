# Getting help and reporting a problem

## Look here first

- **These guides**: the search on the website looks through all of them.
- **Asima OS Manager → Health** checks the system and lists failed starts and crashes, each marked
  "fixed since" once a later start worked.
- **Asima OS Manager → Status** shows the version, the space, the protection and what happened
  lately.

## Asking for help

Ask in **GitHub Discussions** or on the **Asima OS Discord server**
(https://discord.gg/CC78snXd7w; the website's Community page links to both): other people may have
had the same problem. Say which flavour and version you have (Asima OS Manager → Status), what you
did and what happened.

## Reporting a problem

When something doesn't work as it should, open an **issue** on GitHub. A good report has:

1. The flavour and version (Asima OS Manager → Status, or `asimaos version`).
2. What you did, step by step.
3. What you expected, and what happened instead.
4. **The problem report**, below.

### The problem report

Asima OS Manager → **Health** → **Problem report** makes one: the versions, the health check, the
failed starts, crash logs, failed services, recent errors and the hardware. Read it and edit it
before you share it; it never contains passwords or keys, and **nothing is sent by itself**: you
save it and attach it to the issue. In a terminal, `asimaos report report.txt` saves the same.

For hardware problems, Asima OS Manager → Hardware → **Copy system report** gives the details of
this computer. A controller no driver takes is listed in Asima Gaming → Controllers with its ID.

## Security problems

Please don't report a security problem in public. The website's Security page says how to report
it privately, and what happens then.
