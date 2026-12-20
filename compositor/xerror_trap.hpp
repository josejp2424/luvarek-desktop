// SPDX-License-Identifier: GPL-3.0-or-later
// Essora Project: serial-scoped X error tracking for luvarek-compositor.
//
// X errors arrive asynchronously. A global "number of errors" counter blames
// whatever code happens to be running when an unrelated error is delivered
// (for example a BadWindow caused by a client that just closed). A Trap only
// reports errors produced by requests issued after it was created.
#pragma once
#include <X11/Xlib.h>

namespace luvarek_x {
struct ErrorLog { unsigned long count=0; unsigned long serial[64]{}; unsigned char major[64]{}; };
inline ErrorLog& errorLog(){ static ErrorLog log; return log; }
inline int recordError(Display*, XErrorEvent* e){
    auto& log=errorLog(); log.serial[log.count%64]=e->serial; log.major[log.count%64]=e->request_code; ++log.count; return 0;
}
class Trap {
    Display* d; unsigned long start, before;
public:
    explicit Trap(Display* display):d(display),start(NextRequest(display)),before(errorLog().count){}
    // Synchronizes with the server, then checks only errors with serial >= start.
    bool failed(){
        XSync(d,False); const auto& log=errorLog();
        if(log.count-before>64)return true; // ring overwritten: be conservative
        for(unsigned long i=before;i<log.count;++i)if(log.serial[i%64]>=start)return true;
        return false;
    }
};
}
