// SPDX-License-Identifier: GPL-3.0-or-later
#include "engine.hpp"
#include <xcb/xcb.h>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <thread>
#include <chrono>
#include <algorithm>
#define CHECK(x) do {if(!(x)){std::cerr<<"FAIL "<<__LINE__<<" "<<#x<<'\n';return 1;}}while(0)
int main(){luvarek::Engine wm(3,7,44);CHECK(wm.start());auto* c=xcb_connect(nullptr,nullptr);CHECK(!xcb_connection_has_error(c));auto* s=xcb_setup_roots_iterator(xcb_get_setup(c)).data;auto root=s->root;
 auto atom=[&](const char* n){auto* r=xcb_intern_atom_reply(c,xcb_intern_atom(c,0,std::strlen(n),n),nullptr);auto a=r?r->atom:0;std::free(r);return a;};
 auto flush=[&]{xcb_flush(c);for(int i=0;i<20;++i){wm.dispatch();std::this_thread::sleep_for(std::chrono::milliseconds(4));}};
 auto make=[&](const char* type,bool widget){auto w=xcb_generate_id(c);xcb_create_window(c,0,w,root,10,10,180,100,0,XCB_WINDOW_CLASS_INPUT_OUTPUT,s->root_visual,0,nullptr);auto a=atom(type);xcb_change_property(c,XCB_PROP_MODE_REPLACE,w,atom("_NET_WM_WINDOW_TYPE"),XCB_ATOM_ATOM,32,1,&a);if(widget){uint32_t one=1;xcb_change_property(c,XCB_PROP_MODE_REPLACE,w,atom("_LUVAREK_DESKLET"),XCB_ATOM_CARDINAL,32,1,&one);}xcb_map_window(c,w);flush();return w;};
 auto widget=make("_NET_WM_WINDOW_TYPE_NORMAL",true);auto desktop=make("_NET_WM_WINDOW_TYPE_DESKTOP",false);auto app=make("_NET_WM_WINDOW_TYPE_NORMAL",false);
 auto* tree=xcb_query_tree_reply(c,xcb_query_tree(c,app),nullptr);CHECK(tree&&tree->parent!=root);auto frame=tree->parent;std::free(tree);
 auto* props=xcb_get_property_reply(c,xcb_get_property(c,0,app,atom("_NET_FRAME_EXTENTS"),XCB_ATOM_CARDINAL,0,4),nullptr);CHECK(props&&xcb_get_property_value_length(props)==16);auto* values=static_cast<uint32_t*>(xcb_get_property_value(props));CHECK(values[0]==7&&values[1]==7&&values[2]==44&&values[3]==7);std::free(props);
 tree=xcb_query_tree_reply(c,xcb_query_tree(c,root),nullptr);CHECK(tree);auto* start=xcb_query_tree_children(tree);auto* end=start+xcb_query_tree_children_length(tree);CHECK(std::find(start,end,desktop)<std::find(start,end,widget));CHECK(std::find(start,end,widget)<std::find(start,end,frame));std::free(tree);
 uint32_t above=XCB_STACK_MODE_ABOVE;xcb_configure_window(c,desktop,XCB_CONFIG_WINDOW_STACK_MODE,&above);flush();tree=xcb_query_tree_reply(c,xcb_query_tree(c,root),nullptr);CHECK(tree);start=xcb_query_tree_children(tree);end=start+xcb_query_tree_children_length(tree);CHECK(std::find(start,end,desktop)<std::find(start,end,widget));std::free(tree);xcb_destroy_window(c,desktop);flush();desktop=make("_NET_WM_WINDOW_TYPE_DESKTOP",false);tree=xcb_query_tree_reply(c,xcb_query_tree(c,root),nullptr);CHECK(tree);start=xcb_query_tree_children(tree);end=start+xcb_query_tree_children_length(tree);CHECK(std::find(start,end,desktop)<std::find(start,end,widget));CHECK(std::find(start,end,widget)<std::find(start,end,frame));std::free(tree);wm.shutdown();xcb_disconnect(c);std::cout<<"PASS: configurable frame and desktop/widget/client layer order\n";}
