// SPDX-License-Identifier: GPL-3.0-or-later
// Original Essora Project: bounded damped spring for visual window deformation.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>

// Luvarek's reparenting WM creates decorated frames as override-redirect
// windows. It publishes _LUVAREK_SQUARE on each managed frame (0 or 1).
// Do not mistake those frames for unmanaged popups.
inline bool elasticSurfaceEligible(bool overrideRedirect, bool managedFrame,
                                   bool background, bool square, bool entire) {
    return (!overrideRedirect || managedFrame) && !background && !square && !entire;
}

class ElasticSpring {
public:
    using Clock = std::chrono::steady_clock;
    struct Offset { float x=0, y=0; bool active() const { return x!=0 || y!=0; } };
private:
    struct Axis { double p=0, v=0; } x_, y_;
    Clock::time_point last_{};
    static void evolve(Axis& a, double t) {
        // Exact solution to p'' + 2*d*p' + (d*d+w*w)*p = 0.
        constexpr double d=9., w=16.;
        const double c=std::cos(w*t), s=std::sin(w*t), e=std::exp(-d*t);
        const double b=(a.v+d*a.p)/w;
        const double p=e*(a.p*c+b*s);
        a.v=e*(-d*(a.p*c+b*s)+w*(-a.p*s+b*c)); a.p=p;
    }
    static void clampAxis(Axis& a, double limit) {
        a.p=std::clamp(a.p,-limit,limit); a.v=std::clamp(a.v,-limit*18.,limit*18.);
    }
public:
    void reset(){x_={};y_={};last_={};}
    bool active() const { return last_!=Clock::time_point{}; }
    void advance(Clock::time_point now, double limit){
        if(!active())return;
        const double t=std::chrono::duration<double>(now-last_).count();
        if(t>1.5 || limit<=0){reset();return;}
        if(t>0){evolve(x_,t);evolve(y_,t);last_=now;}
        clampAxis(x_,limit);clampAxis(y_,limit);
        if(std::hypot(x_.p,y_.p)<.16 && std::hypot(x_.v,y_.v)<2.)reset();
    }
    static double limit(int w,int h){return std::clamp(std::min(w,h)*.10,0.,44.);}
    void moved(double dx,double dy,int w,int h,int strength,Clock::time_point now){
        if(dx==0&&dy==0)return;
        const double cap=limit(w,h);if(cap<=0)return;
        advance(now,cap);last_=now;
        const double gain=.40*std::clamp(strength,25,150)/100.;
        x_.p-=dx*gain;y_.p-=dy*gain;
        // A reversal injects velocity too, producing a brief overshoot on release.
        x_.v-=dx*gain*5.;y_.v-=dy*gain*5.;
        clampAxis(x_,cap);clampAxis(y_,cap);
    }
    Offset offset() const {return {float(x_.p),float(y_.p)};}
};
