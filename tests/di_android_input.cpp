#include <cassert>
#include <cstdio>
#define __ANDROID__ 1
#include "ghcoop_input.h"
int main(){
using namespace ghcoop;
Pad a{},b{};a.connected=b.connected=true;a.buttons=1;b.buttons=8;
sampleAndroid(a,b,false,true,true);
auto pair=inputs.consume();
assert(pair.pressed[0]==1 && pair.pressed[1]==8);
sampleAndroid(a,b,false,true,true);
assert(inputs.consume().pressed[1]==0);
sampleAndroid(a,b,false,true,false);
pair=inputs.consume();assert(!pair.pads[1].connected && pair.pads[0].buttons==1);
sampleAndroid(a,b,true,true,true);
pair=inputs.consume();assert(!pair.pads[0].buttons&&!pair.pads[1].buttons);
secondPilot=true;
sampleAndroid(a,b,false,true,true);
pair=inputs.consume();assert(pair.pads[0].buttons==1 && a.buttons==8 && pair.pads[1].buttons==8);
puts("2 pads: OK");
}
