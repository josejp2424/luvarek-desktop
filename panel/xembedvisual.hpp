// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <xcb/xcb.h>
#include <xcb/render.h>
#include <cstdlib>
namespace luvarek::dock {
// A depth of 32 alone does not prove alpha support: consult the Render format.
inline xcb_visualid_t argbVisual(xcb_connection_t *c, int screen){
    auto *reply=xcb_render_query_pict_formats_reply(c,xcb_render_query_pict_formats(c),nullptr);
    if(!reply)return XCB_NONE;
    auto screens=xcb_render_query_pict_formats_screens_iterator(reply);
    while(screen-->0&&screens.rem)xcb_render_pictscreen_next(&screens);
    xcb_visualid_t result=XCB_NONE;
    if(screens.rem){
        for(auto d=xcb_render_pictscreen_depths_iterator(screens.data);d.rem&&!result;xcb_render_pictdepth_next(&d)){
            if(d.data->depth!=32)continue;
            for(auto v=xcb_render_pictdepth_visuals_iterator(d.data);v.rem&&!result;xcb_render_pictvisual_next(&v)){
                for(auto f=xcb_render_query_pict_formats_formats_iterator(reply);f.rem;xcb_render_pictforminfo_next(&f)){
                    if(f.data->id==v.data->format&&f.data->type==XCB_RENDER_PICT_TYPE_DIRECT&&f.data->depth==32&&f.data->direct.alpha_mask){result=v.data->visual;break;}
                }
            }
        }
    }
    std::free(reply);return result;
}
}
