#include "setupengine.h"

#include "appcenterengine.h"
#include "desktop.h"
#include "util.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

#include <algorithm>
#include <unistd.h>

using Util::item;

namespace {

// The apps from Flathub that Asima Setup offers, each on its page (asimaos-official, 11 December 2026):
// the five kinds of apps (gaming, development, AI, office, kids), the maintenance tools (backups left
// Asima OS for Pika Backup, D69), and the apps that do a job for one of its set-ups (Windows
// programs, containers, virtual machines). `desktop` limits one to Plasma ("kde") or COSMIC;
// `needs` makes a maintenance tool a suggestion for this computer when it has that hardware
// ("camera", "rgb"); the rest of the maintenance tools suit every computer.
struct App {
    const char *id, *name, *summary, *icon, *page, *desktop, *needs;
};
const App kApps[] = {
    // ── Gaming ──
    {"com.valvesoftware.Steam", "Steam", QT_TRANSLATE_NOOP("SetupEngine", "The biggest PC game store, with Proton for Windows games; game mode needs it"), "applications-games", "gaming", "", ""},
    {"com.heroicgameslauncher.hgl", "Heroic Games Launcher", QT_TRANSLATE_NOOP("SetupEngine", "Your Epic, GOG and Amazon games"), "applications-games", "gaming", "", ""},
    {"net.lutris.Lutris", "Lutris", QT_TRANSLATE_NOOP("SetupEngine", "Every game in one library: Windows, emulators and native"), "applications-games", "gaming", "", ""},
    {"net.davidotek.pupgui2", "ProtonUp-Qt", QT_TRANSLATE_NOOP("SetupEngine", "Other Proton and Wine versions for Steam and the launchers"), "wine-symbolic", "gaming", "", ""},
    {"com.discordapp.Discord", "Discord", QT_TRANSLATE_NOOP("SetupEngine", "Voice, video and text chat with your friends"), "internet-chat", "gaming", "", ""},
    {"com.obsproject.Studio", "OBS Studio", QT_TRANSLATE_NOOP("SetupEngine", "Record and stream your games"), "media-record", "gaming", "", ""},
    {"org.prismlauncher.PrismLauncher", "Prism Launcher", QT_TRANSLATE_NOOP("SetupEngine", "Minecraft, with mods and many versions side by side"), "applications-games", "gaming", "", ""},
    {"org.libretro.RetroArch", "RetroArch", QT_TRANSLATE_NOOP("SetupEngine", "Classic consoles' games, one app for every emulator"), "input-gaming", "gaming", "", ""},
    {"io.github.Faugus.faugus-launcher", "Faugus Launcher", QT_TRANSLATE_NOOP("SetupEngine", "Windows programs and games, with Proton"), "applications-games", "windows", "", ""},
    // ── Development (with the set-ups: developer tools, containers, virtual machines) ──
    {"com.visualstudio.code", "Visual Studio Code", QT_TRANSLATE_NOOP("SetupEngine", "Microsoft's code editor, with its extensions"), "text-x-script", "development", "", ""},
    {"com.vscodium.codium", "VSCodium", QT_TRANSLATE_NOOP("SetupEngine", "Visual Studio Code without Microsoft's tracking"), "text-x-script", "development", "", ""},
    {"dev.zed.Zed", "Zed", QT_TRANSLATE_NOOP("SetupEngine", "A fast code editor, for working together"), "text-x-script", "development", "", ""},
    {"com.jetbrains.IntelliJ-IDEA-Community", "IntelliJ IDEA Community", QT_TRANSLATE_NOOP("SetupEngine", "Java and Kotlin, by JetBrains"), "text-x-java", "development", "", ""},
    {"com.jetbrains.PyCharm-Community", "PyCharm Community", QT_TRANSLATE_NOOP("SetupEngine", "Python, by JetBrains"), "text-x-python", "development", "", ""},
    {"com.google.AndroidStudio", "Android Studio", QT_TRANSLATE_NOOP("SetupEngine", "Android apps, with Google's tools"), "smartphone", "development", "", ""},
    {"io.github.shiftey.Desktop", "GitHub Desktop", QT_TRANSLATE_NOOP("SetupEngine", "Git and GitHub without the command line"), "vcs-normal", "development", "", ""},
    {"org.gnome.meld", "Meld", QT_TRANSLATE_NOOP("SetupEngine", "Compare and merge files and folders"), "document-compare", "development", "", ""},
    {"io.dbeaver.DBeaverCommunity", "DBeaver Community", QT_TRANSLATE_NOOP("SetupEngine", "Every database in one app"), "server-database", "development", "", ""},
    {"com.getpostman.Postman", "Postman", QT_TRANSLATE_NOOP("SetupEngine", "Try and test web APIs"), "network-server", "development", "", ""},
    {"io.podman_desktop.PodmanDesktop", "Podman Desktop", QT_TRANSLATE_NOOP("SetupEngine", "Containers, images and pods, in windows"), "virtual-desktops", "development", "", ""},
    {"com.ranfdev.DistroShelf", "DistroShelf", QT_TRANSLATE_NOOP("SetupEngine", "Your Distrobox containers: make, open, upgrade and remove them"), "utilities-terminal-symbolic", "containers", "", ""},
    {"org.virt_manager.virt-manager", "Virtual Machine Manager", QT_TRANSLATE_NOOP("SetupEngine", "Virtual machines with QEMU and KVM (virt-manager)"), "computer", "machines", "", ""},
    // ── AI ──
    {"com.jeffser.Alpaca", "Alpaca", QT_TRANSLATE_NOOP("SetupEngine", "Chat with AI models that run on this computer (Ollama)"), "dialog-messages", "ai", "", ""},
    {"io.gpt4all.gpt4all", "GPT4All", QT_TRANSLATE_NOOP("SetupEngine", "AI chat that runs here, and talks with your documents"), "dialog-messages", "ai", "", ""},
    {"io.github.qwersyk.Newelle", "Newelle", QT_TRANSLATE_NOOP("SetupEngine", "An AI assistant for your desktop, local models or online ones"), "help-hint", "ai", "", ""},
    {"net.mkiol.SpeechNote", "Speech Note", QT_TRANSLATE_NOOP("SetupEngine", "Speech to text, text to speech and translation, offline"), "audio-input-microphone", "ai", "", ""},
    {"org.upscayl.Upscayl", "Upscayl", QT_TRANSLATE_NOOP("SetupEngine", "Enlarge photos and pictures with AI"), "image-x-generic", "ai", "", ""},
    // ── Office ──
    {"org.libreoffice.LibreOffice", "LibreOffice", QT_TRANSLATE_NOOP("SetupEngine", "Documents, spreadsheets and presentations; opens Microsoft Office files"), "x-office-document", "office", "", ""},
    {"org.onlyoffice.desktopeditors", "ONLYOFFICE", QT_TRANSLATE_NOOP("SetupEngine", "Office files that look as they do in Microsoft Office"), "x-office-spreadsheet", "office", "", ""},
    {"org.mozilla.Thunderbird", "Thunderbird", QT_TRANSLATE_NOOP("SetupEngine", "Email, calendars and contacts"), "mail-client", "office", "", ""},
    {"org.kde.okular", "Okular", QT_TRANSLATE_NOOP("SetupEngine", "PDFs and e-books: read, fill in, sign and annotate"), "application-pdf", "office", "", ""},
    {"md.obsidian.Obsidian", "Obsidian", QT_TRANSLATE_NOOP("SetupEngine", "Notes that link to each other, in plain files"), "accessories-text-editor", "office", "", ""},
    {"net.cozic.joplin_desktop", "Joplin", QT_TRANSLATE_NOOP("SetupEngine", "Notes and to-do lists, synced the way you choose"), "accessories-text-editor", "office", "", ""},
    {"com.github.xournalpp.xournalpp", "Xournal++", QT_TRANSLATE_NOOP("SetupEngine", "Handwritten notes and drawing on PDFs, with a pen"), "draw-freehand", "office", "", ""},
    {"org.zotero.Zotero", "Zotero", QT_TRANSLATE_NOOP("SetupEngine", "Collect, cite and share your sources"), "bookmarks", "office", "", ""},
    {"com.calibre_ebook.calibre", "calibre", QT_TRANSLATE_NOOP("SetupEngine", "Your e-book library, and e-readers"), "accessories-dictionary", "office", "", ""},
    // ── Kids ──
    {"org.kde.gcompris", "GCompris", QT_TRANSLATE_NOOP("SetupEngine", "More than 100 learning games for children aged 2 to 10"), "applications-education", "kids", "", ""},
    {"org.tuxpaint.Tuxpaint", "Tux Paint", QT_TRANSLATE_NOOP("SetupEngine", "Drawing for children, with sounds and stamps"), "applications-graphics", "kids", "", ""},
    {"org.learningequality.Kolibri", "Kolibri", QT_TRANSLATE_NOOP("SetupEngine", "Free school lessons and books, offline"), "applications-education", "kids", "", ""},
    {"org.kde.ktuberling", "KTuberling", QT_TRANSLATE_NOOP("SetupEngine", "Dress up a potato: a game for small children"), "applications-games", "kids", "", ""},
    {"net.supertuxkart.SuperTuxKart", "SuperTuxKart", QT_TRANSLATE_NOOP("SetupEngine", "Kart racing for the whole family"), "applications-games", "kids", "", ""},
    {"org.luanti.luanti", "Luanti", QT_TRANSLATE_NOOP("SetupEngine", "Build worlds of blocks, alone or together (formerly Minetest)"), "applications-games", "kids", "", ""},
    // ── Maintenance: backups, readings, keeping apps and firmware tidy ──
    {"org.gnome.World.PikaBackup", "Pika Backup", QT_TRANSLATE_NOOP("SetupEngine", "Backups of your files to a drive or a server, on a schedule"), "drive-harddisk-symbolic", "maintenance", "", ""},
    {"io.missioncenter.MissionCenter", "Mission Center", QT_TRANSLATE_NOOP("SetupEngine", "The processor, memory, disks, network and graphics, live"), "speedometer", "maintenance", "", ""},
    {"io.github.flattool.Warehouse", "Warehouse", QT_TRANSLATE_NOOP("SetupEngine", "Flatpak apps: their versions, leftovers and data"), "package-x-generic", "maintenance", "", ""},
    {"com.github.tchx84.Flatseal", "Flatseal", QT_TRANSLATE_NOOP("SetupEngine", "What each Flatpak app may reach: files, devices, the network"), "security-medium", "maintenance", "", ""},
    {"org.kde.filelight", "Filelight", QT_TRANSLATE_NOOP("SetupEngine", "What fills your disk, as rings to click through"), "filelight", "maintenance", "kde", ""},
    {"org.gnome.baobab", "Disk Usage Analyzer", QT_TRANSLATE_NOOP("SetupEngine", "What fills your disk, folder by folder"), "drive-harddisk-symbolic", "maintenance", "cosmic", ""},
    {"org.gnome.Firmware", "Firmware", QT_TRANSLATE_NOOP("SetupEngine", "Firmware updates for this computer's devices (fwupd)"), "application-x-firmware", "maintenance", "", ""},
    {"io.github.thetumultuousunicornofdarkness.cpu-x", "CPU-X", QT_TRANSLATE_NOOP("SetupEngine", "What's inside: the processor, memory, graphics and board"), "cpu", "maintenance", "", ""},
    {"hu.irl.cameractrls", "Cameractrls", QT_TRANSLATE_NOOP("SetupEngine", "The camera's brightness, focus and exposure"), "camera-web", "maintenance", "", "camera"},
    {"org.openrgb.OpenRGB", "OpenRGB", QT_TRANSLATE_NOOP("SetupEngine", "The RGB lights of keyboards, mice, fans and memory"), "brightness-high", "maintenance", "", "rgb"},
};

// The hardware that makes a maintenance tool a suggestion here: why, in a few words, or "".
QString hardwareReason(const QString &needs)
{
    if (needs == QLatin1String("camera")) {
        const QStringList cams = QDir(QStringLiteral("/sys/class/video4linux")).entryList({QStringLiteral("video*")}, QDir::AllEntries | QDir::System);
        return cams.isEmpty() ? QString() : QCoreApplication::translate("SetupEngine", "This computer has a camera");
    }
    if (needs == QLatin1String("rgb")) {
        // USB devices from makers of RGB-lit parts (Corsair, Razer, SteelSeries, ASUS, NZXT, Cooler
        // Master, ROCCAT, HyperX, MSI, ITE's lighting controllers on boards, Asetek), and desktop
        // boards whose makers fit RGB headers.
        static const QStringList vendors{QStringLiteral("1b1c"), QStringLiteral("1532"), QStringLiteral("1038"), QStringLiteral("0b05"),
                                         QStringLiteral("1e71"), QStringLiteral("2516"), QStringLiteral("1e7d"), QStringLiteral("0951"),
                                         QStringLiteral("03f0"), QStringLiteral("1462"), QStringLiteral("048d"), QStringLiteral("2433")};
        QDirIterator it(QStringLiteral("/sys/bus/usb/devices"), QDir::Dirs | QDir::NoDotAndDotDot);
        while (it.hasNext()) {
            QFile f(it.next() + QStringLiteral("/idVendor"));
            if (f.open(QIODevice::ReadOnly) && vendors.contains(QString::fromLatin1(f.readAll()).trimmed().toLower()))
                return QCoreApplication::translate("SetupEngine", "RGB-lit devices are connected");
        }
        const auto dmi = [](const char *name) {
            QFile f(QStringLiteral("/sys/class/dmi/id/") + QLatin1String(name));
            return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()).trimmed() : QString();
        };
        const QString board = dmi("board_vendor").toLower();
        const int chassis = dmi("chassis_type").toInt();   // 3–7: desktops and towers
        if (chassis >= 3 && chassis <= 7
            && (board.contains(QLatin1String("asus")) || board.contains(QLatin1String("micro-star")) || board.contains(QLatin1String("gigabyte"))
                || board.contains(QLatin1String("asrock")) || board.contains(QLatin1String("nzxt"))))
            return QCoreApplication::translate("SetupEngine", "Its board can light RGB parts");
        return {};
    }
    return {};
}

// Ready-made containers: Arch Linux (rolling, so the newest tools; pacman's package names), with
// the tools for one kind of work, installed by Distrobox the first time the container opens.
struct Template {
    const char *id, *title, *detail, *icon, *packages;
};
const Template kTemplates[] = {
    {"python-data", QT_TRANSLATE_NOOP("SetupEngine", "Python and data"),
     QT_TRANSLATE_NOOP("SetupEngine", "Python, uv, NumPy, pandas, Matplotlib, SciPy, scikit-learn, JupyterLab"), "text-x-python",
     "python python-pip uv python-numpy python-pandas python-matplotlib python-scipy python-scikit-learn jupyterlab"},
    {"web", QT_TRANSLATE_NOOP("SetupEngine", "Web"), QT_TRANSLATE_NOOP("SetupEngine", "Node.js, npm, pnpm, Yarn"), "text-html", "nodejs npm pnpm yarn git"},
    {"cpp", QT_TRANSLATE_NOOP("SetupEngine", "C and C++"), QT_TRANSLATE_NOOP("SetupEngine", "GCC, Clang, CMake, Meson, Ninja, GDB, LLDB, Valgrind"),
     "text-x-c++src", "base-devel gcc clang cmake meson ninja gdb lldb valgrind pkgconf git"},
    {"rust", QT_TRANSLATE_NOOP("SetupEngine", "Rust"), QT_TRANSLATE_NOOP("SetupEngine", "rustup (stable Rust and Cargo), the C tools crates need"),
     "text-rust", "rustup base-devel git"},
    {"go", QT_TRANSLATE_NOOP("SetupEngine", "Go"), QT_TRANSLATE_NOOP("SetupEngine", "Go, gopls, Delve"), "text-x-go", "go gopls delve git"},
    {"java", QT_TRANSLATE_NOOP("SetupEngine", "Java"), QT_TRANSLATE_NOOP("SetupEngine", "OpenJDK, Maven, Gradle"), "text-x-java",
     "jdk-openjdk maven gradle git"},
};
const QString kArch = QStringLiteral("docker.io/library/archlinux:latest");

const Template *findTemplate(const QString &id)
{
    const auto *t = std::find_if(std::begin(kTemplates), std::end(kTemplates), [&](const Template &x) { return id == QLatin1String(x.id); });
    return t == std::end(kTemplates) ? nullptr : t;
}

QString autostartFile()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/io.github.asimaos.SetupAsima.desktop");
}

// Why a program failed, from its output: the last line that says so (colours taken out), or its last line.
QString lastError(const QString &log)
{
    QFile f(log);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    static const QRegularExpression ansi(QStringLiteral("\\x1b\\[[0-9;?]*[A-Za-z]"));
    static const QRegularExpression bad(QStringLiteral("error|failed|denied|cannot|can't|unable|not found|no space"),
                                        QRegularExpression::CaseInsensitiveOption);
    QStringList lines;
    for (const QString &l : QString::fromUtf8(f.readAll()).split(QRegularExpression(QStringLiteral("[\r\n]")), Qt::SkipEmptyParts)) {
        const QString t = QString(l).remove(ansi).trimmed();
        if (!t.isEmpty())
            lines << t;
    }
    for (qsizetype i = lines.size() - 1; i >= 0; --i)
        if (bad.match(lines.at(i)).hasMatch())
            return lines.at(i).left(220);
    return lines.isEmpty() ? QString() : lines.last().left(220);
}

} // namespace

SetupEngine::SetupEngine(bool demo, AppCenterEngine *software, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
    , m_software(software)
{
    if (m_demo) {
        m_demoInstalled = {QStringLiteral("io.missioncenter.MissionCenter"), QStringLiteral("org.libreoffice.LibreOffice")};
        m_containers = {QStringLiteral("python-data")};
        m_devicePacks = {
            item({{"id", "asus"}, {"title", tr("ASUS laptops and ROG handhelds")},
                  {"summary", tr("Fan curves, power profiles and keyboard controls (ROG Control Center).")},
                  {"size", 4200000.0}, {"detected", true}, {"device", "ASUSTeK COMPUTER INC."},
                  {"installed", false}, {"available", true}}),
            item({{"id", "printing"}, {"title", tr("Printers and scanners")},
                  {"summary", tr("Drivers and tools for USB and network printers and scanners.")},
                  {"size", 86000000.0}, {"detected", false}, {"device", ""},
                  {"installed", false}, {"available", true}}),
        };
    } else {
        readContainers();
        readDevicePacks();
    }
    // An app from Flathub installed, a set-up done: the pages show it.
    connect(m_software, &AppCenterEngine::jobFinished, this, [this] { refresh(); });
}

QString SetupEngine::desktop() const
{
    return Desktop::id();
}

bool SetupEngine::installed(const QString &id) const
{
    if (m_demo)
        return m_demoInstalled.contains(id);
    return QDir(QStringLiteral("/var/lib/flatpak/app/") + id).exists()
           || QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/flatpak/app/") + id).exists();
}

QVariantList SetupEngine::apps() const
{
    QVariantList out;
    const QString here = desktop();
    for (const App &a : kApps) {
        if (*a.desktop && here != QLatin1String(a.desktop))
            continue;
        // A maintenance tool for hardware this computer has (or every one in the sample computer).
        const QString needs = QString::fromLatin1(a.needs);
        const QString reason = needs.isEmpty() ? QString()
                               : m_demo        ? (needs == QLatin1String("camera") ? tr("This computer has a camera") : tr("RGB-lit devices are connected"))
                                               : hardwareReason(needs);
        out << item({{"id", QString::fromLatin1(a.id)}, {"name", QString::fromLatin1(a.name)}, {"summary", tr(a.summary)},
                     {"icon", QString::fromLatin1(a.icon)}, {"page", QString::fromLatin1(a.page)}, {"installed", installed(QString::fromLatin1(a.id))},
                     {"needs", needs}, {"reason", reason}});
    }
    return out;
}

QVariantList SetupEngine::templates() const
{
    QVariantList out;
    for (const Template &t : kTemplates) {
        const QString id = QString::fromLatin1(t.id);
        const QRegularExpression mine(QStringLiteral("^%1(-[0-9]+)?$").arg(QRegularExpression::escape(id)));
        QStringList made;
        for (const QString &c : m_containers)
            if (mine.match(c).hasMatch())
                made << c;
        out << item({{"id", id}, {"title", tr(t.title)}, {"detail", tr(t.detail)}, {"icon", QString::fromLatin1(t.icon)},
                     {"containers", made}, {"making", m_making.value(id)}, {"error", m_errors.value(id)}});
    }
    return out;
}

bool SetupEngine::containersReady() const
{
    return m_demo || (!QStandardPaths::findExecutable(QStringLiteral("distrobox")).isEmpty()
                      && !QStandardPaths::findExecutable(QStringLiteral("podman")).isEmpty());
}

bool SetupEngine::hubInstalled() const
{
    return installed(QStringLiteral("io.github.asimaos.Hub"));
}

bool SetupEngine::showAtSignIn() const
{
    if (m_demo)
        return m_demoShow;
    QFile f(autostartFile());
    return !(f.open(QIODevice::ReadOnly) && f.readAll().contains("Hidden=true"));
}

void SetupEngine::setShowAtSignIn(bool on)
{
    if (on == showAtSignIn())
        return;
    if (m_demo) {
        m_demoShow = on;
    } else if (on) {
        QFile::remove(autostartFile());
    } else {
        // The person's own copy of the autostart file, hidden: the system's stays as it is.
        QDir().mkpath(QFileInfo(autostartFile()).absolutePath());
        QFile f(autostartFile());
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return emit toast(tr("That couldn't be saved."), QStringLiteral("error"));
        f.write("[Desktop Entry]\nType=Application\nName=Asima Setup\nExec=asimaos-setup-asima --autostart\nHidden=true\n");
    }
    emit changed();
    emit toast(on ? tr("Asima Setup opens at sign-in again.") : tr("Asima Setup won't open at sign-in. It's in the app menu whenever you need it."),
               QStringLiteral("ok"));
}

void SetupEngine::getApp(const QString &id)
{
    const auto *a = std::find_if(std::begin(kApps), std::end(kApps), [&](const App &x) { return id == QLatin1String(x.id); });
    if (a == std::end(kApps))
        return;
    if (m_demo) {
        m_demoInstalled.insert(id);
        emit changed();
        return emit toast(tr("%1 is installed.").arg(QString::fromLatin1(a->name)), QStringLiteral("ok"));
    }
    m_software->install(item({{"kind", QStringLiteral("flatpak")}, {"id", id}, {"name", QString::fromLatin1(a->name)}}));
}

void SetupEngine::openApp(const QString &id)
{
    if (m_demo || !QProcess::startDetached(QStringLiteral("flatpak"), {QStringLiteral("run"), id}))
        emit toast(tr("Opens the app."), QStringLiteral("info"));
}

void SetupEngine::getHub()
{
    if (hubInstalled())
        return openHub();
    if (m_demo)
        return emit toast(tr("Getting Asima Hub…"), QStringLiteral("info"));
    m_software->getAsimaHub();
    emit toast(tr("Getting Asima Hub…"), QStringLiteral("info"));
}

void SetupEngine::openHub()
{
    if (m_demo || !QProcess::startDetached(QStringLiteral("flatpak"), {QStringLiteral("run"), QStringLiteral("io.github.asimaos.Hub")}))
        emit toast(tr("Opens Asima Hub."), QStringLiteral("info"));
}

void SetupEngine::readContainers()
{
    m_containers = Util::run(QStringLiteral("podman"), {QStringLiteral("ps"), QStringLiteral("-a"), QStringLiteral("--format"), QStringLiteral("{{.Names}}")}, 15000)
                       .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (QString &n : m_containers)
        n = n.trimmed();
}

QString SetupEngine::freeName(const QString &base) const
{
    QString name = base;
    for (int n = 2; m_containers.contains(name); ++n)
        name = base + QLatin1Char('-') + QString::number(n);
    return name;
}

void SetupEngine::createContainer(const QString &templateId)
{
    const Template *t = findTemplate(templateId);
    if (!t)
        return;
    if (m_making.contains(templateId))
        return emit toast(tr("It's being made already."), QStringLiteral("info"));
    const QString name = freeName(templateId);
    if (m_demo) {
        m_containers << name;
        emit changed();
        return emit toast(tr("\"%1\" is ready. Its tools are installed the first time you open it.").arg(name), QStringLiteral("ok"));
    }
    if (!containersReady())
        return emit toast(tr("Distrobox or Podman is missing from this system."), QStringLiteral("error"));
    m_making.insert(templateId, name);
    m_errors.remove(templateId);
    emit changed();
    // Its output is kept, so a failure can say why (and the whole story is in the file).
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/containers");
    QDir().mkpath(dir);
    const QString log = dir + QLatin1Char('/') + name + QStringLiteral(".log");
    auto *p = new QProcess(this);
    p->setProcessChannelMode(QProcess::MergedChannels);
    p->setStandardOutputFile(log);
    p->setStandardInputFile(QProcess::nullDevice());
    const auto ended = [this, p, templateId, name, log](bool ok) {
        p->deleteLater();
        m_making.remove(templateId);
        readContainers();
        if (ok) {
            emit toast(tr("\"%1\" is ready. Its tools are installed the first time you open it.").arg(name), QStringLiteral("ok"));
        } else {
            const QString why = lastError(log);
            m_errors.insert(templateId, why.isEmpty() ? tr("Distrobox stopped without saying why (%1).").arg(log) : why);
            emit toast(tr("\"%1\" couldn't be made: %2").arg(name, m_errors.value(templateId)), QStringLiteral("error"));
        }
        emit changed();
    };
    connect(p, &QProcess::finished, this, [ended](int code, QProcess::ExitStatus status) { ended(status == QProcess::NormalExit && code == 0); });
    connect(p, &QProcess::errorOccurred, this, [ended](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            ended(false);
    });
    p->start(QStringLiteral("distrobox"), {QStringLiteral("create"), QStringLiteral("--yes"), QStringLiteral("--name"), name, QStringLiteral("--image"), kArch,
                                           QStringLiteral("--additional-packages"), QString::fromLatin1(t->packages)});
    emit toast(tr("Making \"%1\"… the first container downloads Arch Linux once (about 150 MB).").arg(name), QStringLiteral("info"));
}

void SetupEngine::openContainer(const QString &name)
{
    if (m_demo || !Desktop::openTerminal({QStringLiteral("distrobox"), QStringLiteral("enter"), name}, true))
        emit toast(tr("Opens a terminal inside \"%1\".").arg(name), QStringLiteral("info"));
}

void SetupEngine::openSettings(const QString &area)
{
    if (m_demo || !Desktop::openSettings(area))
        emit toast(tr("Opens the desktop's settings."), QStringLiteral("info"));
}

void SetupEngine::openManager(const QString &page)
{
    if (m_demo || !QProcess::startDetached(QStringLiteral("asimaos-manager"), {QStringLiteral("--page"), page}))
        emit toast(tr("Opens Asima OS Manager."), QStringLiteral("info"));
}

void SetupEngine::openAppCenter(const QString &page)
{
    if (m_demo || !QProcess::startDetached(QStringLiteral("asimaos-appcenter"), {QStringLiteral("--page"), page}))
        emit toast(tr("Opens Asima App Center."), QStringLiteral("info"));
}

void SetupEngine::readDevicePacks()
{
    if (m_demo)
        return;
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("io.github.asimaos.Maintenance1"),
                                                    QStringLiteral("/io/github/asimaos/Maintenance1"),
                                                    QStringLiteral("io.github.asimaos.Maintenance1"),
                                                    QStringLiteral("DevicePacks"));
    const QDBusMessage r = QDBusConnection::systemBus().call(m, QDBus::Block, 5000);
    QVariantList out;
    if (r.type() == QDBusMessage::ReplyMessage) {
        const QJsonObject o = QJsonDocument::fromJson(r.arguments().value(0).toString().toUtf8()).object();
        for (const QJsonValue &v : o.value(QStringLiteral("packs")).toArray()) {
            const QJsonObject p = v.toObject();
            out << item({{"id", p.value("id").toString()}, {"title", p.value("title").toString()},
                         {"summary", p.value("summary").toString()}, {"size", p.value("size").toDouble()},
                         {"detected", p.value("detected").toBool()}, {"device", p.value("device").toString()},
                         {"installed", p.value("installed").toBool()}, {"available", p.value("available").toBool()}});
        }
    }
    m_devicePacks = out;
}

QString SetupEngine::devicePackTitle(const QString &id) const
{
    for (const QVariant &v : m_devicePacks)
        if (v.toMap().value("id").toString() == id)
            return v.toMap().value("title").toString();
    return id;
}

void SetupEngine::installDevicePack(const QString &id)
{
    if (m_demo) {
        for (QVariant &v : m_devicePacks) {
            QVariantMap p = v.toMap();
            if (p.value("id").toString() == id) {
                p.insert("installed", true);
                v = p;
            }
        }
        emit changed();
        return emit toast(tr("%1 is added.").arg(devicePackTitle(id)), QStringLiteral("ok"));
    }
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("io.github.asimaos.Maintenance1"),
                                                    QStringLiteral("/io/github/asimaos/Maintenance1"),
                                                    QStringLiteral("io.github.asimaos.Maintenance1"),
                                                    QStringLiteral("InstallDevicePack"));
    m << id;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 120000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, id](QDBusPendingCallWatcher *w) {
        const QDBusMessage r = w->reply();
        w->deleteLater();
        readDevicePacks();
        emit changed();
        if (r.type() == QDBusMessage::ErrorMessage)
            emit toast(tr("%1 couldn't be added: %2").arg(devicePackTitle(id), r.errorMessage()), QStringLiteral("error"));
        else
            emit toast(tr("%1 is added.").arg(devicePackTitle(id)), QStringLiteral("ok"));
    });
    emit toast(tr("Adding %1…").arg(devicePackTitle(id)), QStringLiteral("info"));
}

void SetupEngine::removeDevicePack(const QString &id)
{
    if (m_demo) {
        for (QVariant &v : m_devicePacks) {
            QVariantMap p = v.toMap();
            if (p.value("id").toString() == id) {
                p.insert("installed", false);
                v = p;
            }
        }
        emit changed();
        return emit toast(tr("%1 is removed.").arg(devicePackTitle(id)), QStringLiteral("ok"));
    }
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("io.github.asimaos.Maintenance1"),
                                                    QStringLiteral("/io/github/asimaos/Maintenance1"),
                                                    QStringLiteral("io.github.asimaos.Maintenance1"),
                                                    QStringLiteral("RemoveDevicePack"));
    m << id;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 120000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, id](QDBusPendingCallWatcher *w) {
        const QDBusMessage r = w->reply();
        w->deleteLater();
        readDevicePacks();
        emit changed();
        if (r.type() == QDBusMessage::ErrorMessage)
            emit toast(tr("%1 couldn't be removed: %2").arg(devicePackTitle(id), r.errorMessage()), QStringLiteral("error"));
        else
            emit toast(tr("%1 is removed.").arg(devicePackTitle(id)), QStringLiteral("ok"));
    });
}

void SetupEngine::refresh()
{
    if (!m_demo) {
        readContainers();
        readDevicePacks();
    }
    emit changed();
}

void SetupEngine::notify(const QString &title, const QString &message, bool ok)
{
    if (m_demo)
        return;
    QDBusMessage m = QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("/org/freedesktop/Notifications"),
                                                    QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
    m << QStringLiteral("Asima Setup") << uint(0) << QStringLiteral("io.github.asimaos.SetupAsima") << title << message << QStringList{}
      << QVariantMap{{QStringLiteral("desktop-entry"), QStringLiteral("io.github.asimaos.SetupAsima")}, {QStringLiteral("urgency"), QVariant::fromValue(uchar(ok ? 1 : 2))}}
      << int(-1);
    QDBusConnection::sessionBus().call(m, QDBus::NoBlock);
}

bool SetupEngine::welcomeHere()
{
    QFile cmdline(QStringLiteral("/proc/cmdline"));
    if (cmdline.open(QIODevice::ReadOnly) && cmdline.readAll().split(' ').contains("asimaos.live"))
        return false;   // the live USB opens its own welcome
    if (::getuid() < 1000 || qEnvironmentVariable("USER") == QLatin1String("asimaos-setup"))
        return false;   // a system account, the first start's set-up
    const QString session = (qEnvironmentVariable("XDG_SESSION_DESKTOP") + QLatin1Char(' ') + qEnvironmentVariable("DESKTOP_SESSION")).toLower();
    if (session.contains(QLatin1String("gamescope")) || session.contains(QLatin1String("game-mode")))
        return false;   // game mode
    return Desktop::kind() != Desktop::Kind::Other;
}
