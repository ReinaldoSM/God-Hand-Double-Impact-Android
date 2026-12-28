#pragma once
#include <cstdlib>
namespace di_view {
inline thread_local bool splitActive=false;
inline bool vertical(){
    static const bool on=std::getenv("DI_VERTICAL")!=nullptr;
    return on;
}
}
