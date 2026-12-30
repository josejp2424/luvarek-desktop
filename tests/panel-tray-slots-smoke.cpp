// SPDX-License-Identifier: GPL-3.0-or-later
// Drive the actual Qt panel (started by the accompanying shell test).
#include <xcb/xcb.h>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <unistd.h>
#include <vector>
#include <memory>
namespace {
template<class T> using Reply=std::unique_ptr<T,decltype(&std::free)>;
#define R(T,expr) Reply<T>((expr),&std::free)
xcb_atom_t atom(xcb_connection_t* c,const char* n){auto r=R(xcb_intern_atom_reply_t,xcb_intern_atom_reply(c,xcb_intern_atom(c,0,std::strlen(n),n),nullptr));return r?r->atom:0;}
bool check(xcb_connection_t* c,xcb_void_cookie_t req){auto r=R(xcb_generic_error_t,xcb_request_check(c,req));return !r;}
xcb_window_t parent(xcb_connection_t* c,xcb_window_t w){auto r=R(xcb_query_tree_reply_t,xcb_query_tree_reply(c,xcb_query_tree(c,w),nullptr));return r?r->parent:0;}
}
int main(int argc,char **argv){
    auto* c=xcb_connect(nullptr,nullptr);if(!c||xcb_connection_has_error(c))return 1;
    auto* screen=xcb_setup_roots_iterator(xcb_get_setup(c)).data;
    const auto selection=atom(c,"_NET_SYSTEM_TRAY_S0"),opcode=atom(c,"_NET_SYSTEM_TRAY_OPCODE"),info=atom(c,"_XEMBED_INFO");
    auto owner=R(xcb_get_selection_owner_reply_t,xcb_get_selection_owner_reply(c,xcb_get_selection_owner(c,selection),nullptr));
    if(!owner||!owner->owner)return 2;
    auto host=owner->owner;
    if(argc==2&&std::strcmp(argv[1],"--owner")==0){
        auto g=R(xcb_get_geometry_reply_t,xcb_get_geometry_reply(c,xcb_get_geometry(c,host),nullptr));
        auto a=R(xcb_get_window_attributes_reply_t,xcb_get_window_attributes_reply(c,xcb_get_window_attributes(c,host),nullptr));
        auto v=R(xcb_get_property_reply_t,xcb_get_property_reply(c,xcb_get_property(c,0,host,atom(c,"_NET_SYSTEM_TRAY_VISUAL"),XCB_ATOM_VISUALID,0,1),nullptr));
        if(!g||!a||!v||(g->depth!=32&&g->depth!=screen->root_depth)||v->format!=32||xcb_get_property_value_length(v.get())!=4||*static_cast<uint32_t*>(xcb_get_property_value(v.get()))!=a->visual)return 10;
        std::cout<<host<<'\n';xcb_disconnect(c);return 0;
    }
    std::vector<xcb_window_t> clients;
    for(int i=0;i<3;++i){
        auto visual=screen->root_visual;int depth=screen->root_depth;auto cmap=screen->default_colormap;
        if(i==2){for(auto d=xcb_screen_allowed_depths_iterator(screen);d.rem;xcb_depth_next(&d))if(d.data->depth==32){auto v=xcb_depth_visuals_iterator(d.data);if(v.rem){visual=v.data->visual_id;depth=32;break;}}}
        if(visual!=screen->root_visual){cmap=xcb_generate_id(c);if(!check(c,xcb_create_colormap_checked(c,XCB_COLORMAP_ALLOC_NONE,cmap,screen->root,visual)))return 3;}
        auto w=xcb_generate_id(c);uint32_t values[]={0,0,cmap};
        if(!check(c,xcb_create_window_checked(c,depth,w,screen->root,0,0,16,16,0,XCB_WINDOW_CLASS_INPUT_OUTPUT,visual,XCB_CW_BACK_PIXEL|XCB_CW_BORDER_PIXEL|XCB_CW_COLORMAP,values)))return 4;
        uint32_t mapped[]={0,1};xcb_change_property(c,XCB_PROP_MODE_REPLACE,w,info,info,32,2,mapped);
        xcb_client_message_event_t msg{};msg.response_type=XCB_CLIENT_MESSAGE;msg.window=host;msg.type=opcode;msg.format=32;msg.data.data32[2]=w;
        if(!check(c,xcb_send_event_checked(c,0,host,0,reinterpret_cast<const char*>(&msg))))return 5;
        clients.push_back(w);
    }
    std::vector<xcb_window_t> parents;
    for(int attempt=0;attempt<150;++attempt){
        parents.clear();for(auto w:clients){auto p=parent(c,w);if(p&&p!=screen->root&&p!=host&&parent(c,p)==host)parents.push_back(p);}
        if(parents.size()==clients.size())break;
        usleep(20000);
    }
    if(parents.size()!=clients.size()||parents[0]==parents[1]||parents[1]==parents[2]||parents[0]==parents[2])return 6;
    int prevRight=-1;
    for(size_t i=0;i<clients.size();++i){
        auto g=R(xcb_get_geometry_reply_t,xcb_get_geometry_reply(c,xcb_get_geometry(c,clients[i]),nullptr));
        auto slot=R(xcb_get_geometry_reply_t,xcb_get_geometry_reply(c,xcb_get_geometry(c,parents[i]),nullptr));
        if(!g||!slot||g->width!=32||g->height!=32||g->border_width||g->x||g->y||slot->width!=32||slot->height!=32||slot->depth!=g->depth||slot->x<prevRight+1)return 7;
        prevRight=slot->x+slot->width;
    }
    // Client attempts to draw outside its assigned slot; panel must constrain it.
    uint32_t requested[]={100,100};xcb_configure_window(c,clients[0],XCB_CONFIG_WINDOW_WIDTH|XCB_CONFIG_WINDOW_HEIGHT,requested);xcb_flush(c);usleep(250000);
    auto g=R(xcb_get_geometry_reply_t,xcb_get_geometry_reply(c,xcb_get_geometry(c,clients[0]),nullptr));if(!g||g->width!=32||g->height!=32)return 8;
    // Hiding the middle client removes its allocated visible space.
    uint32_t hidden[]={0,0};xcb_change_property(c,XCB_PROP_MODE_REPLACE,clients[1],info,info,32,2,hidden);xcb_flush(c);usleep(350000);
    auto a=R(xcb_get_window_attributes_reply_t,xcb_get_window_attributes_reply(c,xcb_get_window_attributes(c,parents[1]),nullptr));
    auto last=R(xcb_get_geometry_reply_t,xcb_get_geometry_reply(c,xcb_get_geometry(c,parents[2]),nullptr));
    auto first=R(xcb_get_geometry_reply_t,xcb_get_geometry_reply(c,xcb_get_geometry(c,parents[0]),nullptr));
    if(!a||a->map_state!=XCB_MAP_STATE_UNMAPPED||!last||!first||last->x-first->x!=38)return 9;
    xcb_disconnect(c);std::cout<<"Actual panel: distinct XEmbed slots, matching depths, spacing and resize constraints passed\n";return 0;
}
