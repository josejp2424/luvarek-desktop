// SPDX-License-Identifier: GPL-3.0-or-later
#include "display.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSaveFile>
#include <QSettings>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QTimer>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>
#include <memory>
#include <vector>
#include <xcb/randr.h>
#include <xcb/xcb.h>

namespace luvarek::display
{
namespace
{
template <typename T> using Reply = std::unique_ptr<T, decltype(&std::free)>;
template <typename T> Reply<T> reply(T *p)
{
    return Reply<T>(p, &std::free);
}
QString configDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + "/luvarek";
}
QString reflectName(uint16_t r)
{
    const bool x = r & XCB_RANDR_ROTATION_REFLECT_X, y = r & XCB_RANDR_ROTATION_REFLECT_Y;
    return x && y ? "xy" : x ? "x" : y ? "y" : "normal";
}
QString scaleText(double f)
{
    const QString n = QString::number(f, 'f', 4);
    return n + "x" + n;
}
QString rotationName(uint16_t r)
{
    if (r & XCB_RANDR_ROTATION_ROTATE_90)
        return "left";
    if (r & XCB_RANDR_ROTATION_ROTATE_180)
        return "inverted";
    if (r & XCB_RANDR_ROTATION_ROTATE_270)
        return "right";
    return "normal";
}
double refreshOf(const xcb_randr_mode_info_t &m)
{
    double v = m.vtotal;
    if (m.mode_flags & XCB_RANDR_MODE_FLAG_DOUBLE_SCAN)
        v *= 2;
    if (m.mode_flags & XCB_RANDR_MODE_FLAG_INTERLACE)
        v /= 2;
    if (!m.htotal || v <= 0 || !m.dot_clock)
        return 0;
    return std::round(double(m.dot_clock) / (m.htotal * v) * 100.0) / 100.0;
}
// Monitor name from the EDID descriptors (tag 0xFC).
QString edidName(const QByteArray &e)
{
    if (e.size() < 128)
        return {};
    for (int off : {54, 72, 90, 108})
    {
        const auto *d = reinterpret_cast<const unsigned char *>(e.constData()) + off;
        if (d[0] == 0 && d[1] == 0 && d[2] == 0 && d[3] == 0xfc)
        {
            QByteArray name(reinterpret_cast<const char *>(d + 5), 13);
            const int nl = name.indexOf('\n');
            if (nl >= 0)
                name.truncate(nl);
            return QString::fromLatin1(name).trimmed();
        }
    }
    return {};
}
QJsonObject readProfiles()
{
    QFile f(profilesPath());
    if (!f.open(QIODevice::ReadOnly) || f.size() > 1024 * 1024)
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}
} // namespace

QString Mode::text() const
{
    return refresh > 0
               ? QStringLiteral("%1×%2 @ %3 Hz").arg(width).arg(height).arg(refresh, 0, 'f', 2)
               : QStringLiteral("%1×%2").arg(width).arg(height);
}
QSize Output::logicalSize() const
{
    if (!mirrorOf.isEmpty() && !scaleFrom.isEmpty())
        return scaleFrom;
    const bool turned = rotation == "left" || rotation == "right";
    QSize s = turned ? QSize(current.height, current.width) : QSize(current.width, current.height);
    if (std::abs(scale - 1.0) > 0.001)
        s = QSize(int(std::lround(s.width() * scale)), int(std::lround(s.height() * scale)));
    return s;
}

Layout query(QString *error)
{
    Layout out;
    int screenNumber = 0;
    auto *c = xcb_connect(nullptr, &screenNumber);
    if (!c || xcb_connection_has_error(c))
    {
        if (c)
            xcb_disconnect(c);
        if (error)
            *error = "Cannot connect to the X server";
        return out;
    }
    auto it = xcb_setup_roots_iterator(xcb_get_setup(c));
    for (int i = 0; i < screenNumber && it.rem; ++i)
        xcb_screen_next(&it);
    const xcb_window_t root = it.data->root;
    auto version =
        reply(xcb_randr_query_version_reply(c, xcb_randr_query_version(c, 1, 5), nullptr));
    // The cached state first; a server that has not probed its outputs yet (just started,
    // nested servers) answers with none, and then a full probe is needed.
    struct Resources
    {
        xcb_timestamp_t config = 0;
        std::vector<xcb_randr_output_t> outputs;
        std::vector<xcb_randr_mode_info_t> modes;
    } res;
    bool haveResources = false;
    if (auto cur = reply(xcb_randr_get_screen_resources_current_reply(
            c, xcb_randr_get_screen_resources_current(c, root), nullptr)))
    {
        const auto *o = xcb_randr_get_screen_resources_current_outputs(cur.get());
        const auto *m = xcb_randr_get_screen_resources_current_modes(cur.get());
        res.config = cur->config_timestamp;
        res.outputs.assign(o, o + xcb_randr_get_screen_resources_current_outputs_length(cur.get()));
        res.modes.assign(m, m + xcb_randr_get_screen_resources_current_modes_length(cur.get()));
        haveResources = !res.outputs.empty();
    }
    if (!haveResources)
        if (auto full = reply(xcb_randr_get_screen_resources_reply(
                c, xcb_randr_get_screen_resources(c, root), nullptr)))
        {
            const auto *o = xcb_randr_get_screen_resources_outputs(full.get());
            const auto *m = xcb_randr_get_screen_resources_modes(full.get());
            res.config = full->config_timestamp;
            res.outputs.assign(o, o + xcb_randr_get_screen_resources_outputs_length(full.get()));
            res.modes.assign(m, m + xcb_randr_get_screen_resources_modes_length(full.get()));
            haveResources = true;
        }
    if (!version || !haveResources)
    {
        xcb_disconnect(c);
        if (error)
            *error = "The X server has no RandR";
        return out;
    }
    std::map<QString, QSize> crtcSizes; // area each output covers on the desktop
    std::map<xcb_randr_mode_t, Mode> modes;
    for (const auto &m : res.modes)
        modes[m.id] = Mode{m.width, m.height, refreshOf(m)};
    auto primary = reply(
        xcb_randr_get_output_primary_reply(c, xcb_randr_get_output_primary(c, root), nullptr));
    const char edidAtomName[] = "EDID";
    auto edidAtom =
        reply(xcb_intern_atom_reply(c, xcb_intern_atom(c, 1, 4, edidAtomName), nullptr));
    const auto *outputs = res.outputs.data();
    for (int i = 0; i < int(res.outputs.size()); ++i)
    {
        auto info = reply(xcb_randr_get_output_info_reply(
            c, xcb_randr_get_output_info(c, outputs[i], res.config), nullptr));
        if (!info)
            continue;
        Output o;
        o.name = QString::fromUtf8(
            reinterpret_cast<const char *>(xcb_randr_get_output_info_name(info.get())),
            xcb_randr_get_output_info_name_length(info.get()));
        o.connected = info->connection == XCB_RANDR_CONNECTION_CONNECTED;
        o.widthMM = int(info->mm_width);
        o.heightMM = int(info->mm_height);
        o.primary = primary && primary->output == outputs[i];
        const auto *ids = xcb_randr_get_output_info_modes(info.get());
        for (int m = 0; m < xcb_randr_get_output_info_modes_length(info.get()); ++m)
        {
            auto found = modes.find(ids[m]);
            if (found == modes.end())
                continue;
            if (m == 0 && info->num_preferred > 0)
                o.preferred = found->second;
            if (std::find(o.modes.begin(), o.modes.end(), found->second) == o.modes.end())
                o.modes << found->second;
        }
        std::stable_sort(o.modes.begin(), o.modes.end(),
                         [](const Mode &a, const Mode &b)
                         {
                             const qint64 aa = qint64(a.width) * a.height,
                                          bb = qint64(b.width) * b.height;
                             return aa != bb ? aa > bb : a.refresh > b.refresh;
                         });
        if (o.preferred.width == 0 && !o.modes.isEmpty())
            o.preferred = o.modes.first();
        if (info->crtc)
        {
            auto crtc = reply(xcb_randr_get_crtc_info_reply(
                c, xcb_randr_get_crtc_info(c, info->crtc, res.config), nullptr));
            if (crtc && crtc->mode)
            {
                o.enabled = true;
                o.x = crtc->x;
                o.y = crtc->y;
                o.rotation = rotationName(crtc->rotation);
                o.reflect = reflectName(crtc->rotation);
                auto found = modes.find(crtc->mode);
                if (found != modes.end())
                    o.current = found->second;
                crtcSizes[o.name] = QSize(crtc->width, crtc->height);
            }
        }
        if (edidAtom)
        {
            auto prop = reply(xcb_randr_get_output_property_reply(
                c,
                xcb_randr_get_output_property(c, outputs[i], edidAtom->atom, XCB_ATOM_ANY, 0, 256,
                                              0, 0),
                nullptr));
            if (prop && prop->format == 8)
            {
                const QByteArray edid(
                    reinterpret_cast<const char *>(xcb_randr_get_output_property_data(prop.get())),
                    xcb_randr_get_output_property_data_length(prop.get()));
                if (edid.size() >= 128)
                {
                    o.id = QString::fromLatin1(
                        QCryptographicHash::hash(edid.left(128), QCryptographicHash::Sha1)
                            .toHex()
                            .left(12));
                    o.label = edidName(edid);
                }
            }
        }
        if (o.label.isEmpty())
            o.label = o.name;
        if (!o.enabled && o.current.width == 0)
            o.current = o.preferred;
        out << o;
    }
    xcb_disconnect(c);
    // dev28-fix1: scaling and mirrors, from what each CRTC covers.
    for (auto &o : out)
    {
        if (!o.enabled || !crtcSizes.count(o.name) || o.current.width <= 0)
            continue;
        const QSize area = crtcSizes[o.name];
        const bool turned = o.rotation == "left" || o.rotation == "right";
        const int w = turned ? o.current.height : o.current.width;
        if (w > 0 && area.width() != w)
            o.scale = std::round(double(area.width()) / w * 1000.0) / 1000.0;
    }
    for (int i = 0; i < out.size(); ++i)
    {
        auto &o = out[i];
        if (!o.enabled || !crtcSizes.count(o.name))
            continue;
        for (int j = 0; j < out.size(); ++j)
        {
            const auto &main = out[j];
            if (j == i || !main.enabled || !crtcSizes.count(main.name) || main.x != o.x ||
                main.y != o.y || crtcSizes[main.name] != crtcSizes[o.name])
                continue;
            // Of two screens on the same spot, the primary (or the first) is the one shown.
            if (!(main.primary || (!o.primary && j < i)))
                continue;
            o.mirrorOf = main.name;
            if (std::abs(o.scale - 1.0) > 0.001)
            {
                o.scaleFrom = crtcSizes[o.name];
                o.scale = 1.0;
            }
            break;
        }
    }
    // Two identical monitors without serial numbers share an EDID: tell them apart by connector.
    for (auto &a : out)
        if (!a.id.isEmpty() &&
            std::count_if(out.begin(), out.end(), [&](const Output &b)
                          { return b.id.section('@', 0, 0) == a.id.section('@', 0, 0); }) > 1)
            a.id = a.id.section('@', 0, 0) + "@" + a.name;
    return out;
}

QString profileKey(const Layout &l)
{
    QStringList keys;
    for (const auto &o : l)
        if (o.connected)
            keys << o.key();
    keys.sort();
    return keys.join('+');
}

QStringList xrandrArguments(const Layout &wanted, const Layout &current)
{
    QStringList off, on;
    auto find = [](const Layout &l, const QString &name) -> const Output *
    {
        for (const auto &o : l)
            if (o.name == name)
                return &o;
        return nullptr;
    };
    for (const auto &o : current)
    {
        const auto *w = find(wanted, o.name);
        if (o.enabled && (!w || !w->connected || !w->enabled))
            off << "--output" << o.name << "--off";
    }
    QStringList mirrors;
    for (const auto &o : wanted)
    {
        if (!o.connected || !o.enabled || off.contains(o.name))
            continue;
        const auto *was = find(current, o.name);
        QStringList a;
        a << "--output" << o.name << "--mode"
          << QStringLiteral("%1x%2").arg(o.current.width).arg(o.current.height);
        if (o.current.refresh > 0)
            a << "--rate" << QString::number(o.current.refresh, 'f', 2);
        if (!o.mirrorOf.isEmpty())
            a << "--same-as" << o.mirrorOf;
        else
            a << "--pos" << QStringLiteral("%1x%2").arg(o.x).arg(o.y);
        a << "--rotate"
          << (rotations().contains(o.rotation) ? o.rotation : QStringLiteral("normal"));
        // Reflection and scaling only when asked or to undo them: servers without
        // transforms refuse even --scale 1x1.
        const bool wasReflected = was && was->reflect != "normal";
        if (o.reflect != "normal" || wasReflected)
            a << "--reflect"
              << (reflections().contains(o.reflect) ? o.reflect : QStringLiteral("normal"));
        const bool wasScaled =
            was && (std::abs(was->scale - 1.0) > 0.001 || !was->scaleFrom.isEmpty());
        if (!o.mirrorOf.isEmpty() && !o.scaleFrom.isEmpty())
            a << "--scale-from"
              << QStringLiteral("%1x%2").arg(o.scaleFrom.width()).arg(o.scaleFrom.height());
        else if (std::abs(o.scale - 1.0) > 0.001 || wasScaled)
            a << "--scale" << scaleText(o.scale);
        if (o.primary)
            a << "--primary";
        // A mirror goes after the screen it shows.
        (o.mirrorOf.isEmpty() ? on : mirrors) << a;
    }
    return off + on + mirrors;
}

bool sameSetup(const Layout &a, const Layout &b)
{
    for (const auto &x : a)
    {
        if (!x.connected)
            continue;
        auto y =
            std::find_if(b.begin(), b.end(), [&](const Output &o) { return o.name == x.name; });
        if (y == b.end() || x.enabled != y->enabled)
            return false;
        if (!x.enabled)
            continue;
        if (!x.current.sameSize(y->current) || x.rotation != y->rotation ||
            x.primary != y->primary || x.reflect != y->reflect || x.mirrorOf != y->mirrorOf ||
            x.scaleFrom != y->scaleFrom || std::abs(x.scale - y->scale) > 0.01)
            return false;
        if (x.mirrorOf.isEmpty() && (x.x != y->x || x.y != y->y))
            return false;
        if (x.current.refresh > 0 && y->current.refresh > 0 &&
            qAbs(x.current.refresh - y->current.refresh) > 0.05)
            return false;
    }
    return true;
}

bool apply(const Layout &wanted, QString *error)
{
    const auto args = xrandrArguments(wanted, query());
    if (args.isEmpty())
        return true;
    const QString xrandr = QStandardPaths::findExecutable("xrandr");
    if (xrandr.isEmpty())
    {
        if (error)
            *error = "xrandr is not installed (package x11-xserver-utils)";
        return false;
    }
    QProcess p;
    p.start(xrandr, args);
    if (!p.waitForFinished(15000) || p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
    {
        if (p.state() != QProcess::NotRunning)
            p.kill();
        if (error)
            *error = QString::fromLocal8Bit(p.readAllStandardError()).trimmed();
        if (error && error->isEmpty())
            *error = "xrandr failed";
        return false;
    }
    return true;
}

Layout normalized(Layout l)
{
    int minX = INT32_MAX, minY = INT32_MAX;
    for (const auto &o : l)
        if (o.connected && o.enabled && o.mirrorOf.isEmpty())
        {
            minX = std::min(minX, o.x);
            minY = std::min(minY, o.y);
        }
    if (minX == INT32_MAX)
        return l;
    for (auto &o : l)
        if (o.connected && o.enabled && o.mirrorOf.isEmpty())
        {
            o.x -= minX;
            o.y -= minY;
        }
    for (auto &o : l)
        if (!o.mirrorOf.isEmpty())
            for (const auto &main : l)
                if (main.name == o.mirrorOf)
                {
                    o.x = main.x;
                    o.y = main.y;
                }
    return l;
}

int primaryIndex(const Layout &l)
{
    int first = -1;
    for (int i = 0; i < l.size(); ++i)
    {
        if (!l[i].connected || !l[i].enabled)
            continue;
        if (l[i].primary)
            return i;
        if (first < 0)
            first = i;
    }
    return first;
}

Layout withNewScreens(const Layout &current, const QString &policy)
{
    Layout l = current;
    for (auto &o : l)
        if (!o.connected)
            o.enabled = false;
    if (policy == "none")
    {
        if (primaryIndex(l) < 0)
            for (auto &o : l)
                if (o.connected)
                {
                    o.enabled = true;
                    o.current = o.preferred;
                    o.x = o.y = 0;
                    break;
                }
        return l;
    }
    int right = 0;
    for (const auto &o : l)
        if (o.connected && o.enabled && o.mirrorOf.isEmpty())
            right = std::max(right, o.x + o.logicalSize().width());
    const int p = primaryIndex(l);
    const QSize shown = p >= 0 ? l[p].logicalSize() : QSize();
    for (auto &o : l)
    {
        if (!o.connected || o.enabled)
            continue;
        o.enabled = true;
        o.rotation = "normal";
        o.current =
            o.preferred.width ? o.preferred : (o.modes.isEmpty() ? Mode{} : o.modes.first());
        if (policy == "mirror" && p >= 0)
        {
            auto same =
                std::find_if(o.modes.begin(), o.modes.end(), [&](const Mode &m)
                             { return m.width == shown.width() && m.height == shown.height(); });
            if (same != o.modes.end())
                o.current = *same;
            else
                o.scaleFrom = shown; // no such size: scaled to fit
            o.mirrorOf = l[p].name;
            o.x = l[p].x;
            o.y = l[p].y;
        }
        else
        {
            o.x = right;
            o.y = 0;
            right += o.logicalSize().width();
        }
    }
    return l;
}

namespace
{
QString mirrorKey(const Layout &l, const QString &name)
{
    if (name.isEmpty())
        return {};
    for (const auto &o : l)
        if (o.name == name)
            return o.key();
    return name;
}
} // namespace
QJsonArray toJson(const Layout &l)
{
    QJsonArray a;
    for (const auto &o : l)
    {
        if (!o.connected)
            continue;
        a.append(QJsonObject{
            {"name", o.name},
            {"id", o.id},
            {"label", o.label},
            {"enabled", o.enabled},
            {"primary", o.primary},
            {"width", o.current.width},
            {"height", o.current.height},
            {"refresh", o.current.refresh},
            {"x", o.x},
            {"y", o.y},
            {"rotation", o.rotation},
            {"reflect", o.reflect},
            // by monitor, not connector, like the profile itself
            {"mirror_of", mirrorKey(l, o.mirrorOf)},
            {"scale_from",
             o.scaleFrom.isEmpty()
                 ? QString()
                 : QStringLiteral("%1x%2").arg(o.scaleFrom.width()).arg(o.scaleFrom.height())},
            {"size", o.size},
            {"scale", o.scale}});
    }
    return a;
}
Layout fromJson(const QJsonArray &a)
{
    Layout l;
    for (const auto &v : a)
    {
        const auto j = v.toObject();
        Output o;
        o.name = j.value("name").toString();
        o.id = j.value("id").toString();
        o.label = j.value("label").toString();
        o.connected = true;
        o.enabled = j.value("enabled").toBool(true);
        o.primary = j.value("primary").toBool();
        o.current = Mode{j.value("width").toInt(), j.value("height").toInt(),
                         j.value("refresh").toDouble()};
        o.x = j.value("x").toInt();
        o.y = j.value("y").toInt();
        o.rotation = rotations().contains(j.value("rotation").toString())
                         ? j.value("rotation").toString()
                         : "normal";
        o.reflect = reflections().contains(j.value("reflect").toString())
                        ? j.value("reflect").toString()
                        : "normal";
        o.mirrorOf = j.value("mirror_of").toString(); // a monitor key here; fitProfile maps it
        const auto from = j.value("scale_from").toString().split('x');
        if (from.size() == 2)
            o.scaleFrom = QSize(from[0].toInt(), from[1].toInt());
        o.size = std::clamp(j.value("size").toInt(), 0, 300);
        o.scale = std::clamp(j.value("scale").toDouble(1.0), 0.25, 4.0);
        if (!o.name.isEmpty())
            l << o;
    }
    return l;
}

QString profilesPath()
{
    return configDir() + "/displays.json";
}
std::optional<Layout> loadProfile(const QString &key)
{
    const auto p = readProfiles().value("profiles").toObject().value(key).toObject();
    if (p.isEmpty())
        return std::nullopt;
    const auto l = fromJson(p.value("outputs").toArray());
    if (l.isEmpty())
        return std::nullopt;
    return l;
}
bool saveProfile(const QString &key, const Layout &l, QString *error)
{
    auto root = readProfiles();
    auto profiles = root.value("profiles").toObject();
    profiles.insert(key, QJsonObject{{"outputs", toJson(l)}});
    root.insert("version", 1);
    root.insert("profiles", profiles);
    QDir().mkpath(configDir());
    QSaveFile f(profilesPath());
    if (!f.open(QIODevice::WriteOnly) || f.write(QJsonDocument(root).toJson()) < 0 || !f.commit())
    {
        if (error)
            *error = "Cannot write " + profilesPath();
        return false;
    }
    return true;
}

Layout fitProfile(const Layout &profile, const Layout &current)
{
    Layout l = current;
    for (auto &o : l)
    {
        if (!o.connected)
        {
            o.enabled = false;
            continue;
        }
        auto p = std::find_if(profile.begin(), profile.end(),
                              [&](const Output &s)
                              {
                                  return (!o.id.isEmpty() && s.id == o.id) ||
                                         (o.id.isEmpty() && s.id.isEmpty() && s.name == o.name);
                              });
        if (p == profile.end())
            continue;
        o.enabled = p->enabled;
        o.primary = p->primary;
        o.x = p->x;
        o.y = p->y;
        o.rotation = p->rotation;
        o.reflect = p->reflect;
        o.size = p->size;
        o.scale = p->scale;
        o.scaleFrom = p->scaleFrom;
        o.mirrorOf.clear();
        if (!p->mirrorOf.isEmpty())
            for (const auto &target : current)
                if (target.connected && (target.key() == p->mirrorOf || target.name == p->mirrorOf))
                    o.mirrorOf = target.name;
        if (o.mirrorOf.isEmpty())
            o.scaleFrom = QSize();
        // The saved mode if this monitor still offers it, at the closest refresh rate.
        const Mode *best = nullptr;
        for (const auto &m : o.modes)
            if (m.sameSize(p->current) && (!best || qAbs(m.refresh - p->current.refresh) <
                                                        qAbs(best->refresh - p->current.refresh)))
                best = &m;
        o.current = best ? *best : o.preferred;
    }
    return l;
}

double scaleFor(int sizePercent, int globalPercent)
{
    if (sizePercent <= 0 || globalPercent <= 0)
        return 1.0;
    return std::round(double(globalPercent) / sizePercent * 1000.0) / 1000.0;
}
Layout withScales(Layout l, int globalPercent)
{
    for (auto &o : l)
        o.scale = o.mirrorOf.isEmpty() ? scaleFor(o.size, globalPercent) : 1.0;
    return l;
}
void automatic(Output &o)
{
    o.enabled = true;
    o.current = o.preferred.width ? o.preferred : (o.modes.isEmpty() ? Mode{} : o.modes.first());
    o.rotation = "normal";
    o.reflect = "normal";
    o.size = 0;
    o.scale = 1.0;
    o.scaleFrom = QSize();
}
Layout mirroredAll(const Layout &current)
{
    Layout l = current;
    int p = primaryIndex(l);
    if (p < 0)
        for (int i = 0; i < l.size(); ++i)
            if (l[i].connected)
            {
                p = i;
                break;
            }
    if (p < 0)
        return l;
    for (auto &o : l)
        o.primary = false;
    auto &main = l[p];
    if (!main.enabled)
        automatic(main);
    main.mirrorOf.clear();
    main.scaleFrom = QSize();
    main.primary = true;
    // The largest size that every screen offers, preferring what the primary shows now.
    auto everyone = [&](int w, int h)
    {
        for (const auto &o : l)
            if (o.connected && std::none_of(o.modes.begin(), o.modes.end(), [&](const Mode &m)
                                            { return m.width == w && m.height == h; }))
                return false;
        return true;
    };
    QSize common;
    if (everyone(main.current.width, main.current.height))
        common = QSize(main.current.width, main.current.height);
    else
        for (const auto &m : main.modes)
            if (everyone(m.width, m.height))
            {
                common = QSize(m.width, m.height);
                break;
            }
    auto pick = [](Output &o, const QSize &s)
    {
        for (const auto &m : o.modes) // highest refresh first within a size
            if (m.width == s.width() && m.height == s.height())
            {
                o.current = m;
                return;
            }
    };
    if (!common.isEmpty())
        pick(main, common);
    main.rotation = "normal";
    main.reflect = "normal";
    main.size = 0;
    main.scale = 1.0;
    const QSize shown = main.logicalSize();
    const QString mainName = main.name;
    const int mx = main.x, my = main.y;
    for (int i = 0; i < l.size(); ++i)
    {
        auto &o = l[i];
        if (i == p || !o.connected)
            continue;
        automatic(o);
        o.mirrorOf = mainName;
        if (!common.isEmpty())
            pick(o, common);
        else
            o.scaleFrom = shown; // no size in common: each at its own mode, scaled to fit
        o.x = mx;
        o.y = my;
    }
    return normalized(l);
}
Layout extendedAll(const Layout &current)
{
    Layout l = current;
    const int p = primaryIndex(l);
    QList<int> order;
    if (p >= 0)
        order << p;
    for (int i = 0; i < l.size(); ++i)
        if (l[i].connected && i != p)
            order << i;
    int x = 0;
    for (int i : order)
    {
        auto &o = l[i];
        if (!o.enabled || !o.mirrorOf.isEmpty())
            automatic(o);
        o.mirrorOf.clear();
        o.scaleFrom = QSize();
        o.x = x;
        o.y = 0;
        x += o.logicalSize().width();
    }
    if (!order.isEmpty() && primaryIndex(l) < 0)
        l[order.first()].primary = true;
    return l;
}
int scalePercent()
{
    QSettings s(configDir() + "/desktop.conf", QSettings::IniFormat);
    return std::clamp(s.value("Display/Scale", 100).toInt(), 100, 200);
}
QString newScreenPolicy()
{
    QSettings s(configDir() + "/desktop.conf", QSettings::IniFormat);
    const auto p = s.value("Display/NewScreens", "extend").toString();
    return p == "mirror" || p == "none" ? p : QStringLiteral("extend");
}

QString applyForCurrent(QString *error)
{
    const auto current = query(error);
    if (current.isEmpty())
        return {};
    const QString key = profileKey(current);
    const auto profile = loadProfile(key);
    const Layout wanted =
        profile ? fitProfile(*profile, current) : withNewScreens(current, newScreenPolicy());
    if (sameSetup(wanted, current))
        return {};
    if (!apply(wanted, error))
        return {};
    return profile ? "profile " + key : "new screens: " + newScreenPolicy();
}

bool applyScale(int percent, QString *error)
{
    const QString xrdb = QStandardPaths::findExecutable("xrdb");
    if (xrdb.isEmpty())
    {
        if (error)
            *error = "xrdb is not installed (package x11-xserver-utils)";
        return false;
    }
    const int dpi = int(std::lround(96.0 * std::clamp(percent, 100, 200) / 100.0));
    QProcess p;
    p.start(xrdb, {"-merge"});
    if (!p.waitForStarted(3000))
        return false;
    p.write(QStringLiteral("Xft.dpi: %1\n").arg(dpi).toLatin1());
    p.closeWriteChannel();
    return p.waitForFinished(5000) && p.exitCode() == 0;
}

NightLight NightLight::read()
{
    QSettings s(configDir() + "/desktop.conf", QSettings::IniFormat);
    NightLight n;
    s.beginGroup("NightLight");
    n.enabled = s.value("Enabled", false).toBool();
    n.mode = s.value("Mode", n.mode).toString() == "always" ? "always" : "schedule";
    n.temperature = std::clamp(s.value("Temperature", n.temperature).toInt(), 2500, 6000);
    const QTime from = QTime::fromString(s.value("From", "20:00").toString(), "HH:mm"),
                to = QTime::fromString(s.value("To", "07:00").toString(), "HH:mm");
    if (from.isValid())
        n.from = from;
    if (to.isValid())
        n.to = to;
    n.transition = std::clamp(s.value("Transition", n.transition).toInt(), 0, 120);
    return n;
}
bool NightLight::write() const
{
    QDir().mkpath(configDir());
    QSettings s(configDir() + "/desktop.conf", QSettings::IniFormat);
    s.beginGroup("NightLight");
    s.setValue("Enabled", enabled);
    s.setValue("Mode", mode);
    s.setValue("Temperature", temperature);
    s.setValue("From", from.toString("HH:mm"));
    s.setValue("To", to.toString("HH:mm"));
    s.setValue("Transition", transition);
    s.endGroup();
    s.sync();
    return s.status() == QSettings::NoError;
}
int nightTemperature(const NightLight &n, const QTime &now)
{
    if (!n.enabled)
        return 6500;
    if (n.mode == "always")
        return n.temperature;
    auto minutes = [](const QTime &t) { return t.hour() * 60 + t.minute(); };
    const int length = (minutes(n.to) - minutes(n.from) + 1440) % 1440;
    const int into = (minutes(now) - minutes(n.from) + 1440) % 1440;
    if (length == 0 || into >= length)
        return 6500; // daytime
    double f = 1.0;
    if (n.transition > 0)
    {
        const double fade = std::min<double>(n.transition, length / 2.0);
        f = std::min({1.0, (into + now.second() / 60.0) / fade, (length - into - now.second() / 60.0) / fade});
        f = std::max(0.0, f);
    }
    return int(std::lround(6500 - (6500 - n.temperature) * f));
}
QList<double> temperatureRgb(int kelvin)
{
    // Blackbody colour (Tanner Helland's fit), relative to 6500 K so that it is neutral.
    auto raw = [](double k) -> std::array<double, 3>
    {
        const double t = k / 100.0;
        double r, g, b;
        if (t <= 66)
        {
            r = 255;
            g = 99.4708025861 * std::log(t) - 161.1195681661;
        }
        else
        {
            r = 329.698727446 * std::pow(t - 60, -0.1332047592);
            g = 288.1221695283 * std::pow(t - 60, -0.0755148492);
        }
        if (t >= 66)
            b = 255;
        else if (t <= 19)
            b = 0;
        else
            b = 138.5177312231 * std::log(t - 10) - 305.0447927307;
        return {std::clamp(r, 0.0, 255.0), std::clamp(g, 0.0, 255.0), std::clamp(b, 0.0, 255.0)};
    };
    const auto ref = raw(6500), c = raw(std::clamp(kelvin, 1000, 6500));
    return {std::min(1.0, c[0] / ref[0]), std::min(1.0, c[1] / ref[1]), std::min(1.0, c[2] / ref[2])};
}
bool setTemperature(int kelvin, QString *error)
{
    int screenNumber = 0;
    auto *c = xcb_connect(nullptr, &screenNumber);
    if (!c || xcb_connection_has_error(c))
    {
        if (c)
            xcb_disconnect(c);
        if (error)
            *error = "Cannot connect to the X server";
        return false;
    }
    auto it = xcb_setup_roots_iterator(xcb_get_setup(c));
    for (int i = 0; i < screenNumber && it.rem; ++i)
        xcb_screen_next(&it);
    auto res = reply(xcb_randr_get_screen_resources_current_reply(
        c, xcb_randr_get_screen_resources_current(c, it.data->root), nullptr));
    if (!res)
    {
        xcb_disconnect(c);
        if (error)
            *error = "The X server has no RandR";
        return false;
    }
    const auto f = temperatureRgb(kelvin);
    const auto *crtcs = xcb_randr_get_screen_resources_current_crtcs(res.get());
    int done = 0;
    for (int i = 0; i < xcb_randr_get_screen_resources_current_crtcs_length(res.get()); ++i)
    {
        auto size = reply(xcb_randr_get_crtc_gamma_size_reply(c, xcb_randr_get_crtc_gamma_size(c, crtcs[i]), nullptr));
        if (!size || size->size < 2)
            continue;
        const int n = size->size;
        std::vector<uint16_t> r(n), g(n), b(n);
        for (int k = 0; k < n; ++k)
        {
            const double v = double(k) / (n - 1) * 65535.0;
            r[k] = uint16_t(std::lround(v * f[0]));
            g[k] = uint16_t(std::lround(v * f[1]));
            b[k] = uint16_t(std::lround(v * f[2]));
        }
        auto cookie = xcb_randr_set_crtc_gamma_checked(c, crtcs[i], n, r.data(), g.data(), b.data());
        if (auto *e = xcb_request_check(c, cookie))
            std::free(e);
        else
            ++done;
    }
    xcb_disconnect(c);
    if (!done && error)
        *error = "No screen accepts gamma changes";
    return done > 0;
}

Watcher::Watcher(QObject *parent) : QObject(parent)
{
    int screenNumber = 0;
    conn = xcb_connect(nullptr, &screenNumber);
    if (!conn || xcb_connection_has_error(conn))
    {
        if (conn)
            xcb_disconnect(conn);
        conn = nullptr;
        return;
    }
    const auto *ext = xcb_get_extension_data(conn, &xcb_randr_id);
    if (!ext || !ext->present)
    {
        xcb_disconnect(conn);
        conn = nullptr;
        return;
    }
    firstEvent = ext->first_event;
    auto it = xcb_setup_roots_iterator(xcb_get_setup(conn));
    for (int i = 0; i < screenNumber && it.rem; ++i)
        xcb_screen_next(&it);
    xcb_randr_select_input(conn, it.data->root,
                           XCB_RANDR_NOTIFY_MASK_OUTPUT_CHANGE |
                               XCB_RANDR_NOTIFY_MASK_SCREEN_CHANGE);
    xcb_flush(conn);
    debounce = new QTimer(this);
    debounce->setSingleShot(true);
    debounce->setInterval(800); // a docking station reports several changes in a row
    connect(debounce, &QTimer::timeout, this, &Watcher::screensChanged);
    notifier = new QSocketNotifier(xcb_get_file_descriptor(conn), QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this] { read(); });
}
Watcher::~Watcher()
{
    if (conn)
        xcb_disconnect(conn);
}
void Watcher::read()
{
    while (auto *ev = xcb_poll_for_event(conn))
    {
        const int type = ev->response_type & ~0x80;
        if (type == firstEvent + XCB_RANDR_SCREEN_CHANGE_NOTIFY ||
            type == firstEvent + XCB_RANDR_NOTIFY)
            debounce->start();
        std::free(ev);
    }
    if (xcb_connection_has_error(conn))
        notifier->setEnabled(false);
}
} // namespace luvarek::display
