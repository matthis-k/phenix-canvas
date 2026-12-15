#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <limits>

// Pure camera interaction policy. Ratios are exact, even when the displayed
// percent (e.g. 133%) is rounded. Work in log scale for symmetric pinch feel.
namespace canvas_zoom {
inline constexpr std::array<double,23> landmarks{
    .10,1./8.,1./6.,1./5.,1./4.,.30,1./3.,.5,2./3.,.75,1.,1.25,4./3.,
    1.5,2.,2.5,3.,4.,5.,6.,7.,8.,10.
};
inline std::size_t nearest(double scale){
    const auto it=std::lower_bound(landmarks.begin(),landmarks.end(),scale);
    if(it==landmarks.begin())return 0;
    if(it==landmarks.end())return landmarks.size()-1;
    const auto i=std::size_t(it-landmarks.begin());
    return scale/landmarks[i-1]<landmarks[i]/scale?i-1:i;
}
inline double gap(std::size_t i){
    const double lo=i?std::log(landmarks[i]/landmarks[i-1]):1.;
    const double hi=i+1<landmarks.size()?std::log(landmarks[i+1]/landmarks[i]):1.;
    return std::min(lo,hi);
}
// Raw velocity, independent of the snapped output. A nonzero delta with
// no elapsed time cannot safely acquire or hold a snap.
inline double speed(double delta,double milliseconds){
    return milliseconds>0.?std::abs(delta)*1000./milliseconds:
        delta==0.?0.:std::numeric_limits<double>::infinity();
}
inline bool slowEnough(double velocity,bool latched,double acquire,double release){
    return std::isfinite(velocity)&&velocity<=(latched?release:acquire);
}
class Magnet{
public:
    double apply(double raw,bool enabled,double velocity=0.){
        if(!enabled||!slowEnough(velocity,latched(),.15,.45)){reset();return raw;}
        if(m_latched){
            const auto i=*m_latched;
            if(std::abs(std::log(raw/landmarks[i]))<=std::min(.035,.40*gap(i)))return landmarks[i];
            reset();
        }
        if(!slowEnough(velocity,false,.15,.45))return raw;
        const auto i=nearest(raw);
        if(std::abs(std::log(raw/landmarks[i]))>std::min(.019,.22*gap(i)))return raw;
        m_latched=i;
        return landmarks[i];
    }
    void reset(){m_latched.reset();}
    bool latched()const{return m_latched.has_value();}
private:
    std::optional<std::size_t> m_latched;
};
}
