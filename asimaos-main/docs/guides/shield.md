# Asima Shield: network protection

Asima Shield is Asima OS's firewall. It decides which other devices on a network may connect to
this computer. What this computer connects to (websites, games, your phone) is never limited,
except by the VPN kill-switch when you switch it on.

## Zones

Each network keeps its own zone: your home Wi-Fi can be Home while a café's is Public. Choose the
zone in **Asima OS Manager → Shield** while you are connected to that network (Wi-Fi, cable or VPN).

| Zone | Other devices can reach | For |
| --- | --- | --- |
| **Public** | Nothing | Cafés, hotels, stations, any network you don't trust |
| **Home** (the default) | KDE Connect, finding printers and phones, game streaming | Your home, a trusted office |
| **Developer** | As Home, plus development servers (ports 3000–9000) and everything from your virtual machines and containers | Testing servers from other devices |
| **Not secure** | Everything: Shield stops nothing | Only when you know why; it asks first |

Your virtual machines, containers and Android apps reach the network through their own bridges in
every zone. Remembered networks can be forgotten on the same page.

## The VPN kill-switch

With the kill-switch on, nothing leaves the computer except through a VPN (WireGuard, Tailscale or
another tunnel): if the VPN drops, the connection stops instead of carrying on unprotected.

## What Shield stopped

The Shield page counts the connection attempts it stopped since the computer started. **Ports**
(Asima OS Manager → Ports) lists what listens for connections on this computer: your programs,
your containers' published ports and the system's services, and whether the zone lets other
devices reach them.

## In a terminal

`asimaos shield` shows the zone of the network in use; `asimaos shield public`, `home`,
`developer` or `open` sets it.
