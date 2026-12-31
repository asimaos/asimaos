# Development

Asima OS is a workstation that stays clean: you experiment in containers, virtual machines and your
home folder, never in the system, so nothing you try can break it, and removing it removes all of
it.

## Already in the system

git, OpenSSH, Python, gdb, strace and perf; **Podman** (with the `docker` command), **Distrobox**
and **Toolbx** for containers; **Nix** for command-line tools; QEMU and libvirt for virtual
machines, with `virt-install` and QEMU's user-mode emulators (`qemu-user-static` with binfmt_misc)
for other architectures.

The tools that must run on the computer itself are there too: the running kernel's headers
(`linux-headers`), DKMS with gcc and make for drivers and modules built against it, `bpftrace` for
eBPF, `openocd`, `flashrom`, `dfu-util` and `picocom` for hardware and firmware work, and network,
storage, hardware and graphics diagnostics (`tcpdump`, `nmap`, `socat`, `ethtool`, `wireguard-tools`,
`dig`, `mtr`, `iperf3`, `dmidecode`, `sensors`, `smartctl`, `nvme`, `parted`, `mdadm`, `xfs_*`,
`f2fs_*`, `hdparm`, `ddrescue`, `vulkaninfo`, `glxinfo`, `vainfo`, `clinfo`). Other compilers, IDEs
and languages are one set-up or container away (below).

## Asima Setup → Development set-ups

| Set-up | What it gives you |
| --- | --- |
| **Developer tools** | Python (pipx), Node.js, Rust (rustup), Go, Conda (Miniforge) and Homebrew, each in your home folder, from its makers' own downloads, checked |
| **Containers** | DistroShelf to manage Distrobox containers, and ready-made containers: Arch Linux with one kind of work's tools |
| **Virtual machines** | Virtual Machine Manager |

Asima Setup → Development also has editors and tools from Flathub: VS Code, VSCodium, Zed, the
JetBrains editors, Android Studio, GitHub Desktop, Meld, DBeaver, Postman and Podman Desktop.

## Containers: any distribution's packages

A Distrobox container is a whole distribution (Arch Linux, Ubuntu, Fedora, Debian…) that shares
your home folder, so its programs see your files and can appear in your app menu.

```bash
distrobox create --name dev --image archlinux:latest
distrobox enter dev
sudo pacman -S base-devel nodejs
```

Inside the container, `distrobox-export --app NAME` puts one of its apps in your menu. Asima App
Center can also install a program from a distribution's packages for you: it goes into a Distrobox
container (one with Arch Linux, when you have none yet). Podman runs other containers as you,
without root; `docker` commands work too.

## Command-line tools with Nix

```bash
nix profile install nixpkgs#ripgrep
```

Nix keeps every tool in your own profile; `nix profile remove` takes it away again.

## Virtual machines

Virtual Machine Manager (Asima Setup) runs virtual machines with QEMU and KVM; from a terminal,
`virt-install` creates one and `virsh` manages it. A computer with two graphics cards can give one
to virtual machines: Asima OS Manager → Hardware.

## Disk use and limits

Containers, virtual machines and tools can grow. Asima OS Manager → **Disk use** shows what each
takes (containers, virtual machines, Nix, Flatpak apps, home folders) and can set a limit on them.

## Your own servers on the network

Asima Shield lets nothing in from other devices on Public networks. The **Developer** zone allows
local development servers (ports 3000–9000) and everything from your virtual machines' and
containers' networks; choose it for a network in Asima OS Manager → Shield ([Shield](shield.md)).
Asima OS Manager → **Ports** shows what listens for connections on this computer.

## The `asimaos` command

The `asimaos` command does the Asima OS apps' jobs in a terminal, through the same password
prompts: `asimaos status`, `asimaos update FILE`, `asimaos versions`, `asimaos snapshot`,
`asimaos snapshots`, `asimaos report`, `asimaos shield` and more. `asimaos help` lists them.
