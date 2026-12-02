#include "setupengine.h"
#include "sysinfo.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusReply>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QThread>
#include <QTimeZone>

#include <algorithm>

namespace {

QVariantMap item(std::initializer_list<std::pair<QString, QVariant>> values)
{
    QVariantMap m;
    for (const auto &[k, v] : values)
        m.insert(k, v);
    return m;
}

QString readTrimmed(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

// Keyboard and time zone where a language's country alone doesn't say (several layouts or time
// zones in the country, or a layout people there prefer); every other language takes its country's.
struct LanguageDefaults { const char *id, *keyboard, *timezone; };
const LanguageDefaults kLanguageDefaults[] = {
    {"en_US.UTF-8", "us", "America/New_York"},  {"en_GB.UTF-8", "gb", "Europe/London"},
    {"en_IN.UTF-8", "in:eng", "Asia/Kolkata"},  {"en_AU.UTF-8", "us", "Australia/Sydney"},
    {"en_CA.UTF-8", "us", "America/Toronto"},   {"fr_CA.UTF-8", "ca", "America/Toronto"},
    {"bn_BD.UTF-8", "bd", "Asia/Dhaka"},        {"bn_IN.UTF-8", "in:eng", "Asia/Kolkata"},
    {"hi_IN.UTF-8", "in:eng", "Asia/Kolkata"},  {"mr_IN.UTF-8", "in:eng", "Asia/Kolkata"},
    {"ta_IN.UTF-8", "in:eng", "Asia/Kolkata"},  {"te_IN.UTF-8", "in:eng", "Asia/Kolkata"},
    {"gu_IN.UTF-8", "in:eng", "Asia/Kolkata"},  {"kn_IN.UTF-8", "in:eng", "Asia/Kolkata"},
    {"ml_IN.UTF-8", "in:eng", "Asia/Kolkata"},  {"pa_IN.UTF-8", "in:eng", "Asia/Kolkata"},
    {"ur_PK.UTF-8", "us", "Asia/Karachi"},      {"ne_NP.UTF-8", "us", "Asia/Kathmandu"},
    {"ar_SA.UTF-8", "ara", "Asia/Riyadh"},      {"es_MX.UTF-8", "latam", "America/Mexico_City"},
    {"nl_NL.UTF-8", "us", "Europe/Amsterdam"},  {"pt_BR.UTF-8", "br", "America/Sao_Paulo"},
    {"ru_RU.UTF-8", "ru", "Europe/Moscow"},     {"uk_UA.UTF-8", "ua", "Europe/Kyiv"},
    {"kk_KZ.UTF-8", "kz", "Asia/Almaty"},       {"id_ID.UTF-8", "us", "Asia/Jakarta"},
    {"vi_VN.UTF-8", "us", "Asia/Ho_Chi_Minh"},  {"th_TH.UTF-8", "us", "Asia/Bangkok"},
    {"zh_CN.UTF-8", "us", "Asia/Shanghai"},     {"zh_TW.UTF-8", "us", "Asia/Taipei"},
    {"zh_HK.UTF-8", "us", "Asia/Hong_Kong"},    {"es_US.UTF-8", "us", "America/New_York"},
};

// Layouts with a variant people often want; every other layout comes from XKB's list.
struct Keyboard { const char *id, *title; };
const Keyboard kKeyboards[] = {
    {"us", "English (US)"}, {"gb", "English (UK)"}, {"in:eng", "English (India, with rupee)"},
    {"bd", "Bangla"}, {"bd:probhat", "Bangla (Probhat)"}, {"in:ben", "Bangla (India)"},
    {"in:bolnagri", "Hindi (Bolnagri)"}, {"in:hin-wx", "Hindi (Wx)"}, {"in:tam", "Tamil (InScript)"},
    {"in:tel", "Telugu"}, {"ara", "Arabic"}, {"de", "German"}, {"ch", "German (Switzerland)"},
    {"es", "Spanish"}, {"latam", "Spanish (Latin America)"}, {"fr", "French"}, {"it", "Italian"},
    {"nl", "Dutch"}, {"pl", "Polish"}, {"br", "Portuguese (Brazil)"}, {"pt", "Portuguese"},
    {"ru", "Russian"}, {"ua", "Ukrainian"}, {"se", "Swedish"}, {"no", "Norwegian"}, {"dk", "Danish"},
    {"fi", "Finnish"}, {"tr", "Turkish"}, {"cz", "Czech"}, {"hu", "Hungarian"}, {"jp", "Japanese"},
    {"kr", "Korean"},
};

} // namespace

SetupEngine::SetupEngine(bool demo, QObject *parent)
    : QObject(parent)
    , m_demo(demo)
{
    loadLists();
    m_system = {{"deviceType", demo ? QStringLiteral("laptop") : SysInfo::deviceType().value("type").toString()}};
    // Shown first: US English, its keyboard and UTC; the time zone follows the language chosen.
    m_defaults = item({{"language", "en_US.UTF-8"}, {"keyboard", "us"}, {"timezone", "UTC"}});
    for (const QString &db : {QStringLiteral("passwd"), QStringLiteral("group")})
        for (const QString &line : readTrimmed(QStringLiteral("/etc/") + db).split(QLatin1Char('\n'), Qt::SkipEmptyParts))
            m_systemNames.insert(line.section(QLatin1Char(':'), 0, 0));
    m_systemNames.insert(QStringLiteral("root"));
    m_progress = item({{"state", "idle"}});
}

void SetupEngine::setProgress(const QString &state, const QString &step, const QString &message)
{
    m_progress = item({{"state", state}, {"step", step}, {"message", message}});
    emit progressChanged();
}

// ───────────────────────────────────────────────────────────────────────── account

QString SetupEngine::usernameProblem(const QString &name) const
{
    static const QRegularExpression valid(QStringLiteral("^[a-z_][a-z0-9_-]{0,31}$"));
    if (name.isEmpty())
        return tr("Choose a username.");
    if (!valid.match(name).hasMatch())
        return name.front().isDigit() || name.front() == QLatin1Char('-')
                   ? tr("A username starts with a letter.")
                   : tr("Use lowercase letters, digits, - and _ (at most 32).");
    if (m_systemNames.contains(name))
        return tr("“%1” is used by the system. Choose another username.").arg(name);
    return {};
}

QString SetupEngine::hostnameProblem(const QString &name) const
{
    static const QRegularExpression valid(QStringLiteral("^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?$"));
    if (name.isEmpty())
        return tr("Choose a computer name.");
    if (!valid.match(name).hasMatch())
        return tr("Use lowercase letters, digits and -, not at the start or end.");
    return {};
}

// "Asha Roy" → "asha", "José Núñez" → "jose". Scripts without a Latin spelling give "user".
QString SetupEngine::suggestUsername(const QString &fullName) const
{
    const QString first = fullName.trimmed().section(QLatin1Char(' '), 0, 0, QString::SectionSkipEmpty);
    QString name;
    for (const QChar c : first.normalized(QString::NormalizationForm_KD).toLower()) {
        if ((c >= QLatin1Char('a') && c <= QLatin1Char('z')) || (c >= QLatin1Char('0') && c <= QLatin1Char('9'))
            || c == QLatin1Char('_') || c == QLatin1Char('-'))
            name.append(c);
    }
    while (!name.isEmpty() && !(name.front() >= QLatin1Char('a') && name.front() <= QLatin1Char('z')))
        name.remove(0, 1);
    name.truncate(24);
    if (name.isEmpty() || m_systemNames.contains(name))
        name = QStringLiteral("user");
    return name;
}

// "asha" on a laptop → "asha-laptop".
QString SetupEngine::suggestHostname(const QString &username) const
{
    const QString kind = m_system.value("deviceType").toString();
    const QString base = username.isEmpty() ? QStringLiteral("asimaos") : username;
    return QStringLiteral("%1-%2").arg(base, kind.isEmpty() ? QStringLiteral("pc") : kind).left(63);
}


// ───────────────────────────────────────────────────────────────────────── lists

// glibc names a locale whose only character set is UTF-8 without ".UTF-8" ("en_IN", "sr_RS@latin")
// and others with it ("de_DE.UTF-8"): the list keeps glibc's own names, which are those of the
// compiled locales, and compares them without it.
static bool sameLocale(const QString &a, const QString &b)
{
    return QString(a).remove(QStringLiteral(".UTF-8")) == QString(b).remove(QStringLiteral(".UTF-8"));
}

// "de_AT.UTF-8" → its QLocale ("sr_RS@latin" → Serbian in Latin script).
static QLocale localeOf(const QString &id)
{
    const QString base = id.section(QLatin1Char('.'), 0, 0).section(QLatin1Char('@'), 0, 0);
    const QString modifier = id.section(QLatin1Char('@'), 1);
    QLocale l(base);
    if (modifier == QLatin1String("latin"))
        l = QLocale(l.language(), QLocale::LatinScript, l.territory());
    else if (modifier == QLatin1String("cyrillic"))
        l = QLocale(l.language(), QLocale::CyrillicScript, l.territory());
    return l;
}

static QString capitalized(QString s)
{
    if (!s.isEmpty())
        s[0] = s.at(0).toUpper();
    return s;
}

// A glibc locale's own English names (LC_IDENTIFICATION), for languages Qt doesn't know.
static QPair<QString, QString> glibcNames(const QString &id)
{
    const QString text = readTrimmed(QStringLiteral("/usr/share/i18n/locales/") + QString(id).remove(QStringLiteral(".UTF-8")));
    static const QRegularExpression language(QStringLiteral("^language\\s+\"([^\"]+)\""), QRegularExpression::MultilineOption);
    static const QRegularExpression territory(QStringLiteral("^territory\\s+\"([^\"]+)\""), QRegularExpression::MultilineOption);
    return {language.match(text).captured(1), territory.match(text).captured(1)};
}

void SetupEngine::loadLists()
{
    // Keyboards: the common variants above, then every XKB layout.
    QSet<QString> keyboardIds;
    QVariantList keyboards;
    for (const Keyboard &k : kKeyboards) {
        keyboards.append(item({{"id", k.id}, {"title", k.title}}));
        keyboardIds.insert(QString::fromLatin1(k.id));
    }
    bool inLayouts = false;
    for (const QString &line : readTrimmed(QStringLiteral("/usr/share/X11/xkb/rules/base.lst")).split(QLatin1Char('\n'))) {
        if (line.startsWith(QLatin1Char('!'))) {
            inLayouts = line.trimmed() == QLatin1String("! layout");
            continue;
        }
        const QString id = line.simplified().section(QLatin1Char(' '), 0, 0);
        const QString title = line.simplified().section(QLatin1Char(' '), 1);
        if (inLayouts && !id.isEmpty() && !title.isEmpty() && !keyboardIds.contains(id)) {
            keyboards.append(item({{"id", id}, {"title", title}}));
            keyboardIds.insert(id);
        }
    }
    std::sort(keyboards.begin(), keyboards.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("title").toString().localeAwareCompare(b.toMap().value("title").toString()) < 0;
    });
    m_keyboards = keyboards;

    // Time zones: tzdata's list of places (zone.tab), each with its country, searchable by city,
    // country (in English and in its own language) and the area it covers.
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const auto utcText = [&now](const QByteArray &id) {
        const int offset = QTimeZone(id).offsetFromUtc(now);
        const int minutes = qAbs(offset) / 60;
        return QStringLiteral("UTC%1%2:%3").arg(offset < 0 ? QStringLiteral("−") : QStringLiteral("+"))
            .arg(minutes / 60, 2, 10, QLatin1Char('0')).arg(minutes % 60, 2, 10, QLatin1Char('0'));
    };
    QHash<QString, QString> firstZone;   // country code → its main zone (zone.tab lists it first)
    QHash<QString, int> zonesIn;
    QList<QStringList> rows;
    for (const QString &line : readTrimmed(QStringLiteral("/usr/share/zoneinfo/zone.tab")).split(QLatin1Char('\n'))) {
        const QStringList f = line.split(QLatin1Char('\t'));
        if (line.startsWith(QLatin1Char('#')) || f.size() < 3 || !QTimeZone(f.at(2).toLatin1()).isValid())
            continue;
        rows.append(f);
        if (!firstZone.contains(f.at(0)))
            firstZone.insert(f.at(0), f.at(2));
        zonesIn[f.at(0)]++;
    }
    QVariantList zones;
    for (const QStringList &f : rows) {
        const QString id = f.at(2);
        QString city = id.section(QLatin1Char('/'), -1);
        city.replace(QLatin1Char('_'), QLatin1Char(' '));
        const QLocale::Territory territory = QLocale::codeToTerritory(f.at(0));
        const QString country = territory == QLocale::AnyTerritory ? f.at(0) : QLocale::territoryToString(territory);
        const QString native = QLocale(QLocale::AnyLanguage, territory).nativeTerritoryName();
        const QString area = f.value(3);
        const QString where = zonesIn.value(f.at(0)) > 1 && !area.isEmpty() ? country + QStringLiteral(" · ") + area : country;
        zones.append(item({{"id", id}, {"title", city}, {"subtitle", where + QStringLiteral(" · ") + utcText(id.toLatin1())},
                           {"keywords", QStringList{native, f.at(0), id.section(QLatin1Char('/'), 0, 0)}.join(QLatin1Char(' '))}}));
    }
    if (zones.isEmpty()) {   // no zone.tab: every zone Qt knows
        for (const QByteArray &rawId : QTimeZone::availableTimeZoneIds()) {
            const QString id = QString::fromLatin1(rawId);
            if (!id.contains(QLatin1Char('/')) || id.startsWith(QLatin1String("Etc/")))
                continue;
            QString city = id.section(QLatin1Char('/'), -1);
            city.replace(QLatin1Char('_'), QLatin1Char(' '));
            zones.append(item({{"id", id}, {"title", city}, {"subtitle", id.section(QLatin1Char('/'), 0, -2) + QStringLiteral(" · ") + utcText(rawId)}}));
        }
    }
    std::sort(zones.begin(), zones.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("title").toString().localeAwareCompare(b.toMap().value("title").toString()) < 0;
    });
    m_timezones = {item({{"id", "UTC"}, {"title", "UTC"}, {"subtitle", tr("Coordinated Universal Time")}})};
    m_timezones.append(zones);

    // Languages: every language Linux has (glibc's UTF-8 locales; the system carries them all),
    // named in its own language. A note says where the desktop itself isn't translated yet.
    QStringList ids;
    for (const QString &line : readTrimmed(QStringLiteral("/usr/share/i18n/SUPPORTED")).split(QLatin1Char('\n'))) {
        const QString id = line.section(QLatin1Char(' '), 0, 0);
        if (line.section(QLatin1Char(' '), 1) == QLatin1String("UTF-8") && id.contains(QLatin1Char('_')))
            ids.append(id);
    }
    if (ids.isEmpty())
        for (const LanguageDefaults &d : kLanguageDefaults)
            ids.append(QString::fromLatin1(d.id));
    const bool kdeTranslations = QFileInfo::exists(QStringLiteral("/usr/share/locale/de/LC_MESSAGES/plasmashell.mo"));
    const auto translated = [kdeTranslations](const QString &id) {
        if (!kdeTranslations || id.startsWith(QLatin1String("en_")))
            return true;
        const QString base = id.section(QLatin1Char('.'), 0, 0).section(QLatin1Char('@'), 0, 0);
        const QString mod = id.contains(QLatin1Char('@')) ? QLatin1Char('@') + id.section(QLatin1Char('@'), 1) : QString();
        for (const QString &dir : {base + mod, base.section(QLatin1Char('_'), 0, 0) + mod, base, base.section(QLatin1Char('_'), 0, 0)})
            if (QFileInfo::exists(QStringLiteral("/usr/share/locale/%1/LC_MESSAGES/plasmashell.mo").arg(dir)))
                return true;
        return false;
    };
    QHash<QLocale::Language, int> territoriesOf;
    for (const QString &id : ids)
        territoriesOf[localeOf(id).language()]++;
    QVariantList languages;
    for (const QString &id : ids) {
        const QLocale l = localeOf(id);
        const QString code = id.section(QLatin1Char('_'), 1).section(QLatin1Char('.'), 0, 0).section(QLatin1Char('@'), 0, 0);
        const QLocale::Territory territory = QLocale::codeToTerritory(code);
        QString title, english;
        if (l.language() == QLocale::C || territory == QLocale::AnyTerritory) {
            const auto [language, country] = glibcNames(id);
            english = language.isEmpty() ? id.section(QLatin1Char('.'), 0, 0) : language + QStringLiteral(" (") + country + QLatin1Char(')');
            title = english;
        } else {
            // The language's own name without a country's flavour ("Deutsch", not "Schweizer
            // Hochdeutsch"; CLDR calls even plain English "American English"), then the country.
            const QString name = l.language() == QLocale::English
                ? QStringLiteral("English")
                : capitalized(QLocale(l.language(), l.script(), QLocale::AnyTerritory).nativeLanguageName());
            const QString nativeCountry = l.territory() == territory ? l.nativeTerritoryName() : QLocale::territoryToString(territory);
            const bool several = territoriesOf.value(l.language()) > 1;
            const QString script = id.contains(QLatin1Char('@')) ? QStringLiteral(", ") + QLocale::scriptToString(l.script()) : QString();
            title = name + (several ? QStringLiteral(" (") + nativeCountry + QLatin1Char(')') : QString());
            english = QLocale::languageToString(l.language()) + QStringLiteral(" (") + QLocale::territoryToString(territory) + script + QLatin1Char(')');
        }
        QString keyboard, timezone;
        for (const LanguageDefaults &d : kLanguageDefaults)
            if (sameLocale(id, QString::fromLatin1(d.id))) {
                keyboard = QString::fromLatin1(d.keyboard);
                timezone = QString::fromLatin1(d.timezone);
            }
        const QString country = code.toLower(), language = id.section(QLatin1Char('_'), 0, 0);
        // Otherwise the country's layout (XKB names most after the country), or the language's.
        static const QHash<QString, QString> layoutOfLanguage{{"ar", "ara"}, {"fa", "ir"}, {"he", "il"}, {"el", "gr"}, {"eo", "epo"}};
        if (keyboard.isEmpty())
            keyboard = language == QLatin1String("es") && country != QLatin1String("es") ? QStringLiteral("latam")
                     : keyboardIds.contains(country) && country != QLatin1String("us") ? country
                     : layoutOfLanguage.contains(language) ? layoutOfLanguage.value(language)
                     : keyboardIds.contains(language) ? language : QStringLiteral("us");
        if (timezone.isEmpty())
            timezone = firstZone.value(code, QStringLiteral("UTC"));
        languages.append(item({{"id", id}, {"title", title},
                               {"subtitle", !translated(id) ? tr("%1 · the desktop is in English for now").arg(english)
                                            : english == title ? QString() : english},
                               {"english", english}, {"keyboard", keyboard}, {"timezone", timezone}}));
    }
    std::sort(languages.begin(), languages.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value("english").toString().localeAwareCompare(b.toMap().value("english").toString()) < 0;
    });
    m_languages = languages;
}

QString SetupEngine::localTime(const QString &timezone) const
{
    const QTimeZone tz(timezone.toLatin1());
    return QDateTime::currentDateTime().toTimeZone(tz.isValid() ? tz : QTimeZone::utc()).toString(QStringLiteral("HH:mm"));
}

// ───────────────────────────────────────────────────────────────────────── finishing

void SetupEngine::finish(const QVariantMap &choices)
{
    if (m_progress.value("state").toString() == QLatin1String("working"))
        return;
    if (m_demo) {
        setProgress(QStringLiteral("working"), tr("Making your account"));
        QTimer::singleShot(1500, this, [this] { setProgress(QStringLiteral("done"), QString()); });
        return;
    }
    setProgress(QStringLiteral("working"), tr("Language and keyboard"));
    // The calls wait for each service, so they run off the window's thread; progress comes back.
    QThread *work = QThread::create([this, choices] {
        const auto step = [this](const QString &text) {
            QMetaObject::invokeMethod(this, [this, text] { setProgress(QStringLiteral("working"), text); }, Qt::QueuedConnection);
        };
        const auto fail = [this](const QString &text) {
            QMetaObject::invokeMethod(this, [this, text] { setProgress(QStringLiteral("error"), QString(), text); }, Qt::QueuedConnection);
        };
        QDBusConnection bus = QDBusConnection::systemBus();
        const auto call = [&bus](const QString &service, const QString &path, const QString &iface, const QString &method,
                                 const QVariantList &args) {
            QDBusMessage m = QDBusMessage::createMethodCall(service, path, iface, method);
            m.setArguments(args);
            return bus.call(m, QDBus::Block, 120000);
        };
        const auto failed = [](const QDBusMessage &r) { return r.type() == QDBusMessage::ErrorMessage; };
        // Language, then the keyboard (layout[:variant]; the console follows, convert = true).
        QDBusMessage r = call(QStringLiteral("org.freedesktop.locale1"), QStringLiteral("/org/freedesktop/locale1"), QStringLiteral("org.freedesktop.locale1"),
                              QStringLiteral("SetLocale"), {QStringList{QStringLiteral("LANG=") + choices.value("language").toString()}, false});
        if (failed(r))
            return fail(tr("The language could not be set: %1").arg(r.errorMessage()));
        const QString keyboard = choices.value("keyboard").toString();
        r = call(QStringLiteral("org.freedesktop.locale1"), QStringLiteral("/org/freedesktop/locale1"), QStringLiteral("org.freedesktop.locale1"),
                 QStringLiteral("SetX11Keyboard"), {keyboard.section(QLatin1Char(':'), 0, 0), QString(), keyboard.section(QLatin1Char(':'), 1), QString(), true, false});
        if (failed(r))
            return fail(tr("The keyboard could not be set: %1").arg(r.errorMessage()));
        step(tr("Time zone and computer name"));
        r = call(QStringLiteral("org.freedesktop.timedate1"), QStringLiteral("/org/freedesktop/timedate1"), QStringLiteral("org.freedesktop.timedate1"),
                 QStringLiteral("SetTimezone"), {choices.value("timezone").toString(), false});
        if (failed(r))
            return fail(tr("The time zone could not be set: %1").arg(r.errorMessage()));
        r = call(QStringLiteral("org.freedesktop.hostname1"), QStringLiteral("/org/freedesktop/hostname1"), QStringLiteral("org.freedesktop.hostname1"),
                 QStringLiteral("SetStaticHostname"), {choices.value("hostname").toString(), false});
        if (failed(r))
            return fail(tr("The computer name could not be set: %1").arg(r.errorMessage()));
        // The account, an administrator (AccountsService adds it to wheel), then its password,
        // protected here (SHA-512) so the plain one never leaves this program.
        step(tr("Making your account"));
        r = call(QStringLiteral("org.freedesktop.Accounts"), QStringLiteral("/org/freedesktop/Accounts"), QStringLiteral("org.freedesktop.Accounts"),
                 QStringLiteral("CreateUser"), {choices.value("username").toString(), choices.value("fullName").toString(), 1});
        if (failed(r))
            return fail(tr("The account could not be made: %1").arg(r.errorMessage()));
        const QString user = r.arguments().value(0).value<QDBusObjectPath>().path();
        QProcess hash;
        hash.start(QStringLiteral("openssl"), {QStringLiteral("passwd"), QStringLiteral("-6"), QStringLiteral("-stdin")});
        hash.write(choices.value("password").toString().toUtf8() + '\n');
        hash.closeWriteChannel();
        const QString crypted = hash.waitForFinished(10000) && hash.exitCode() == 0 ? QString::fromUtf8(hash.readAllStandardOutput()).trimmed() : QString();
        if (crypted.isEmpty())
            return fail(tr("The password could not be protected."));
        r = call(QStringLiteral("org.freedesktop.Accounts"), user, QStringLiteral("org.freedesktop.Accounts.User"), QStringLiteral("SetPassword"),
                 {crypted, QString()});
        if (failed(r))
            return fail(tr("The password could not be set: %1").arg(r.errorMessage()));
        // The set-up ends for good: its automatic sign-in goes and its account is locked.
        step(tr("Finishing"));
        r = call(QStringLiteral("org.freedesktop.systemd1"), QStringLiteral("/org/freedesktop/systemd1"), QStringLiteral("org.freedesktop.systemd1.Manager"),
                 QStringLiteral("StartUnit"), {QStringLiteral("asimaos-setup-done.service"), QStringLiteral("replace")});
        if (failed(r))
            return fail(tr("The set-up could not be ended: %1").arg(r.errorMessage()));
        QMetaObject::invokeMethod(this, [this] { setProgress(QStringLiteral("done"), QString()); }, Qt::QueuedConnection);
    });
    connect(work, &QThread::finished, work, &QObject::deleteLater);
    work->start();
}
