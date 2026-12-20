// SPDX-License-Identifier: GPL-3.0-or-later
#include "thumbnails.hpp"
#include <QDateTime>
#include <cstdlib>
#include <memory>
#include <vector>
#include <xcb/composite.h>
#include <xcb/render.h>

namespace luvarek
{
namespace
{
template <class T> using Reply = std::unique_ptr<T, decltype(&std::free)>;
#define REPLY(T, EXPR) Reply<T>((EXPR), &std::free)
int32_t fixed(double v)
{
    return int32_t(v * 65536.0);
}
} // namespace

Thumbnails::Thumbnails(xcb_connection_t *connection, xcb_window_t r) : c(connection), root(r)
{
    if (!c)
        return;
    lsb = xcb_get_setup(c)->image_byte_order == XCB_IMAGE_ORDER_LSB_FIRST;
    if (auto ext = xcb_get_extension_data(c, &xcb_composite_id); ext && ext->present)
    {
        auto v = REPLY(
            xcb_composite_query_version_reply_t,
            xcb_composite_query_version_reply(c, xcb_composite_query_version(c, 0, 4), nullptr));
        composite = v && (v->major_version > 0 || v->minor_version >= 2); // NameWindowPixmap
    }
    if (auto ext = xcb_get_extension_data(c, &xcb_render_id); composite && ext && ext->present)
    {
        auto v =
            REPLY(xcb_render_query_version_reply_t,
                  xcb_render_query_version_reply(c, xcb_render_query_version(c, 0, 11), nullptr));
        auto pf = REPLY(
            xcb_render_query_pict_formats_reply_t,
            xcb_render_query_pict_formats_reply(c, xcb_render_query_pict_formats(c), nullptr));
        if (v && pf && (v->major_version > 0 || v->minor_version >= 6)) // transforms, filters
        {
            for (auto f = xcb_render_query_pict_formats_formats_iterator(pf.get()); f.rem;
                 xcb_render_pictforminfo_next(&f))
            {
                const auto &d = f.data->direct;
                if (f.data->depth == 32 && f.data->type == XCB_RENDER_PICT_TYPE_DIRECT &&
                    d.alpha_mask == 0xff && d.alpha_shift == 24 && d.red_shift == 16 &&
                    d.green_shift == 8 && d.blue_shift == 0)
                    argb32 = f.data->id;
            }
            for (auto s = xcb_render_query_pict_formats_screens_iterator(pf.get()); s.rem;
                 xcb_render_pictscreen_next(&s))
                for (auto d = xcb_render_pictscreen_depths_iterator(s.data); d.rem;
                     xcb_render_pictdepth_next(&d))
                    for (auto vis = xcb_render_pictdepth_visuals_iterator(d.data); vis.rem;
                         xcb_render_pictvisual_next(&vis))
                        visualFormat.insert(vis.data->visual, vis.data->format);
            render = argb32 != 0;
        }
    }
}

Thumbnails::~Thumbnails()
{
    if (!c || xcb_connection_has_error(c))
        return;
    for (auto it = lastUse.cbegin(); it != lastUse.cend(); ++it)
        xcb_composite_unredirect_window(c, it.key(), XCB_COMPOSITE_REDIRECT_AUTOMATIC);
    xcb_flush(c);
}

QSize Thumbnails::fitted(QSize size, QSize box)
{
    if (size.isEmpty() || box.isEmpty())
        return {};
    if (size.width() <= box.width() && size.height() <= box.height())
        return size;
    return size.scaled(box, Qt::KeepAspectRatio).expandedTo(QSize(1, 1));
}

void Thumbnails::prepare(xcb_window_t w)
{
    if (!composite || !w)
        return;
    if (!lastUse.contains(w))
    {
        // Automatic: the server keeps drawing it on screen. Fails only when another client
        // redirected this very window by hand, which compositors do to frames, not clients.
        auto err = REPLY(xcb_generic_error_t,
                         xcb_request_check(c, xcb_composite_redirect_window_checked(
                                                  c, w, XCB_COMPOSITE_REDIRECT_AUTOMATIC)));
        if (err)
            return;
    }
    lastUse.insert(w, QDateTime::currentMSecsSinceEpoch());
}

void Thumbnails::unredirect(xcb_window_t w)
{
    if (lastUse.remove(w))
        xcb_composite_unredirect_window(c, w, XCB_COMPOSITE_REDIRECT_AUTOMATIC);
}

void Thumbnails::retain(const QSet<xcb_window_t> &alive)
{
    for (const auto w : lastUse.keys())
        if (!alive.contains(w))
            lastUse.remove(w); // the window is gone; so is its redirection
    for (auto it = cache.begin(); it != cache.end();)
        it = alive.contains(it.key()) ? std::next(it) : cache.erase(it);
}

void Thumbnails::expire(qint64 olderThanMs, xcb_window_t keep)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    bool any = false;
    for (const auto w : lastUse.keys())
        if (w != keep && now - lastUse.value(w) > olderThanMs)
        {
            unredirect(w);
            any = true;
        }
    if (any)
        xcb_flush(c);
}

QImage Thumbnails::readPixmap(uint32_t pixmap, int depth, QSize size)
{
    if ((depth != 24 && depth != 32) || size.isEmpty())
        return {}; // 16-bit screens: no thumbnails
    auto img = REPLY(
        xcb_get_image_reply_t,
        xcb_get_image_reply(c,
                            xcb_get_image(c, XCB_IMAGE_FORMAT_Z_PIXMAP, pixmap, 0, 0,
                                          uint16_t(size.width()), uint16_t(size.height()), ~0u),
                            nullptr));
    if (!img)
        return {};
    const int length = xcb_get_image_data_length(img.get());
    const int stride = length / size.height();
    if (stride < size.width() * 4)
        return {};
    QImage out(xcb_get_image_data(img.get()), size.width(), size.height(), stride,
               depth == 32 ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
    out = out.copy();
    if (!lsb)
        out = out.rgbSwapped(); // byte order of big-endian servers (rare): approximate
    return out;
}

QImage Thumbnails::snapshot(xcb_window_t w, QSize box)
{
    const bool was = lastUse.contains(w);
    QImage img = grab(w, box);
    if (!was && lastUse.contains(w))
    {
        unredirect(w);
        xcb_flush(c);
    }
    return img;
}

QImage Thumbnails::grab(xcb_window_t w, QSize box)
{
    if (!composite || !w || box.isEmpty())
        return {};
    prepare(w);
    if (!lastUse.contains(w))
        return {};
    return readWindow(w, box);
}

QImage Thumbnails::composedSnapshot(xcb_window_t w, QSize box)
{
    if (!composite || !w || box.isEmpty()) return {};
    return readWindow(w, box);
}

QImage Thumbnails::readWindow(xcb_window_t w, QSize box)
{
    auto attr = REPLY(xcb_get_window_attributes_reply_t,
                      xcb_get_window_attributes_reply(c, xcb_get_window_attributes(c, w), nullptr));
    auto geo =
        REPLY(xcb_get_geometry_reply_t, xcb_get_geometry_reply(c, xcb_get_geometry(c, w), nullptr));
    if (!attr || !geo || attr->map_state != XCB_MAP_STATE_VIEWABLE || !geo->width || !geo->height)
        return {};
    const QSize size(geo->width, geo->height), want = fitted(size, box);
    const uint32_t pixmap = xcb_generate_id(c);
    if (REPLY(xcb_generic_error_t,
              xcb_request_check(c, xcb_composite_name_window_pixmap_checked(c, w, pixmap))))
        return {};
    QImage img;
    if (render && visualFormat.contains(attr->visual) && want != size)
    {
        // Halve with bilinear filtering (exactly a 2×2 average) while still twice too big,
        // then one last bilinear step: smooth, and done on the server.
        uint32_t pic = xcb_generate_id(c);
        xcb_render_create_picture(c, pic, pixmap, visualFormat.value(attr->visual), 0, nullptr);
        const uint32_t source = pic;
        QSize cur = size;
        std::vector<std::pair<uint32_t, uint32_t>> temp; // pixmap, picture to free
        auto step = [&](QSize next)
        {
            const uint32_t pm = xcb_generate_id(c), dst = xcb_generate_id(c);
            xcb_create_pixmap(c, 32, pm, root, uint16_t(next.width()), uint16_t(next.height()));
            xcb_render_create_picture(c, dst, pm, argb32, 0, nullptr);
            const char filter[] = "bilinear";
            xcb_render_set_picture_filter(c, pic, sizeof filter - 1, filter, 0, nullptr);
            xcb_render_transform_t t{fixed(double(cur.width()) / next.width()),
                                     0,
                                     0,
                                     0,
                                     fixed(double(cur.height()) / next.height()),
                                     0,
                                     0,
                                     0,
                                     fixed(1)};
            xcb_render_set_picture_transform(c, pic, t);
            xcb_render_composite(c, XCB_RENDER_PICT_OP_SRC, pic, XCB_RENDER_PICTURE_NONE, dst, 0, 0,
                                 0, 0, 0, 0, uint16_t(next.width()), uint16_t(next.height()));
            temp.push_back({pm, dst});
            pic = dst;
            cur = next;
            return pm;
        };
        uint32_t last = 0;
        while (cur.width() >= 2 * want.width() && cur.height() >= 2 * want.height())
            last = step(QSize(std::max(1, cur.width() / 2), std::max(1, cur.height() / 2)));
        if (cur != want)
            last = step(want);
        img = readPixmap(last, 32, want);
        xcb_render_free_picture(c, source);
        for (auto &[pm, p] : temp)
        {
            xcb_render_free_picture(c, p);
            xcb_free_pixmap(c, pm);
        }
    }
    else
    {
        // Guard against a very large allocation when server-side scaling is unavailable.
        if (int64_t(size.width()) * size.height() <= 16LL * 1024 * 1024)
            img = readPixmap(pixmap, geo->depth, size);
        if (!img.isNull() && img.size() != want)
            img = img.scaled(want, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    xcb_free_pixmap(c, pixmap);
    xcb_flush(c);
    if (img.isNull())
        return {};
    cache.insert(w, img);
    return img;
}
} // namespace luvarek
