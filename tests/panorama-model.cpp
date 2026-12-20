// SPDX-License-Identifier: GPL-3.0-or-later
#include "../panel/panorama.hpp"
#include <iostream>
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL " << __LINE__ << ": " << #x << '\n'; return 1; } } while (0)
using namespace luvarek::panorama;
int main() {
    CHECK(grid(0, {0,0,100,100}, 12, 1.6).empty());
    CHECK(grid(4, {0,0,0,100}, 12, 1.6).empty());
    for (const auto &a : {Rect{24,70,1552,800}, Rect{5,20,310,440}, Rect{-50,-40,640,320}, Rect{0,0,40,20}}) {
        for (int n = 1; n <= 64; ++n) {
            auto cells = grid(n, a, 18, 1.6);
            CHECK(int(cells.size()) == n);
            for (int i=0; i<n; ++i) {
                auto r=cells[i];
                CHECK(r.w>0 && r.h>0 && r.x>=a.x && r.y>=a.y);
                CHECK(r.x+r.w<=a.x+a.w && r.y+r.h<=a.y+a.h);
                for (int j=0; j<i; ++j) {
                    auto q=cells[j];
                    CHECK(r.x+r.w<=q.x || q.x+q.w<=r.x || r.y+r.h<=q.y || q.y+q.h<=r.y);
                }
            }
        }
    }
    auto four=grid(4,{0,0,1600,850},18,1.6);
    CHECK(four[0].y==four[1].y && four[2].y>four[0].y);
    CHECK(workspace(3,false,1,4)==3);
    CHECK(workspace(3,true,1,4)==1);
    CHECK(workspace(-1,false,0,2)==0);
    CHECK(workspace(9,false,0,2)==1);
    std::cout << "PASS: Panorama grid and workspace assignment\n";
}
