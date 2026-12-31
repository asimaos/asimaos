#include "keyboards.h"

#include <QFile>
#include <QSet>
#include <QStringList>

#include <algorithm>

namespace {

// Pure aliases of another layout (XKB's symbols file only includes it, e.g. `cn` = `us`, `at` =
// `de`, `ba` = `rs(latin)`, `eg/iq/sy` = `ara`, `ma` = `ara(azerty)`): no keyboard of its own.
bool isAliasLayout(const QString &id)
{
    static const QSet<QString> aliases{
        QStringLiteral("at"), QStringLiteral("au"), QStringLiteral("ba"), QStringLiteral("cm"),
        QStringLiteral("cn"), QStringLiteral("eg"), QStringLiteral("id"), QStringLiteral("iq"),
        QStringLiteral("ma"), QStringLiteral("md"), QStringLiteral("nz"), QStringLiteral("sy"),
    };
    return aliases.contains(id);
}

// Typing aids and software-only toggles of a keyboard that isn't a keyboard of its own: phonetic
// transliterations, OLPC layouts, Braille, dead-key and international toggles, Windows/Linux
// "winkeys"/"legacy"/"typo" variants, script tables with no printed keyboards, and the like.
bool isTypingAid(const QString &id, const QString &title)
{
    static const QStringList words{
        QStringLiteral("phonetic"), QStringLiteral("olpc"), QStringLiteral("braille"),
        QStringLiteral("buckwalter"), QStringLiteral("lyx"), QStringLiteral("kagapa"),
        QStringLiteral("iipa"), QStringLiteral("sign language"), QStringLiteral("esperanto"),
        QStringLiteral("ogam"), QStringLiteral("one-handed"), QStringLiteral("translit"),
        QStringLiteral("clogaelach"), QStringLiteral("biblical"), QStringLiteral("inuktitut"),
        QStringLiteral("hawaiian"), QStringLiteral("cherokee"), QStringLiteral("serbo-croatian"),
        QStringLiteral("baybayin"), QStringLiteral("indigenous"), QStringLiteral("saisiyat"),
        QStringLiteral("intl"), QStringLiteral("dead key"), QStringLiteral("dead acute"),
        QStringLiteral("dead grave"), QStringLiteral("dead tilde"), QStringLiteral("no dead keys"),
        QStringLiteral("nodeadkeys"), QStringLiteral("winkeys"), QStringLiteral("extra backslash"),
        QStringLiteral("legacy"), QStringLiteral("typo"), QStringLiteral("standard"),
        QStringLiteral("latin9"), QStringLiteral("latin-9"), QStringLiteral("extended"),
        QStringLiteral("enhanced"), QStringLiteral("ucw"), QStringLiteral("with guillemets"),
        QStringLiteral("unicode"), QStringLiteral("alt."), QStringLiteral("symbolic"),
        QStringLiteral("script"), QStringLiteral("latin-"),
    };
    const QString text = (id + QLatin1Char(' ') + title).toLower();
    for (const QString &word : words)
        if (text.contains(word))
            return true;
    return false;
}

// The variants that are printed keyboards of their own: alternative physical arrangements
// (Dvorak, Colemak, BÉPO, AFNOR, Ergo-L, Neo, Workman, Norman, …), Apple's keyboards, and the
// national keyboards sold besides XKB's default one (Swiss French, Canadian CSA, Turkish F/E,
// Japanese OADG 109A/Kana, Korean 101/104, Indian InScript scripts, Bangla Probhat, …).
bool isPhysicalVariant(const QString &layout, const QString &id, const QString &title)
{
    if (isAliasLayout(layout) || isTypingAid(id, title))
        return false;
    const QString key = layout + QLatin1Char(':') + id;
    static const QSet<QString> exact{
        QStringLiteral("bd:probhat"), QStringLiteral("ca:multix"), QStringLiteral("ca:fr-dvorak"),
        QStringLiteral("ch:fr"), QStringLiteral("ch:de_mac"), QStringLiteral("ch:fr_mac"),
        QStringLiteral("cz:qwerty"), QStringLiteral("sk:qwerty"), QStringLiteral("hu:qwerty"),
        QStringLiteral("jp:OADG109A"), QStringLiteral("jp:kana"), QStringLiteral("kr:kr104"),
        QStringLiteral("tr:f"), QStringLiteral("tr:e"), QStringLiteral("br:nativo"),
        QStringLiteral("br:nativo-us"), QStringLiteral("br:thinkpad"), QStringLiteral("pt:nativo"),
        QStringLiteral("pt:nativo-us"), QStringLiteral("lk:tam_unicode"), QStringLiteral("pk:urd-crulp"),
        QStringLiteral("pk:urd-nla"), QStringLiteral("rs:latin"), QStringLiteral("kz:kazrus"),
        QStringLiteral("in:eng"), QStringLiteral("in:ben"), QStringLiteral("in:ben_inscript"),
        QStringLiteral("in:ben_baishakhi"), QStringLiteral("in:ben_bornona"), QStringLiteral("in:ben_gitanjali"),
        QStringLiteral("in:guj"), QStringLiteral("in:kan"), QStringLiteral("in:mal"),
        QStringLiteral("in:mal_lalitha"), QStringLiteral("in:mal_enhanced"), QStringLiteral("in:mal_poorna"),
        QStringLiteral("in:ori"), QStringLiteral("in:tam"), QStringLiteral("in:tel"),
        QStringLiteral("in:guru"), QStringLiteral("in:jhelum"), QStringLiteral("in:marathi"),
        QStringLiteral("in:tamilnet"),
    };
    if (exact.contains(key))
        return true;
    static const QStringList families{
        QStringLiteral("dvorak"), QStringLiteral("colemak"), QStringLiteral("bepo"),
        QStringLiteral("afnor"), QStringLiteral("ergol"), QStringLiteral("neo"),
        QStringLiteral("workman"), QStringLiteral("norman"), QStringLiteral("dvp"),
    };
    for (const QString &family : families)
        if (id.toLower().startsWith(family))
            return true;
    // Apple's own keyboards (Macintosh variants) are printed keyboards too.
    if (id.contains(QStringLiteral("mac"), Qt::CaseInsensitive) || title.contains(QStringLiteral("Macintosh")))
        return true;
    return false;
}

} // namespace

QVariantList physicalKeyboards()
{
    // Entries that aren't a keyboard at all: a custom layout, Braille, Esperanto and Amharic (an
    // OLPC project layout, no printed Amharic keyboard in XKB).
    static const QSet<QString> notKeyboards{QStringLiteral("custom"), QStringLiteral("brai"),
                                            QStringLiteral("epo"), QStringLiteral("et")};
    QStringList lines;
    if (QFile f(QStringLiteral("/usr/share/X11/xkb/rules/base.lst")); f.open(QIODevice::ReadOnly))
        lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));

    QVariantList out;
    QVariantList rest;
    QSet<QString> layouts;
    QSet<QString> seen;
    enum class Section { None, Layout, Variant } section = Section::None;
    for (const QString &line : lines) {
        if (line.startsWith(QLatin1Char('!'))) {
            const QString s = line.trimmed();
            section = s == QLatin1String("! layout") ? Section::Layout
                    : s == QLatin1String("! variant") ? Section::Variant
                                                      : Section::None;
            continue;
        }
        const QString simplified = line.simplified();
        if (section == Section::Layout) {
            const QString id = simplified.section(QLatin1Char(' '), 0, 0);
            const QString title = simplified.section(QLatin1Char(' '), 1);
            if (id.isEmpty() || title.isEmpty() || id.contains(QLatin1Char('/')) || notKeyboards.contains(id)
                || isAliasLayout(id))
                continue;
            layouts.insert(id);
            seen.insert(id);
            const QVariantMap item{{QStringLiteral("id"), id}, {QStringLiteral("title"), title}};
            if (id == QLatin1String("us"))
                out.append(item);
            else
                rest.append(item);
        } else if (section == Section::Variant) {
            const QString id = simplified.section(QLatin1Char(' '), 0, 0);
            const QString restText = simplified.section(QLatin1Char(' '), 1);
            const int colon = restText.indexOf(QLatin1Char(':'));
            if (id.isEmpty() || colon <= 0)
                continue;
            const QString layout = restText.left(colon).trimmed();
            const QString title = restText.mid(colon + 1).trimmed();
            if (title.isEmpty() || !layouts.contains(layout) || notKeyboards.contains(layout))
                continue;
            if (!isPhysicalVariant(layout, id, title))
                continue;
            const QString full = layout + QLatin1Char(':') + id;
            if (seen.contains(full))
                continue;
            seen.insert(full);
            rest.append(QVariantMap{{QStringLiteral("id"), full}, {QStringLiteral("title"), title}});
        }
    }
    // US (plain) first; everything else by its printed name.
    std::sort(rest.begin(), rest.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("title")).toString().localeAwareCompare(
                   b.toMap().value(QStringLiteral("title")).toString()) < 0;
    });
    return out + rest;
}
